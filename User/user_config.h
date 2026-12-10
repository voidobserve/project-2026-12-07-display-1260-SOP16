// encoding UTF-8
/******************************************************************************
 * 模块：user_config
 * 职责：本工程所有可调常量、开关、寄存器命令集中在这里
 * 注意：改引脚只改 bsp_pin.h；改业务常量改这里
 ******************************************************************************/

#ifndef __USER_CONFIG_H__
#define __USER_CONFIG_H__

/* 调试打印：0 = 关闭（正式版）；1 = printf 走 485（UART0/P12）
 * 注意：485 上还挂着探头，打印内容探头会当坏帧丢弃，但会打断轮询节奏，
 *       只在"拔掉探头、单独看主板"时打开 */
#define USER_DEBUG_LOG_ENABLE      0

// 串口
#define UART_BAUD_RATE             9600u
#define BSP_UART_RX_BUFFER_SIZE    64u     // 必须是 2 的幂
#define UART_LOG_BUFFER_SIZE       80u     // 调试打印按行缓冲，遇到 \n 整行发（只调试版用）
#define UART_LOG_BUSY_WAIT_MS      500u    // 等 Modbus 事务结束再打印，最多等这么久

// 探头（Modbus 从站）
#define PROBE_MODBUS_ADDR          0x02u
#define RECEIVER_FRAME_MAX         32u
#define RECEIVER_FRAME_MIN         4u
#define FRAME_IDLE_MS              4u      // 9600 下 3.5 字符 = 3.646 ms

// 探头寄存器地址
#define PROBE_REG_STATUS           0x0002u  // bit0 数据有效；bit1 传感器故障；bit2 调试
#define PROBE_REG_FAULT            0x0003u
#define PROBE_REG_TEMP             0x0004u  // ×10 ℃，有符号
#define PROBE_REG_COND             0x0005u  // ×10 µS/cm
#define PROBE_REG_TDS              0x0006u  // ×10 ppm（本版不显示）
#define PROBE_REG_LEVEL            0x0007u  // 0/1

/* 每次读 0x0002~0x0007 共 6 个寄存器：状态/故障/温度/电导率/TDS/液位
 * 一次读完的好处：状态位和测量值同一帧，不会"状态说有效、数据却是上一轮" */
#define PROBE_POLL_REG_START       PROBE_REG_STATUS
#define PROBE_POLL_REG_COUNT       6u
#define PROBE_POLL_BYTES           (PROBE_POLL_REG_COUNT * 2u)
#define PROBE_POLL_FRAME_MIN       (5u + PROBE_POLL_BYTES)
#define PROBE_STATUS_DATA_VALID    0x0001u

// 上电与轮询时序
#define PROBE_POWER_ON_DELAY_MS    1500u   // 探头 9V 上电到开始应答
#define PROBE_RESP_TIMEOUT_MS      100u    // 单次应答超时
#define PROBE_RETRY_MAX            2u      // 单次请求重试次数
#define PROBE_POLL_PERIOD_MS       1000u   // 正常轮询周期（显示 1 s 内更新）
#define PROBE_OFFLINE_FAIL_COUNT   3u      // 连续失败几次判离线（显示 nC）

// 电池检测（9V 经 100K/20K 分压到 P00）
#define BATTERY_ADC_MAX            4095u
#define BATTERY_ADC_VREF_MV        3300u
#define BATTERY_DIVIDER_R_TOP_K    100u
#define BATTERY_DIVIDER_R_BOTTOM_K 20u
#define BATTERY_LOW_MV             6000u   // 低于此值红灯亮
#define BATTERY_RECOVER_MV         6300u   // 高于此值红灯灭（回差）
#define BATTERY_SETTLE_MS          2000u   // 开机后等电源稳定再采
#define BATTERY_SAMPLE_MS          1000u
#define BATTERY_FILTER_SHIFT       3u      // 8 次平均
/* ADC 时钟与采样时间：分压源阻抗约 16.7 kΩ（100K∥20K），默认 5 个采样时钟偏短；
 * 分频 = n+1（0x7 → 48 MHz/8 = 6 MHz），采样时钟 = n+1（0x1F → 32 个 ≈ 5.3 µs） */
#define ADC_CLOCK_DIV              0x7u
#define ADC_SAMPLE_CLOCKS          0x1Fu

/* 按键（移植通用按键驱动 key_driver：CLICK/LONG/HOLD/UP 事件模型）
 * scan_times × filter_time = 10 ms × 3 = 30 ms 消抖
 * long_time × scan_times = 200 × 10 ms = 2 s 长按
 * hold_time 取 u8 上限，HOLD 事件不用（长按到点只发一次） */
