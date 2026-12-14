// encoding UTF-8
/******************************************************************************
 * 模块：bsp_display
 * 职责：AIP650 两线驱动（软件模拟时序）
 * 时序：起始 = CLK 高时 DIN 由高变低；停止 = CLK 高时 DIN 由低变高；
 *       数据 MSB 先出，CLK 上升沿锁存；第 9 拍放开 DIN，芯片把它拉低就是应答
 * 分层：这一层只负责"把一帧写到芯片"，显示什么由 app_display 决定
 ******************************************************************************/

#include "bsp_display.h"
#include "bsp_pin.h"
#include "bsp_irq.h"
#include "user_config.h"
#include <intrins.h>

#define DISPLAY_CMD_CONTROL    0x48u
#define DISPLAY_CMD_DIGIT1     0x68u
#define DISPLAY_CMD_DIGIT_STEP 0x02u

/* 标准共阴码的位定义（app 层统一用这个约定） */
#define DISPLAY_BIT_A  0x01u
#define DISPLAY_BIT_B  0x02u
#define DISPLAY_BIT_C  0x04u
#define DISPLAY_BIT_D  0x08u
#define DISPLAY_BIT_E  0x10u
#define DISPLAY_BIT_F  0x20u
#define DISPLAY_BIT_G  0x40u
#define DISPLAY_BIT_DP 0x80u

/* 本板实测（自检逐段）数据位 → 段：bit0=A bit1=F bit2=B bit3=G
 * bit4=C bit5=DP bit6=D bit7=E；与数据手册 SG1..SG7 的顺序不同 */
#define DISPLAY_HW_A  0x01u
#define DISPLAY_HW_F  0x02u
#define DISPLAY_HW_B  0x04u
#define DISPLAY_HW_G  0x08u
#define DISPLAY_HW_C  0x10u
#define DISPLAY_HW_DP 0x20u
#define DISPLAY_HW_D  0x40u
#define DISPLAY_HW_E  0x80u

#if USER_DEBUG_LOG_ENABLE
static uint16 display_frame_count; // 已经写完的帧数（诊断用）
#endif

#if DISPLAY_SELFTEST
static uint8 display_ack_seen; // 1 = 读到过芯片应答
#endif

/**
 * @brief  标准共阴码 → 本板 AIP650 实际位序
 * @param  seg_code 标准码：bit0=A … bit6=G，bit7=DP
 * @return 写进 AIP650 的字节
 */
static uint8 display_map_segments(uint8 seg_code)
{
    uint8 mapped = 0u;

    // clang-format off
    if ((seg_code & DISPLAY_BIT_A) != 0u)  { mapped |= DISPLAY_HW_A; }
    if ((seg_code & DISPLAY_BIT_F) != 0u)  { mapped |= DISPLAY_HW_F; }
    if ((seg_code & DISPLAY_BIT_B) != 0u)  { mapped |= DISPLAY_HW_B; }
    if ((seg_code & DISPLAY_BIT_G) != 0u)  { mapped |= DISPLAY_HW_G; }
    if ((seg_code & DISPLAY_BIT_C) != 0u)  { mapped |= DISPLAY_HW_C; }
    if ((seg_code & DISPLAY_BIT_DP) != 0u) { mapped |= DISPLAY_HW_DP; }
    if ((seg_code & DISPLAY_BIT_D) != 0u)  { mapped |= DISPLAY_HW_D; }
    if ((seg_code & DISPLAY_BIT_E) != 0u)  { mapped |= DISPLAY_HW_E; }
    // clang-format on
    return mapped;
}

/**
 * @brief  位延时：约 3 µs 半周期（≈150 kHz，留足 AIP650 时序余量）
 * @note   用 volatile 计数，防止优化器把空循环消掉
 */
static void display_delay(void)
{
    volatile uint8 i;

    for (i = 0u; i < DISPLAY_DELAY_LOOPS; i++) {
        _nop_();
    }
}

