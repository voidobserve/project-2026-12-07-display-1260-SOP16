// encoding UTF-8
/******************************************************************************
 * 模块：bsp_display
 * 职责：AIP650 两线驱动（软件模拟时序）
 * 时序：起始 = CLK 高时 DIN 由高变低；停止 = CLK 高时 DIN 由低变高；
 *       数据 MSB 先出，CLK 上升沿锁存，第 9 位（ACK）忽略
 ******************************************************************************/

#include "bsp_display.h"
#include "bsp_pin.h"
#include "user_config.h"
#include <intrins.h>

#define DISPLAY_CMD_CONTROL     0x48u
#define DISPLAY_CMD_DIGIT1      0x68u
#define DISPLAY_CMD_DIGIT_STEP  0x02u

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

    /* 第 9 个时钟（ACK 槽）：把 DIN 释放成高阻，避免与从机 ACK 对拉（板内无串阻）；
     * 这一位 AIP650 本身忽略 */
    P1_MD1 &= (uint8)~GPIO_P15_MODE_SEL(0x3);   // DIN 切输入（高阻）
    PIN_DISPLAY_CLK = 0;
    display_delay();
    PIN_DISPLAY_CLK = 1;
    display_delay();
    PIN_DISPLAY_CLK = 0;
    PIN_DISPLAY_DIN = 1;                        // 先把锁存器写高
    P1_MD1 |= GPIO_P15_MODE_SEL(0x1);           // 再切回输出
}

/**
 * @brief  一帧：命令 + 数据
 * @param  command 命令字节（0x48 控制 / 0x68~0x6E 四位）
 * @param  value 数据字节（段码或亮度）
 */
static void display_write_frame(uint8 command, uint8 value)
{
    display_start();
    display_write_byte(command);
    display_write_byte(value);
    display_stop();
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
 * @brief  初始化：关显示 → 清 4 位显存 → 按亮度开显示（手册要求先写 RAM 再开）
 */
void bsp_display_init(void)
{
    uint8 digit;
    uint8 command;

    display_write_frame(DISPLAY_CMD_CONTROL, 0x00u);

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
        display_write_frame(command, segments[digit]);
        command = (uint8)(command + DISPLAY_CMD_DIGIT_STEP);
    }
}

