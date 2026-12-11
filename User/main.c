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
    bsp_tick_init();
    bsp_key_init();
    bsp_buzzer_init();

#if USER_DEBUG_LOG_ENABLE
    bsp_uart0_init(); // 调试口（UART0/P27）：上电一次就够，睡眠醒来再补一次
#endif
    bsp_uart1_init(); // 485（UART1/P13 复用；P12 到发送时才路由，避免倒灌）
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

    receiver_poll(&probe_receiver);
    if (receiver_take_frame(&probe_receiver, probe_frame, &frame_length) != 0u) {
        app_master_handle_frame(probe_frame, frame_length);
        LOG("[FRM] v=%u t=%d c=%u lv=%u\r\n", (uint8)app_master_is_valid(),
            (int)app_master_temperature_x10(), (unsigned)app_master_conductivity_x10(),
            (uint8)app_master_level());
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
        // LOG("uart0 P27 test\n");
        printf("uart0 test\n");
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

#if DISPLAY_SELFTEST 
    app_display_selftest(); // 自检模式：只跑显示图案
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

        LOG("\r\n[BOOT] disp fw %d.%d\r\n", (int)FIRMWARE_VERSION_MAJOR, (int)FIRMWARE_VERSION_MINOR);

        while (app_power_is_on() != 0u) {
            // 如果没有关机，则继续轮询显示
            SYS_WDT_FEED();
            board_service_once();
        }

        // 关机后回到 off_loop：等松手 ->（POWER_LOW_POWER_EN=1 时）进 SLEEP
    }
}