/**
 * @brief  第 9 个时钟（ACK 槽）：放开 DIN，让芯片把它拉低表示应答
 * @note   必须放开（DIN 切输入）：这一拍是芯片在驱动 DIN，我们保持推挽会把帧丢掉
 *         （实测：保持推挽那版点不亮，放开这版正常）
 */
static void display_ack_slot(void)
{
#if (DISPLAY_LINES_OPEN_DRAIN)
    PIN_DISPLAY_DIN = 1; // 开漏：写 1 就是放手（高阻），由上拉拉高，不用改引脚模式
#else
    // 数据脚切换为输入模式
    // P1_PU |= GPIO_P15_PULL_UP(0x01); // 上拉
    P1_MD1 &= (uint8)~GPIO_P15_MODE_SEL(0x3); // 输入模式
#endif

    /* 第 9 拍：CLK 先确保为低，再拉高——保证这一拍一定有一个上升沿
     * （display_write_byte 现在每拍结束都把 CLK 拉低，这句是兜底，正常不会产生边沿） */
    PIN_DISPLAY_CLK = 0;
    display_delay();
    PIN_DISPLAY_CLK = 1;
    display_delay();

#if DISPLAY_SELFTEST
    if (PIN_DISPLAY_DIN == 0u) {
        display_ack_seen = 1u;
    }
#endif

    PIN_DISPLAY_CLK = 0;
#if (DISPLAY_LINES_OPEN_DRAIN)
    PIN_DISPLAY_DIN = 1; // 保持放手，下一拍由 display_start/write_byte 自己设电平
#else
    // PIN_DISPLAY_DIN = 1;              // 先把锁存器写高
    P1_MD1 |= GPIO_P15_MODE_SEL(0x1); // 再切回输出
#endif
}

/**
 * @brief  起始条件：CLK 高时 DIN 由高变低
 */
static void display_start(void)
{
    // 数据脚设置为输出模式
    P1_MD1 &= (uint8)~GPIO_P15_MODE_SEL(0x3);
    P1_MD1 |= GPIO_P15_MODE_SEL(0x1);
    FOUT_S15 = GPIO_FOUT_AF_FUNC;
    // P1_MD1 &= (uint8)~GPIO_P14_MODE_SEL(0x3);
    // P1_MD1 |= GPIO_P14_MODE_SEL(0x1);
    // FOUT_S14 = GPIO_FOUT_AF_FUNC;

    PIN_DISPLAY_DIN = 1;
    PIN_DISPLAY_CLK = 1;
    display_delay();
    PIN_DISPLAY_DIN = 0;
    display_delay();
    PIN_DISPLAY_CLK = 0;
}

/**
 * @brief  停止条件：CLK 高时 DIN 由低变高
 */
static void display_stop(void)
{
    // 数据脚设置为输出模式
    P1_MD1 &= (uint8)~GPIO_P15_MODE_SEL(0x3);
    P1_MD1 |= GPIO_P15_MODE_SEL(0x1);
    FOUT_S15 = GPIO_FOUT_AF_FUNC;

    PIN_DISPLAY_CLK = 0;
    PIN_DISPLAY_DIN = 0;
    display_delay();
    PIN_DISPLAY_CLK = 1;
    display_delay();
    PIN_DISPLAY_DIN = 1;
    display_delay();
}

/**
 * @brief  写一个字节（MSB 先出，CLK 上升沿锁存，最后补第 9 拍）
 * @param  value 要发的字节
 */
static void display_write_byte(uint8 value)
{
    uint8 bit_index;

    // 数据脚设置为输出模式
    P1_MD1 &= (uint8)~GPIO_P15_MODE_SEL(0x3);
    P1_MD1 |= GPIO_P15_MODE_SEL(0x1);
    FOUT_S15 = GPIO_FOUT_AF_FUNC;

    for (bit_index = 0u; bit_index < 8u; bit_index++) {
        PIN_DISPLAY_DIN = ((value & 0x80u) != 0u) ? 1 : 0;
        display_delay();
        PIN_DISPLAY_CLK = 1;
        display_delay();
        PIN_DISPLAY_CLK = 0;
        value = (uint8)(value << 1);
    }

    display_ack_slot();
}