#define KEY_SCAN_PERIOD_MS         10u
#define KEY_DEBOUNCE_TIMES         3u
#define KEY_LONG_PRESS_MS          2000u
#define KEY_LONG_COUNT             (KEY_LONG_PRESS_MS / KEY_SCAN_PERIOD_MS)
#define KEY_HOLD_COUNT             255u
#define KEY_CLICK_DELAY_TIMES      0u      // 松手后下一拍出 CLICK
#define KEY_VALUE_NONE             255u
#define KEY_VALUE_POWER            1u      // K1：P02，开关机/模式
#define KEY_VALUE_UNIT             2u      // K2：P30，单位切换
#define KEY_RELEASE_SETTLE_MS      30u     // 判定"松手"要稳定的时间
#define KEY_WAKE_TIMEOUT_MS        5000u   // 关机态醒着超过此时长强制回睡

// 蜂鸣器
#define BUZZER_PASSIVE             0u      // 0 = 有源（P16 低=响）；1 = 无源（TMR1 2.7 kHz 方波）
#define BUZZER_TEST_ON_KEY         0u      // 1 = 台架测试：每次短按响一次滴滴
#define BUZZER_TONE_HZ             2700u
#define BUZZER_ON_MS               80u
#define BUZZER_GAP_MS              120u
#define BUZZER_CHIRP_COUNT         2u      // 入水"滴滴"两声
#define BUZZER_SHUTDOWN_GUARD      40u     // 关机等响完：最多 40 × 10 ms

// 显示
#define DISPLAY_BRIGHTNESS         0u      // 0 = 8 级最亮，7 = 1 级最暗（蓝管+5/3.3 V 下取最亮）
#define DISPLAY_REFRESH_MS         200u
#define DISPLAY_KEEPALIVE_MS       2000u   // 定期重发使能 + 整屏重写（抗干扰自恢复）
#define DISPLAY_MARKER_MS          1000u   // 切页/切单位先显示 C/F/EC 1 s
#define DISPLAY_DELAY_LOOPS        12u     // 位延时约 2.5 µs（≈200 kHz 上限以内）
/* 数码管自检：1 = 开机后只跑显示自检（图案 + 蜂鸣器报 ACK），0 = 正常固件。
 * 上板排查"屏不亮"时临时改 1，烧完看蜂鸣：1 短鸣 = AIP650 有 ACK；
 * 3 短鸣 = 没有 ACK。之后屏幕按 全亮 / 逐位 / 逐段 / 全灭 循环，
 * 每轮切换一次"第 9 拍是否释放 DIN"两种写法，用来排除 ACK 影响。 */
#define DISPLAY_SELFTEST           0u
/* 正常模式下开机用蜂鸣器报 AIP650 ACK：1 短鸣 = 有应答，3 短鸣 = 无应答（排查用） */
#define DISPLAY_ACK_REPORT         0u
#define DISPLAY_SELFTEST_BRIGHTNESS 0u     // 自检固定 8 级最亮
#define DISPLAY_TEMP_MIN_X10       (-700)  // 传感器温度量程 -70.0 ℃
#define DISPLAY_TEMP_MAX_X10       1500    // 传感器温度量程 150.0 ℃
#define DISPLAY_COND_DECIMAL_MAX_X10 9999u // < 1000.0 µS/cm 显示一位小数
#define DISPLAY_COND_RAW_MAX       65534u  // 只有 0xFFFF（疑似异常码）判无效，显示 ----
// 摄氏度 → 华氏度：×9/5 + 320（结果仍是 ×10 单位）
#define TEMP_F_SCALE_NUM           9L
#define TEMP_F_SCALE_DEN           5L
#define TEMP_F_OFFSET              320L

// 低功耗
#define POWER_LOW_POWER_EN         1u      // 1 = 关机进 SLEEP；0 = 只关外设（调试用）
#define POWER_ON_SETTLE_MS         100u    // P03 上电到 AIP650 可写（留足上电复位时间）

// 固件版本
#define FIRMWARE_VERSION_MAJOR     0u
#define FIRMWARE_VERSION_MINOR     2u

// 临界区宏
#define SYS_ENTER_CRITICAL_SECTION()   sys_irq_enter_critical()
#define SYS_EXIT_CRITICAL_SECTION()    sys_irq_exit_critical()

// 喂狗（主循环与阻塞等待里用）
#define SYS_WDT_FEED()                 (WDT_KEY = WDT_KEY_VAL(0xAA))

#endif // __USER_CONFIG_H__
