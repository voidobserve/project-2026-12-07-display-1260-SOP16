// encoding UTF-8
/******************************************************************************
 * 模块：bsp_display
 * 职责：AIP650 两线驱动（软件模拟时序）
 * 时序：起始 = CLK 高时 DIN 由高变低；停止 = CLK 高时 DIN 由低变高；
 *       数据 MSB 先出，CLK 上升沿锁存，第 9 位（ACK）忽略
 ******************************************************************************/

#include "bsp_display.h"
#include "bsp_pin.h"
#include "bsp_irq.h"
#include "user_config.h"
#include <intrins.h>

#define DISPLAY_CMD_CONTROL     0x48u
#define DISPLAY_CMD_DIGIT1      0x68u
#define DISPLAY_CMD_DIGIT_STEP  0x02u

/* 标准共阴码的位定义（app 层统一用这个约定） */
#define DISPLAY_BIT_A    0x01u
#define DISPLAY_BIT_B    0x02u
#define DISPLAY_BIT_C    0x04u
#define DISPLAY_BIT_D    0x08u
#define DISPLAY_BIT_E    0x10u
#define DISPLAY_BIT_F    0x20u
#define DISPLAY_BIT_G    0x40u
#define DISPLAY_BIT_DP   0x80u

/* 本板实测（自检逐段）数据位 → 段：bit0=A bit1=F bit2=B bit3=G
 * bit4=C bit5=DP bit6=D bit7=E；与数据手册 SG1..SG7 的顺序不同 */
#define DISPLAY_HW_A     0x01u
#define DISPLAY_HW_F     0x02u
#define DISPLAY_HW_B     0x04u
#define DISPLAY_HW_G     0x08u
#define DISPLAY_HW_C     0x10u
#define DISPLAY_HW_DP    0x20u
#define DISPLAY_HW_D     0x40u
#define DISPLAY_HW_E     0x80u

/**
 * @brief  标准共阴码 → 本板 AIP650 实际位序
 * @param  seg_code 标准码：bit0=A … bit6=G，bit7=DP
 * @return 写进 AIP650 的字节
 */
static uint8 display_map_segments(uint8 seg_code)
{
    uint8 mapped = 0u;

    if ((seg_code & DISPLAY_BIT_A) != 0u)  { mapped |= DISPLAY_HW_A; }
    if ((seg_code & DISPLAY_BIT_F) != 0u)  { mapped |= DISPLAY_HW_F; }
    if ((seg_code & DISPLAY_BIT_B) != 0u)  { mapped |= DISPLAY_HW_B; }
    if ((seg_code & DISPLAY_BIT_G) != 0u)  { mapped |= DISPLAY_HW_G; }
    if ((seg_code & DISPLAY_BIT_C) != 0u)  { mapped |= DISPLAY_HW_C; }
    if ((seg_code & DISPLAY_BIT_DP) != 0u) { mapped |= DISPLAY_HW_DP; }
    if ((seg_code & DISPLAY_BIT_D) != 0u)  { mapped |= DISPLAY_HW_D; }
    if ((seg_code & DISPLAY_BIT_E) != 0u)  { mapped |= DISPLAY_HW_E; }

    return mapped;
}

/**
 * @brief  位延时：约 2.5 µs 半周期（≈200 kHz，留足 AIP650 时序余量）
 * @note   用 volatile 计数，防止优化器把空循环消掉
 */
static void display_delay(void)
{
    volatile uint8 index;

    for (index = 0u; index < DISPLAY_DELAY_LOOPS; index++) {
        _nop_();
    }
}

#if (DISPLAY_SELFTEST) || (DISPLAY_ACK_REPORT)
static uint8 display_ack_release = 1u;   // 1 = 第 9 拍释放 DIN（正常写法）
static uint8 display_ack_seen;           // 1 = 读到过 ACK
#endif

/**
 * @brief  第 9 个时钟（ACK 槽）：释放 DIN，让从机把 DAT 拉低
 * @note   板内没有串阻，若主控推挽拉高会与从机开漏对拉；自检时可切回
 *         "推挽拉高"的旧写法做对比
 */
