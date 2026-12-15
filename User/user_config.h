// encoding UTF-8
/******************************************************************************
 * 模块：user_config
 * 职责：本工程所有可调常量、开关、寄存器命令集中在这里
 * 注意：改引脚只改 bsp_pin.h；改业务常量改这里
 ******************************************************************************/

#ifndef __USER_CONFIG_H__
#define __USER_CONFIG_H__

/* 调试打印：0 = 关闭（正式版）；1 = printf 走调试口 UART0（P27，只发不收）
 * 注意：USER_DEBUG_LOG_ENABLE=1 时 P27 归调试串口，**绿灯功能被屏蔽**（bsp_pin 里处理）；
 *       485 通信走 UART1（P12/P13/P11），两个口互不干扰
 *
 * 打印一律写 LOG(...)，**并且整条语句用 #if USER_DEBUG_LOG_ENABLE 包起来**：
 *   1 → LOG(...) 就是 printf(...)
 *   0 → 整段不参与编译：格式字符串、参数里的取数函数调用都不占代码空间
 * 为什么不用 "#define LOG(...) printf(__VA_ARGS__)"：Keil C51 不支持可变参数宏，
 * 空宏也做不到"吃掉任意个参数"，所以只能靠调用点的 #if（漏包会编译报错，见下面） */
#define USER_DEBUG_LOG_ENABLE      0

#if USER_DEBUG_LOG_ENABLE
#include <stdio.h>
#define LOG                        printf
#else
/* 关闭打印时 LOG **故意不给定义**：所有 LOG(...) 调用点都用 #if USER_DEBUG_LOG_ENABLE 包起来了
 * （C51 不支持可变参数宏，做不到"调用点自动消失"）。漏包会直接编译报错——这是有意的：
 * 宁可编译不过，也不要把格式字符串和参数求值的代码编进 16 KB Flash。
 * 新增打印时照抄现有写法：整条语句（含参数）包在 #if 里面 */
#endif

// 串口：485 走 UART1（P12/P13/P11），调试打印走 UART0（P27）
#define UART_BAUD_RATE             9600u   // 485 波特率（与探头一致）
#define DEBUG_UART_BAUD_RATE       9600u   // 调试串口波特率（P27；想打快可改 115200，上位机跟着改）
#define BSP_UART_RX_BUFFER_SIZE    64u     // 485 接收环形缓冲，必须是 2 的幂
#define DEBUG_UART_TX_TEST         0u      // 1 = 只跑调试串口自检（P27 上死循环 printf）
/* 等一个字节发完的最长空转次数：9600 8N1 一字节 = 1.042 ms，48 MHz 下约 5 万个时钟；
 * 下面那个 while 在 C51 里约 11 个时钟一圈，一个字节就要 ~4600 圈，取 4 倍余量。
 * 超时只在 UART 真的不动作时才会走完，正常发送是"空闲就立刻返回" */
#define UART_TX_WAIT_LOOPS         20000u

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

// 电池检测（9V 经 1M/220K 分压到 P00）
#define BATTERY_ADC_MAX            4095u
#define BATTERY_ADC_VREF_MV        2400u   // 内部 2.4 V 基准：跟电池、跟 3.3 V 稳压都不相关
#define BATTERY_DIVIDER_R_TOP_K    1000u   // 分压上臂 1 M（2026-12-14 硬件改版）
#define BATTERY_DIVIDER_R_BOTTOM_K 220u    // 分压下臂 220 K
/* 分压比 1220/220 ≈ 5.55：9 V 电池 -> P00 约 1.62 V（< 2.4 V 基准，余量够）
 * 好处是常通电流从 9 V/120K ≈ 75 µA 降到 9 V/1.22M ≈ 7 µA；
 * 代价是源阻抗约 180 kΩ，采样时间要够：ADC 3 MHz × 32 拍 ≈ 10.7 µs，
 * 另外建议 P00 对地并 100 nF（硬件），否则高阻分压的读数会偏低 */