/**
 * @brief  一帧：起始 + 命令字节 + 数据字节 + 停止
 * @param  command 命令字节（0x48 控制 / 0x68~0x6E 四位）
 * @param  value   数据字节（段码或亮度）
 * @note   整帧关中断：一帧约 0.4 ms，被 485/UART/TMR0 中断拉长的话芯片会丢帧；
 *         9600 一个字节 1.04 ms，关 0.4 ms 不会丢串口数据
 */
static void display_write_frame(uint8 command, uint8 value)
{
    sys_irq_enter_critical();

    display_start();
    display_write_byte(command);
    display_write_byte(value);
    display_stop();

    sys_irq_exit_critical();

#if USER_DEBUG_LOG_ENABLE
    display_frame_count++;
#endif
}

/**
 * @brief  设置亮度（0 = 最亮，7 = 最暗），同时开显示（八段模式，DP 可用）
 * @param  brightness 亮度 0（最亮）~7（最暗）
 */
void bsp_display_set_brightness(uint8 brightness)
{
    uint8 control_value;

    control_value = (uint8)((((uint16)brightness & 0x07u) << 4) | 0x01u);
    display_write_frame(DISPLAY_CMD_CONTROL, control_value);
}

/**
 * @brief  显示两线切成输出（P14=CLK、P15=DIN），空闲电平为高
 * @note   只负责引脚方向，**不碰 P03**：AIP650 的电源在 P03 那一路，必须先上电再调本函数。
 *         FOUT 也要交回 GPIO，否则引脚可能还挂在某个复用功能上、锁存器写什么都不生效
 */
void bsp_display_pin_init(void)
{
    /* 内部上拉常开（推挽模式下也无害）：第 9 拍放开 DIN 之后，线会被拉回**高**，
     * 只有芯片真的应答才读得到低。没有上拉时线会保持上一拍的电平——而命令字节都以 0 结尾，
     * 于是"读到低"什么都证明不了（实测抓波形确认过这个假 ACK）。 */
    // P1_PU |= (uint8)(GPIO_P15_PULL_UP(0x1) | GPIO_P14_PULL_UP(0x1));

#if (DISPLAY_LINES_OPEN_DRAIN)
    /* 开漏 + 上拉：写 1 时引脚高阻，由上拉拉高（边沿缓、能拉到模块的 VCC） */
    P1_ODN |= (uint8)(GPIO_P15_ODN_EN(0x1) | GPIO_P14_ODN_EN(0x1));
#else
    // P1_ODN &= (uint8) ~(GPIO_P15_ODN_EN(0x1) | GPIO_P14_ODN_EN(0x1));
#endif

    P1_MD1 &= (uint8)~GPIO_P15_MODE_SEL(0x3);
    P1_MD1 |= GPIO_P15_MODE_SEL(0x1);
    FOUT_S15 = GPIO_FOUT_AF_FUNC;
    P1_MD1 &= (uint8)~GPIO_P14_MODE_SEL(0x3);
    P1_MD1 |= GPIO_P14_MODE_SEL(0x1);
    FOUT_S14 = GPIO_FOUT_AF_FUNC;
    // P1_DRV5 |= GPIO_P15_DRV_SEL(0x1F);   // 驱动电流（0x0=4mA 最小 … 0x1F=64mA）：抗振铃要往小调
    // P1_DRV4 |= GPIO_P14_DRV_SEL(0x1F);

    PIN_DISPLAY_DIN = 1;
    PIN_DISPLAY_CLK = 1;
}

/**
 * @brief  初始化：先开显示 → 清 4 位显存 → 再开一次显示（确保使能生效）
 * @note   规格书写 SYSOFF 时"不显示"，但没写是否禁止写显存；先使能再写最稳。
 */