static void display_ack_slot(void)
{
    uint8 release;

#if (DISPLAY_SELFTEST) || (DISPLAY_ACK_REPORT)
    release = display_ack_release;
#else
    release = 1u;
#endif

    if (release != 0u) {
        P1_MD1 &= (uint8)~GPIO_P15_MODE_SEL(0x3);   // DIN 切输入（高阻）
    }

    PIN_DISPLAY_CLK = 0;
    display_delay();
    PIN_DISPLAY_CLK = 1;
    display_delay();

#if (DISPLAY_SELFTEST) || (DISPLAY_ACK_REPORT)
    if ((release != 0u) && (PIN_DISPLAY_DIN == 0u)) {
        display_ack_seen = 1u;
    }
#endif

    PIN_DISPLAY_CLK = 0;
    if (release != 0u) {
        PIN_DISPLAY_DIN = 1;                        // 先把锁存器写高
        P1_MD1 |= GPIO_P15_MODE_SEL(0x1);           // 再切回输出
    }
}

/**
 * @brief  起始条件
 */
static void display_start(void)
{
    PIN_DISPLAY_DIN = 1;
    PIN_DISPLAY_CLK = 1;
    display_delay();
    PIN_DISPLAY_DIN = 0;
    display_delay();
    PIN_DISPLAY_CLK = 0;
}

/**
 * @brief  停止条件
 */
static void display_stop(void)
{
    PIN_DISPLAY_CLK = 0;
    PIN_DISPLAY_DIN = 0;
    display_delay();
    PIN_DISPLAY_CLK = 1;
    display_delay();
    PIN_DISPLAY_DIN = 1;
    display_delay();
}

/**
 * @brief  写一个字节（MSB 先出，第 9 个时钟给 ACK 位，忽略）
 * @param  value 要发送的一个字节
 */
static void display_write_byte(uint8 value)
{
    uint8 bit_index;

    for (bit_index = 0u; bit_index < 8u; bit_index++) {
        PIN_DISPLAY_CLK = 0;
        PIN_DISPLAY_DIN = ((value & 0x80u) != 0u) ? 1 : 0;
        display_delay();
        PIN_DISPLAY_CLK = 1;
        display_delay();
        value = (uint8)(value << 1);
    }

    /* 第 9 个时钟（ACK 槽） */
    display_ack_slot();
}

/**
 * @brief  一帧：命令 + 数据
 * @param  command 命令字节（0x48 控制 / 0x68~0x6E 四位）
 * @param  value 数据字节（段码或亮度）
 */
static void display_write_frame(uint8 command, uint8 value)
{
    /* 一帧约 0.4 ms。主循环里 485/UART/TMR0 中断会插进来拉长 CLK 周期，
     * 芯片可能因此丢帧；这里整帧关中断，9600 波特率下 0.4 ms 不会丢字节。 */
    sys_irq_enter_critical();

    display_start();
    display_write_byte(command);
    display_write_byte(value);
    display_stop();

    sys_irq_exit_critical();
}

/**
 * @brief  设置亮度（0 = 最亮，7 = 最暗），同时开显示（八段模式，DP 可用）
 * @param  brightness 亮度 0（最亮）~7（最暗）
 */
void bsp_display_set_brightness(uint8 brightness)
{
    uint8 control_value;

    control_value = (uint8)(((brightness & 0x07u) << 4) | 0x01u);
    display_write_frame(DISPLAY_CMD_CONTROL, control_value);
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
 * @param  segments : 段码数组，[0] = 最左位；bit0=A...bit6=G, bit7=DP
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

#if (DISPLAY_SELFTEST) || (DISPLAY_ACK_REPORT)
/**
 * @brief  自检：设置第 9 拍的写法
 * @param  release_mode 1=释放 DIN（正常写法），0=推挽拉高（旧写法，用于对比）
 */
void bsp_display_set_ack_mode(uint8 release_mode)
{
    display_ack_release = (release_mode != 0u) ? 1u : 0u;
}

/**
 * @brief  自检：上一帧是否读到 AIP650 的 ACK
 * @return 1=读到 ACK（芯片在应答），0=没有
 */
uint8 bsp_display_ack_ok(void)
{
    return display_ack_seen;
}

/**
 * @brief  自检：清 ACK 标志
 */
void bsp_display_ack_clear(void)
{
    display_ack_seen = 0u;
}
#endif