#define BATTERY_LOW_MV             6000u   // 低于此值红灯亮
#define BATTERY_RECOVER_MV         6300u   // 高于此值红灯灭（回差）
#define BATTERY_SETTLE_MS          2000u   // 开机后等电源稳定再采
#define BATTERY_SAMPLE_MS          1000u
#define BATTERY_FILTER_SHIFT       3u      // 8 次平均
/* ADC 时钟与采样时间：分压源阻抗约 180 kΩ（1M∥220K，2026-12-14 硬件改版），
 * 高阻源采样窗不够长的话采样电容充不满、读数偏低。
 * 分频 = n+1，取最大的 0xF → 48 MHz/16 = 3 MHz（手册 ADC 时钟上限 9.6 MHz，取最慢更稳）；
 * 采样时钟 = n+1（0xFF → 256 个，3 MHz 下约 85 µs，对 180 kΩ 源绰绰有余；
 * 一次转换约 90 µs，8 次平均 0.7 ms，1 s 采一次完全够） */
#define ADC_CLOCK_DIV              0xFu
#define ADC_SAMPLE_CLOCKS          0xFFu
/* 等 ADC 转换完成的最大循环数（正常一次约 15 µs；这里给足余量）
 * 超时就让 bsp_adc_read_raw() 返回 0，避免 ADC 异常时主循环死等 */
#define ADC_DONE_WAIT_LOOPS        20000u

/* 按键（移植通用按键驱动 key_driver：CLICK/LONG/HOLD/UP 事件模型）
 * 消抖 = 10 ms 扫描 × 4 拍 ≈ 40 ms（"变化那一拍" + filter_time 次累加才算稳定）
 * long_time × scan_times = 200 × 10 ms = 2 s 长按
 * hold_time 取 u8 上限，HOLD 事件不用（长按到点只发一次） */
#define KEY_SCAN_PERIOD_MS         10u
#define KEY_DEBOUNCE_TIMES         3u
#define KEY_LONG_PRESS_MS          2000u
#define KEY_LONG_COUNT             (KEY_LONG_PRESS_MS / KEY_SCAN_PERIOD_MS)
/* 按键驱动里 press_cnt / long_time 都是 uint8：长按拍数超过 255 会静默截断（3 s 变 0.44 s），
 * 这里编译期挡住 */
#if KEY_LONG_COUNT > 255
#error "KEY_LONG_PRESS_MS / KEY_SCAN_PERIOD_MS 必须 <= 255（按键驱动 press_cnt 是 uint8）"
#endif
#define KEY_HOLD_COUNT             255u
#define KEY_CLICK_DELAY_TIMES      0u      // 松手后下一拍出 CLICK
#define KEY_VALUE_NONE             255u
#define KEY_VALUE_POWER            1u      // K1：P02，开关机/模式
#define KEY_VALUE_UNIT             2u      // K2：P30，单位切换
#define KEY_RELEASE_SETTLE_MS      30u     // 判定"松手"要稳定的时间
#define KEY_WAKE_TIMEOUT_MS        5000u   // 关机态醒着超过此时长强制回睡
/* 关机后等手指松开的最长时间：带着按键睡下去，P02 一直低电平，几十毫秒内就被再次唤醒，
 * 会被当成一次新的按下 -> "关机后又自己开机"。等松手再睡可彻底避免 */
#define POWER_KEY_RELEASE_WAIT_MS  3000u

// 蜂鸣器
#define BUZZER_PASSIVE             0u      // 0 = 有源（P16 低=响）；1 = 无源（TMR1 2.7 kHz 方波）
#define BUZZER_TEST_ON_KEY         0u      // 1 = 台架测试：每次短按响一次滴滴
#define BUZZER_TONE_HZ             2700u
#define BUZZER_ON_MS               80u
#define BUZZER_GAP_MS              120u
#define BUZZER_CHIRP_COUNT         2u      // 入水"滴滴"两声
#define BUZZER_WATER_REPEAT_MS     3000u   // 有水期间每隔 3 s 再"滴滴"两声（每次约 0.28 s）
#define BUZZER_SHUTDOWN_GUARD      40u     // 关机等响完：最多 40 × 10 ms

