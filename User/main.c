// encoding UTF-8
/**
 * @file    main.c
 * @brief   显示板主程序：上电默认关机（SLEEP），长按 K1 2 s 开机后轮询探头 + 显示
 * @note    探头地址 0x02，每 1 s 读 0x0002~0x0007；探头由 P03 供电（9V + 3.3V_SW）
 *          不要调用 SDK debug.c 的 debug_init()/user_printf()：它们占 UART1/P30
 */

#include "include.h"

#include "user_config.h"
#include "component/bsp/bsp_pin.h"
#include "component/bsp/bsp_tick.h"
#include "component/bsp/bsp_uart0.h"
#include "component/bsp/bsp_uart1.h"
#include "component/bsp/bsp_adc.h"
#include "component/bsp/bsp_key.h"
#include "component/bsp/bsp_buzzer.h"
#include "component/bsp/bsp_display.h"
#include "component/receiver/receiver.h"
#include "component/app/app_master.h"
#include "component/app/app_battery.h"
#include "component/app/app_display.h"
#include "component/app/app_power.h"

static receiver_t probe_receiver;
static uint8 xdata probe_frame[RECEIVER_FRAME_MAX];

/**
 * @brief  上电基础初始化：时钟/引脚/节拍/按键/蜂鸣器 + 两个串口 + ADC（一次做完）
 * @note   睡眠醒来不走这里，由 app_power 的 power_wake_restore() 把外设补一遍；
 *         每次长按开机只做"P03 上电 + 显示重新初始化 + 电池 + 蜂鸣"，见 app_power_on_enter()
 */
static void system_bring_up(void)
{
    bsp_pin_init(); // 第一步：P03=0、485 默认收
    system_init();

    /* 关掉 P31[ISP_CLK]/P17[ISP_DAT] 的调试映射：之后 P17 悬空也不影响 CPU，
     * 睡眠里才能放心把它的上拉一起清掉（否则"能睡但唤不醒"） */
    bsp_pin_disable_isp();

    bsp_tick_init();
    bsp_key_init();
    bsp_buzzer_init();

#if USER_DEBUG_LOG_ENABLE
    bsp_uart0_init(); // 调试口（UART0/P27）：上电一次就够，睡眠醒来再补一次
    printf("uart0 init\n");
#endif
    bsp_uart1_init(); // 485（UART1/P13 复用；P12 保持 GPIO 输出低，开机 P03=1 后再路由）
    bsp_adc_init();   // P00 电池采样：内部用 SDK delay_ms，不依赖 tick/中断

    receiver_init(&probe_receiver, probe_frame);
    app_master_init();
    app_battery_init();

    IE_EA = 1;
}

/**
 * @brief  开机后的一圈服务：探针轮询、电池、按键、显示、蜂鸣
 */
static void board_service_once(void)
{
    uint8 frame_length;
    uint8 key_events;
#if USER_DEBUG_LOG_ENABLE
    uint8 dump_index;
#endif

    receiver_poll(&probe_receiver);
    if (receiver_take_frame(&probe_receiver, probe_frame, &frame_length) != 0u) {
#if USER_DEBUG_LOG_ENABLE
        /* 台架诊断：把收到的原始帧按字节打出来（判"帧头/字节序/长度"对不对，
         * 光看解析后的数值会被错误解析蒙住） */
        LOG("[RAW]len=%u:", (uint16)frame_length);
        for (dump_index = 0u; dump_index < frame_length; dump_index++) {
            LOG(" %02X", (uint16)probe_frame[dump_index]);
        }
        LOG("\r\n");
#endif
        app_master_handle_frame(probe_frame, frame_length);
#if USER_DEBUG_LOG_ENABLE
        LOG("[FRM] v=%u t=%u c=%u lv=%u\r\n", (uint16)app_master_is_valid(),
            (uint16)app_master_temperature_x10(), (uint16)app_master_conductivity_x10(),
            (uint16)app_master_level());
#endif
    }

    app_master_task();
    app_battery_task();

    key_events = bsp_key_scan();
    app_power_task(key_events); // 长按 2 s 会在这里关机
    if (app_power_is_on() == 0u) {
        return;
    }

    app_display_task(key_events);
}

