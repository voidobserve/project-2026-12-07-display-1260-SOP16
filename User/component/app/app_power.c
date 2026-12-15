// encoding UTF-8
/******************************************************************************
 * 模块：app_power
 * 职责：开关机状态机（上电默认关机、关机进 SLEEP、长按唤醒）
 ******************************************************************************/

#include "app_power.h"
#include "app_master.h"
#include "app_battery.h"
#include "bsp/bsp_pin.h"
#include "bsp/bsp_tick.h"
#include "bsp/bsp_key.h"
#include "bsp/bsp_adc.h"
#include "bsp/bsp_buzzer.h"
#include "bsp/bsp_display.h"
#include "bsp/bsp_sleep.h"
#include "bsp/bsp_uart0.h"
#include "bsp/bsp_uart1.h"
#include "user_config.h"

#define POWER_STATE_OFF 0u
#define POWER_STATE_ON  1u

static uint8 power_state;

static void power_update_leds(void);

#if POWER_LOW_POWER_EN
/**
 * @brief  唤醒后重新初始化（SLEEP 里改过时钟，且所有 IO 被设成模拟输入）
 * @note   第一件事必须是 `system_init()`：它做的是"HRC 使能 + 等稳定、FLASH 时序、
 *         CLK_CON2 分频、CLK_CON0 选 48 MHz、__LOADER_CHIP_TRIM 重装各模块校准值"。
 *         `sleep_out()` 只做了其中一部分（`CLK_ACON0` 开 HRC 后**没有等稳定延迟**，
 *         也没有重装校准值）。少了它，唤醒后 HIRC 频率可能没校准 → **UART 波特率偏**，
 *         485 请求发出去探头收不对、永远不应答 → 显示一直 NC。
 *         然后才是引脚/节拍/按键/UART/ADC 的初始化。
 */
static void power_wake_restore(void)
{
#if USER_DEBUG_LOG_ENABLE
    printf("R1\r\n");
#endif
    system_init();   // 时钟与校准值重装（与冷启动 system_bring_up() 里那一步一致）
#if USER_DEBUG_LOG_ENABLE
    /* system_init() 会把 FOUT 0x18~0x32 整段清零（含 FOUT_S27），P27 的调试输出路由被清掉；
     * 重开一次调试口，后面的 R2~R4/LONG 才打得出（UART0 模块时钟在 init 里先开） */
    bsp_uart0_init();
    printf("R2\r\n");
#endif
    bsp_pin_disable_isp(); // 关 P31/P17 的烧写调试映射（system_init() 之后重做一次，别指望它自动保留）
    bsp_pin_init(); // 安全态：P03=0、P11/P12 低、P02/P30 上拉、显示脚回高阻
    bsp_tick_init();
    bsp_key_init();
    bsp_buzzer_init();
    /* 调试口 UART0 故意不在这里开：P27 与绿灯共用，关机态要保持绿灯灭。
     * 真正开机时 app_power_on_enter() 里会重新打开 */
    bsp_uart1_init(); // 485（UART1/P13 复用 + RX 中断；P12 保持 GPIO 低，开机后再路由）
    bsp_adc_init();   // P00 模拟口 + 内部 2.4 V 参考（内部用 delay_ms，不依赖 tick）
#if USER_DEBUG_LOG_ENABLE
    printf("R3\r\n");
#endif
    /* 唤醒后直接认键，**不等松手**：电源开关靠"真的触发长按事件"，不靠别的门。
     * "关机后手指没松会自己开机"那个问题已经在睡前的 `power_wait_key_release()` 里解决——
     * 只要按着就绝不睡下去，所以走到这里的唤醒一定是从"松手后的正常睡眠"醒来的 */
    bsp_key_arm(1u);
    IE_EA = 1;

    /* 醒来后先给外设一小段稳定时间再开始判长按：这一路刚做完 system_init() + 引脚/节拍/
     * 按键/UART/ADC 重初始化，TMR0 与按键驱动的前几拍还在重建状态；等 5 ms 并清掉
     * 重建过程中攒下的陈旧事件，避免"按着键却判不出长按"
     * （bsp_tick_delay_ms 自带自愈+兜底，节拍异常也不会卡死在这里） */
    bsp_tick_delay_ms(5u);
    (void)bsp_key_scan();
#if USER_DEBUG_LOG_ENABLE
    printf("R4\r\n");
#endif
}
#endif

/**
 * @brief  等按键松开（关机后手指可能还按着，带着按键睡会被立刻唤醒）
 * @param  timeout_ms 最长等多久
 * @return 0=超时还没松；1=已松开；2=等待期间已经判出了一次长按（应当直接开机）
 * @note   等待期间不能把按键事件一丢了之：关机提示音那 400 ms 里用户可能松手又按下并一直按着，
 *         如果这里把 2 s 长按事件吞掉，用户就得再按一次才能开机
 */