// 显示
#define DISPLAY_BRIGHTNESS         0u      // 0 = 8 级最亮，7 = 1 级最暗（蓝管+5/3.3 V 下取最亮）
#define DISPLAY_REFRESH_MS         200u
#define DISPLAY_KEEPALIVE_MS       2000u   // 定期重发使能 + 整屏重写（抗干扰自恢复）
#define DISPLAY_MARKER_MS          1000u   // 切页/切单位先显示 C/F/EC 1 s
/* AIP650 位延时：一轮约 13 个时钟，12 → 半周期约 3.3 µs（≈150 kHz）；
 * 2026-12-11 排查"屏全黑"时临时放慢到 40（≈46 kHz）：如果芯片只是被快时钟/长线拖到收不了，
 * 慢下来能救；一帧约 0.44 ms，仍远小于 9600 一个字节的 1.04 ms，不影响串口 */
/* 位延时：一轮约 13 个时钟。12 → 半周期 3.3 µs（≈150 kHz，**超过芯片手册建议的 100 kHz**）；
 * 20 → 半周期约 5.5 µs（≈91 kHz，合规）。慢一点更抗干扰，见 AiP650 应用笔记第 ④ 条 */
#define DISPLAY_DELAY_LOOPS        20u
/* 数码管自检：1 = 开机只跑显示图案（全亮/逐位/逐段/1234/25.3/全灭 循环），0 = 正常固件。
 * 判"屏不亮"时临时改 1：先看开机蜂鸣（1 声 = AIP650 有 ACK，3 声 = 没有），再看图案。 */
#define DISPLAY_SELFTEST           0u
#define DISPLAY_SELFTEST_BRIGHTNESS 0u     // 自检固定 8 级最亮

/* 通断自测：1 = 不跑协议，只让 P14/P15 每 500 ms 翻一次电平（死循环，不返回）。
 * 用万用表在**模块端**量这两根线：应随 500 ms 在 0 / 高 之间跳；
 * 不跳 = 排线断/焊点不通，与协议无关。正常固件必须设 0 */
#define DEBUG_DISPLAY_PIN_TEST      0u
#define DISPLAY_TEMP_MIN_X10       (-700)  // 传感器温度量程 -70.0 ℃
#define DISPLAY_TEMP_MAX_X10       1500    // 传感器温度量程 150.0 ℃
#define DISPLAY_COND_DECIMAL_MAX_X10 9999u // < 1000.0 µS/cm 显示一位小数
#define DISPLAY_COND_RAW_MAX       65534u  // 只有 0xFFFF（疑似异常码）判无效，显示 ----
// 摄氏度 → 华氏度：×9/5 + 320（结果仍是 ×10 单位）
#define TEMP_F_SCALE_NUM           9L
#define TEMP_F_SCALE_DEN           5L
#define TEMP_F_OFFSET              320L

/* 低功耗总开关（关机进 SLEEP）：
 *   1 = 开机：关机后进 SLEEP，长按 K1 唤醒（量产必须为 1，否则关机只是关外设、MCU 仍 48 MHz 跑着）；
 *   0 = 关闭低功耗：关机只关外设（P03 断电、显示/灯灭），MCU 保持运行、原地轮询按键，
 *       串口打印/调试器都还活着，方便台架排查。**电池供电时不要用 0** */
#define POWER_LOW_POWER_EN         1u
#define POWER_ON_SETTLE_MS         100u    // P03 上电到 AIP650 可写（留足上电复位时间）

// 固件版本
#define FIRMWARE_VERSION_MAJOR     0u
#define FIRMWARE_VERSION_MINOR     3u

// 临界区宏
#define SYS_ENTER_CRITICAL_SECTION()   sys_irq_enter_critical()
#define SYS_EXIT_CRITICAL_SECTION()    sys_irq_exit_critical()
#include "bsp_irq.h"

// 喂狗（主循环与阻塞等待里用）
#define SYS_WDT_FEED()                 (WDT_KEY = WDT_KEY_VAL(0xAA))

#endif // __USER_CONFIG_H__
