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

/**
 * @brief  K1 原始电平连续稳定"没按" stable_ms 才认为松手
 * @param  stable_ms 电平需保持松开的毫秒数
 * @return 1 = 已稳定松开，0 = 还按着/时间没到
 * @note   只看 K1（P02）：P02 才是 SLEEP 唤醒源，键还按着就睡会被立刻叫醒。
 *         K2（P30）卡住/受潮不能挡住关机——那样关机会变成"断着电满速跑、还在喂狗"，
 *         电池几天就耗干，且没有任何恢复路径
 */
static uint8 power_released_stable(uint16 stable_ms)
{
    uint32 start;

    if (bsp_pin_key_power_raw() != 0u) {
        return 0u;
    }
    start = bsp_tick_ms();
    while ((uint32)(bsp_tick_ms() - start) < stable_ms) {
        SYS_WDT_FEED();
        if (bsp_pin_key_power_raw() != 0u) {
            return 0u;
        }
    }
    return 1u;
}

#if POWER_LOW_POWER_EN
/**
 * @brief  唤醒后重新初始化（SLEEP 里改过时钟，且所有 IO 被设成模拟输入）
 * @note   顺序有讲究：`bsp_pin_init()` 先把脚恢复成"关机安全态"（P03=0、P12 低、按键上拉），
 *         再 init 外设——UART 的复用脚（P27/P13）和 ADC 的 P00 都在各自的 init 里配回来；
 *         `bsp_adc_init()` 内部改用 SDK 的 delay_ms，不依赖节拍/中断
 */
static void power_wake_restore(void)
{
    bsp_pin_init(); // 安全态：P03=0、P11/P12 低、P02/P30 上拉、显示脚回高阻
    bsp_tick_init();
    bsp_key_init();
    bsp_buzzer_init();
#if USER_DEBUG_LOG_ENABLE
    bsp_uart0_init(); // 调试口（UART0/P27）：重新打开模块时钟并复用 P27
#endif
    bsp_uart1_init(); // 485（UART1/P13 复用 + RX 中断；P12 由发送时再路由）
    bsp_adc_init();   // P00 模拟口 + 内部 2.4 V 参考（内部用 delay_ms，不依赖 tick）
    bsp_key_arm(1u);  // 唤醒时的按下就是要认的
    IE_EA = 1;
}
#endif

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
            return 1u;
        }

        now = bsp_tick_ms();
        if (bsp_key_raw_pressed() != 0u) {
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
    }
}

/**
 * @brief  关机序列：短鸣 -> 关显示/灯 -> P03 断电 -> 引脚回到高阻安全态
 */
static void power_shutdown(void)
{
    uint8 guard;

    bsp_buzzer_chirp(1u); // 主循环只管开头，响/停由 1 ms 节拍推进
    for (guard = 0u; guard < BUZZER_SHUTDOWN_GUARD; guard++) {
        if (bsp_buzzer_busy() == 0u) {
            break; // 响完再断电，否则"滴"会被切掉
        }
        SYS_WDT_FEED();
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

    if (bsp_key_raw_pressed() != 0u) {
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

    bsp_pin_power_enable(BSP_POWER_ON);
    /* 关键顺序：P03 一上电就**立刻**把 P14/P15 拉高，不能等 100 ms 让它们悬空——
     * AIP650 的 VCC 在爬升期间如果输入脚是高阻，输入级会停在中间电平、可能闩锁，
     * 而且闩锁是粘住的（实测：接逻辑分析仪＝上拉存在＝能亮；不接＝悬空＝不亮，
     * 且"先上电再分析仪"救不回来，只有断电才行）。 */
    bsp_tick_delay_ms(POWER_ON_SETTLE_MS); // 等 AIP650/485 上电稳定
    bsp_display_pin_init();

    bsp_pin_output_enable(); // 蜂鸣器脚切输出（显示两线上一步已配好）
    bsp_display_init();      // AIP650 掉电丢状态：每次开机都必须重发
    BSP_DISPLAY_REPORT(0u);  // 0 = 开机初始化之后（frames 应为 6）

    app_battery_init();
    app_battery_enable(1u);

    power_update_leds(); // 开机先按当前电量点亮：正常绿灯，低电量只亮红灯
}

/**
 * @brief  关机态主循环：等松手 -> 进 SLEEP -> 被唤醒 -> 判长按 -> 开机
 */
void app_power_off_loop(void)
{
    while (1) {
        /* 等松手：这里只读 P02 原始电平（不需要扫键），每圈让出 10 ms，
         * 避免键按住/卡住时 48 MHz 满速空转把电池耗掉 */
        while (power_released_stable(KEY_RELEASE_SETTLE_MS) == 0u) {
            SYS_WDT_FEED();
            bsp_tick_delay_ms(10u);
        }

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