static uint8 power_wait_key_release(uint16 timeout_ms)
{
    uint32 start = bsp_tick_ms();

    while (bsp_key_power_raw_pressed() != 0u) {
        SYS_WDT_FEED();
        if ((bsp_key_scan() & BSP_KEY_EVENT_POWER_LONG) != 0u) {
            return 2u; // 等松手期间已经攒够 2 s：直接开机
        }
        if ((uint32)(bsp_tick_ms() - start) >= (uint32)timeout_ms) {
            return 0u; // 兜底：一直按着的话由调用方决定不再睡
        }
        bsp_tick_delay_ms(KEY_SCAN_PERIOD_MS);
    }

    return 1u;
}

/**
 * @brief  关机态等长按：拿到 K1 长按返回 1，松手/超时返回 0
 * @return 1=检测到长按，0=松手或超时
 * @note   每圈都要扫键：不能在这里再套"等松手"的忙等，否则按键驱动被饿死、
 *         抖动键会把 press_cnt 一直累加到长按阈值（误开机）
 */
static uint8 power_wait_long_press(void)
{
    uint32 start;
    uint32 released_tick;
    uint8 released;
    uint8 events;

    start = bsp_tick_ms();
    released = 0u;
    released_tick = start;

    while (1) {
        uint32 now;

        SYS_WDT_FEED();
        events = bsp_key_scan();
        if ((events & BSP_KEY_EVENT_POWER_LONG) != 0u) {
#if USER_DEBUG_LOG_ENABLE
            printf("LONG\r\n");
#endif
            return 1u;
        }

        now = bsp_tick_ms();
        if (bsp_key_power_raw_pressed() != 0u) {
            released = 0u;
        } else if (released == 0u) {
            released = 1u;
            released_tick = now;
        } else if ((uint32)(now - released_tick) >= KEY_RELEASE_SETTLE_MS) {
            return 0u;
        }

        if ((uint32)(now - start) >= KEY_WAKE_TIMEOUT_MS) {
            return 0u; // 兜底：驱动异常时不至于一直醒着
        }

        bsp_tick_delay_ms(KEY_SCAN_PERIOD_MS); // 按键扫描周期就是 10 ms，别满速空转
    }
}

/**
 * @brief  关机序列：短鸣 -> 关显示/灯 -> P03 断电 -> 引脚回到高阻安全态
 */
static void power_shutdown(void)
{
    uint8 guard;

    /* 关机后必须先"松手再长按"才能再开机：这里把按键驱动置成不认键，
     * 由驱动自己等一次松开（UP/CLICK）后才重新认键。
     * 下面的等响循环里要持续 bsp_key_scan()——否则这 400 ms 内用户松手/再按
     * 驱动看不到，press_cnt 与"长按已报"标志不复位，紧接着的长按不产生 LONG 事件
     * （现场现象：关机后立刻长按没反应，松手再长按才行） */
    bsp_key_arm(0u);

    bsp_buzzer_chirp(1u); // 主循环只管开头，响/停由 1 ms 节拍推进
    for (guard = 0u; guard < BUZZER_SHUTDOWN_GUARD; guard++) {
        if (bsp_buzzer_busy() == 0u) {
            break; // 响完再断电，否则"滴"会被切掉
        }
        SYS_WDT_FEED();
        (void)bsp_key_scan();
        bsp_tick_delay_ms(10u);
    }

    app_master_stop();
    app_battery_enable(0u);
    bsp_display_off();
    bsp_pin_led_set(BSP_LED_GREEN, BSP_LED_OFF);
    bsp_pin_led_set(BSP_LED_RED, BSP_LED_OFF);
    bsp_pin_power_enable(BSP_POWER_OFF);
    bsp_pin_init(); // AIP650/蜂鸣器脚回高阻，避免给断电的 AIP650 反灌
    power_state = POWER_STATE_OFF;
}

/**
 * @brief  初始化：上电默认关机
 */
void app_power_init(void)
{
    power_state = POWER_STATE_OFF;
    bsp_pin_power_enable(BSP_POWER_OFF);
    bsp_pin_led_set(BSP_LED_GREEN, BSP_LED_OFF);
    bsp_pin_led_set(BSP_LED_RED, BSP_LED_OFF);

    if (bsp_key_power_raw_pressed() != 0u) {
        bsp_key_arm(0u); // 上电时键按着：先松手才认键
    }
}