void bsp_display_init(void)
{
    uint8 digit;
    uint8 command;

    bsp_display_set_brightness(DISPLAY_BRIGHTNESS);

    command = DISPLAY_CMD_DIGIT1;
    for (digit = 0u; digit < DISPLAY_DIGITS; digit++) {
        display_write_frame(command, 0x00u);
        command = (uint8)(command + DISPLAY_CMD_DIGIT_STEP);
    }

    bsp_display_set_brightness(DISPLAY_BRIGHTNESS);
}

/**
 * @brief  关显示（关机前调用；P03 断电后 AIP650 本来也会灭，这里先主动关一次）
 */
void bsp_display_off(void)
{
    display_write_frame(DISPLAY_CMD_CONTROL, 0x00u);
}

/**
 * @brief  刷新 4 位显示
 * @param  segments : 段码数组，[0] = 最左位；bit0=A…bit6=G, bit7=DP
 */
void bsp_display_show(const uint8 *segments)
{
    uint8 digit;
    uint8 command;

    command = DISPLAY_CMD_DIGIT1;
    for (digit = 0u; digit < DISPLAY_DIGITS; digit++) {
        display_write_frame(command, display_map_segments(segments[digit]));
        command = (uint8)(command + DISPLAY_CMD_DIGIT_STEP);
    }
}

#if DISPLAY_SELFTEST
/**
 * @brief  自检：清 ACK 标志（ack 的当前值由 bsp_display_report 打出来）
 */
void bsp_display_ack_clear(void)
{
    display_ack_seen = 0u;
}
#endif

#if USER_DEBUG_LOG_ENABLE
/**
 * @brief  诊断：打印显示口电平、引脚模式、累计帧数与 ACK
 * @param  tag 调用点标记（0=开机初始化后，1=自检第一屏前，2=自检第一屏后，3=每轮开始）
 * @note   判"屏不亮"用：
 *         - `frames` 不涨 → `bsp_display_show()`/`_init()` 根本没跑（流程没到，或卡在别处）；
 *         - `md1` 的低 6 位不是 0x15 → P14/P15/P16 没切成输出（bit0/2/4 各为 1 才对）；
 *         - `frames` 在涨、`p03=1` → 字节确实发出去了，剩下是芯片/接线/电平的问题
 */
void bsp_display_report(uint8 tag)
{
    uint8 power_level;
    uint8 mode_value;
    uint8 din_low;
    uint8 din_high;
    uint8 clk_low;
    uint8 clk_high;

    /* 顺手自测两根线：先拉低读、再拉高读。正常应该是 "01"（拉低读到 0、拉高读到 1）；
     * 读到 "00" 或 "11" 说明引脚被外部钳住了（对地/对电源短路、或模块一直拉着） */
    PIN_DISPLAY_DIN = 0;
    din_low = (PIN_DISPLAY_DIN != 0) ? 1u : 0u;
    PIN_DISPLAY_DIN = 1;
    din_high = (PIN_DISPLAY_DIN != 0) ? 1u : 0u;
    PIN_DISPLAY_CLK = 0;
    clk_low = (PIN_DISPLAY_CLK != 0) ? 1u : 0u;
    PIN_DISPLAY_CLK = 1;
    clk_high = (PIN_DISPLAY_CLK != 0) ? 1u : 0u;

    power_level = (PIN_POWER_EN != 0) ? 1u : 0u;
    mode_value = (uint8)P1_MD1;

#if DISPLAY_SELFTEST
    printf("[DSP] tag=%u p03=%u md1=%02X frames=%u ack=%u din=%u%u clk=%u%u\r\n", (unsigned)tag, (unsigned)power_level,
           (unsigned)mode_value, (unsigned)display_frame_count, (unsigned)display_ack_seen, (unsigned)din_low,
           (unsigned)din_high, (unsigned)clk_low, (unsigned)clk_high);
#else
    printf("[DSP] tag=%u p03=%u md1=%02X frames=%u din=%u%u clk=%u%u\r\n", (unsigned)tag, (unsigned)power_level,
           (unsigned)mode_value, (unsigned)display_frame_count, (unsigned)din_low, (unsigned)din_high,
           (unsigned)clk_low, (unsigned)clk_high);
#endif
}
#endif