#if DEBUG_UART_TX_TEST && USER_DEBUG_LOG_ENABLE
/**
 * @brief  调试串口发送自检：只在 P27/UART0 上循环打印（不返回）
 * @note   开机直接进这里，不进开关机流程；正式固件把 DEBUG_UART_TX_TEST 设 0
 */
static void debug_uart_tx_test_loop(void)
{
    while (1) {
        SYS_WDT_FEED();
        LOG("uart0 P27 test\n");
    }
}
#endif

#if DEBUG_DISPLAY_PIN_TEST
/**
 * @brief  显示线通断自测：完全不跑 AIP650 协议，只让 P14/P15 每 500 ms 翻一次（不返回）
 * @note   万用表在**模块端**量这两根线：应随 500 ms 在 0 / 高 之间跳变。
 *         不跳 = 排线断/焊点不通；跳了但屏不亮 = 芯片/供电/协议，与线无关
 */
static void debug_display_pin_test_loop(void)
{
    bsp_pin_power_enable(BSP_POWER_ON);
    bsp_tick_delay_ms(POWER_ON_SETTLE_MS);
    bsp_display_pin_init();

    while (1) {
        SYS_WDT_FEED();
        PIN_DISPLAY_CLK = 0;
        PIN_DISPLAY_DIN = 0;
        bsp_tick_delay_ms(500u);
        PIN_DISPLAY_CLK = 1;
        PIN_DISPLAY_DIN = 1;
        bsp_tick_delay_ms(500u);
    }
}
#endif

/**
 * @brief  主程序
 */
void main(void)
{
    system_bring_up();

#if DEBUG_UART_TX_TEST && USER_DEBUG_LOG_ENABLE
    debug_uart_tx_test_loop(); // 自检模式：只跑调试串口发送
#endif


#if DEBUG_DISPLAY_PIN_TEST
    debug_display_pin_test_loop(); // 通断自测：只翻 P14/P15 电平
#endif

#if DISPLAY_SELFTEST
    /* 自检走**正常开机路径**：app_power_on_enter() 负责 P03 上电、显示两线、AIP650 初始化、
     * 电池与指示灯，同时把 power_state 置成 ON。这样自检里的 selftest_wait() 才有效
     * （它按电源状态判断"是否被关机"），长按 K1 2 s 也能正常关机退出自检。
     * 以前是自检块自己做上电、跳过 app_power，结果 power_state 恒为 OFF：
     * 等待函数第一拍就返回，图案节奏全失效，长按也关不了机。 */
    app_power_init();
    app_power_on_enter();
    app_display_selftest(); // 自检模式：只跑显示图案，长按 K1 退出
#endif

    app_power_init();

    while (1) {
        // 关机态：阻塞在低功耗/等长按，长按 2 s 后返回
        app_power_off_loop();

        // 开机：上电 + 外设初始化，然后进入轮询显示
        app_power_on_enter();

        receiver_init(&probe_receiver, probe_frame);
        app_master_start();
        app_display_init();
        bsp_buzzer_chirp(1u); // 开机短鸣一声

#if USER_DEBUG_LOG_ENABLE
        LOG("\r\n[BOOT] disp fw %u.%u\r\n", (uint16)FIRMWARE_VERSION_MAJOR, (uint16)FIRMWARE_VERSION_MINOR);
#endif

        while (app_power_is_on() != 0u) {
            // 如果没有关机，则继续轮询显示
            SYS_WDT_FEED();
            board_service_once();
        }

        // 关机后回到 off_loop：等松手 ->（POWER_LOW_POWER_EN=1 时）进 SLEEP
    }
}