/**
 * @brief  是否开机
 * @return 1=开机态，0=关机态
 */
uint8 app_power_is_on(void)
{
    return (power_state == POWER_STATE_ON) ? 1u : 0u;
}

/**
 * @brief  开机初始化：P03 上电 + 显示/UART/ADC/电池
 */
void app_power_on_enter(void)
{
    power_state = POWER_STATE_ON;

#if USER_DEBUG_LOG_ENABLE
    /* 调试口在关机态是关着的（P27 要给绿灯，且省电），开机时重新打开 */
    bsp_uart0_init();
#endif

    bsp_pin_power_enable(BSP_POWER_ON);
    /* 顺序：P03 上电 → 等 100 ms（AIP650 上电复位完成）→ 再配 P14/P15 → 发 0x48 初始化。
     * 旧注释里"必须一上电就立刻拉高、否则闩锁"的说法已被实测否掉（见坑 39），
     * 真正的原因是没有发控制字（坑 40），别再为它调换顺序。 */
    bsp_tick_delay_ms(POWER_ON_SETTLE_MS); // 等 AIP650/485 上电稳定
    bsp_uart1_tx_enable(); // 3.3V_SW 已上电：P12 现在才交给 uart1_tx（P03=0 时路由会倒灌）
    bsp_display_pin_init();

    bsp_pin_output_enable(); // 蜂鸣器脚切输出（显示两线上一步已配好）
    bsp_display_init();      // AIP650 掉电丢状态：每次开机都必须重发
#if USER_DEBUG_LOG_ENABLE
    BSP_DISPLAY_REPORT(0u); // 0 = 开机初始化之后（frames 应为 6）
#endif

    app_battery_init();
    app_battery_enable(1u);

    power_update_leds(); // 开机先按当前电量点亮：正常绿灯，低电量只亮红灯
}

/**
 * @brief  关机态主循环：等松手 -> 进 SLEEP -> 被唤醒 -> 判长按 -> 开机
 */
void app_power_off_loop(void)
{
    uint8 key_state;

    while (1) {
        /* 关机时手指可能还按着：先等它松开再睡。
         * 带着按键睡下去的话 P02 一直是低电平，睡下几十毫秒内就被再次唤醒，
         * 而且那次唤醒会被当成"新的一次按下"，表现就是"关机后又自己开机"。
         * 一直按着（超过等待时长）就干脆别睡，原地等，绝不在按着的时候睡下去 */
        key_state = power_wait_key_release(POWER_KEY_RELEASE_WAIT_MS);
        if (key_state == 0u) {
            continue;   // 一直按着：原地再等，绝不在按着的时候睡下去
        }
        if (key_state == 2u) {
            return;     // 等松手期间已经判出长按 -> 当作"开机"
        }

        /* 关机后可能还按着键：power_shutdown() 已经 bsp_key_arm(0) 让按键驱动"等松手"，
         * 这里不再用原始电平另设一道门——那道门会漏掉"关机提示音期间松手、随即又按"的情况，
         * 现场表现就是"关机后立刻长按不开机，松手再长按才行" */

#if USER_DEBUG_LOG_ENABLE
        printf("bsp_sleep_enter before\n");
#endif

#if POWER_LOW_POWER_EN
        bsp_sleep_enter();
        power_wake_restore();
#else
        /* 低功耗关闭：不进 SLEEP，原地轮询按键（下面是 power_wait_long_press，
         * 自己会喂狗、扫键、超时返回），串口打印和调试器都保持可用 */
#endif

        if (power_wait_long_press() != 0u) {
            return;
        }
    }
}

/**
 * @brief  指示灯：正常绿灯常亮；电池低电量时**只亮红灯**（绿灯灭）
 */
static void power_update_leds(void)
{
    if (app_battery_is_low() != 0u) {
        bsp_pin_led_set(BSP_LED_GREEN, BSP_LED_OFF); // 低电量：只亮红灯
        bsp_pin_led_set(BSP_LED_RED, BSP_LED_ON);
    } else {
        bsp_pin_led_set(BSP_LED_GREEN, BSP_LED_ON); // 正常：绿灯常亮，红灯灭
        bsp_pin_led_set(BSP_LED_RED, BSP_LED_OFF);
    }
}

/**
 * @brief  开机态任务：长按关机 + 指示灯
 * @param  key_events 本次拿到的按键事件位（BSP_KEY_EVENT_*）
 */
void app_power_task(uint8 key_events)
{
    if (power_state != POWER_STATE_ON) {
        return;
    }

    if ((key_events & BSP_KEY_EVENT_POWER_LONG) != 0u) {
        power_shutdown();
        return;
    }

    power_update_leds();
}
