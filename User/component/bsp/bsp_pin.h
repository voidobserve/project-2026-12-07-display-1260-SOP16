// encoding UTF-8
/******************************************************************************
 * 模块：bsp_pin
 * 职责：显示板的引脚集中定义与初始化（换板只改这一对文件）
 * 引脚（按 12.07 网表 + 脚位和功能.md）：
 *   P12 = 485 TX（接 SP3485 DI）        P13 = 485 RX（接 SP3485 RO）
 *   P11 = 485 DE/RE（高=发，低=收）      P03 = 电源使能（高=探头 9V + 3.3V_SW）
 *   P00 = 电池电压 ADC（100K/20K 分压）  P02 = K1（开关机/模式，按下为低）
 *   P30 = K2（单位切换，按下为低）       P27 = 绿灯、P21 = 红灯（高=亮）
 *   P16 = 蜂鸣器（有源：低=响）          P15 = AIP650 DIN、P14 = AIP650 CLK
 *   P31/P17 = 下载调试（不动）
 * 注意：P14/P15/P16 上电先保持输入（高阻），只在 P03 上电后由
 *       bsp_pin_output_enable() 切成输出，避免给未上电的 AIP650 反灌
 * 注意：P14/P16 在 v0.1 里写反过；以网表 CLK/DIN/BELL 三根网络为准
 ******************************************************************************/

#ifndef __BSP_PIN_H__
#define __BSP_PIN_H__

#include "include.h"

// 引脚号（只在这里写死）
#define PIN_485_TX          P12
#define PIN_485_RX          P13
#define PIN_485_DIR         P11
#define PIN_POWER_EN        P03
#define PIN_BAT_ADC         P00
#define PIN_KEY_POWER       P02
#define PIN_KEY_UNIT        P30
#define PIN_LED_GREEN       P27
#define PIN_LED_RED         P21
#define PIN_BUZZER          P16
#define PIN_DISPLAY_DIN     P15
#define PIN_DISPLAY_CLK     P14

// 有效电平
#define BSP_485_DIR_RX      0u
#define BSP_485_DIR_TX      1u
#define BSP_LED_ON          1u
#define BSP_LED_OFF         0u
#define BSP_POWER_ON        1u
#define BSP_POWER_OFF       0u
#define BSP_BUZZER_ON_LEVEL     0u      // 有源蜂鸣器：低电平响
#define BSP_BUZZER_OFF_LEVEL    1u

// 指示灯编号
#define BSP_LED_GREEN       1u
#define BSP_LED_RED         2u

void  bsp_pin_init(void);
void  bsp_pin_disable_isp(void);     // 关 P31[ISP_CLK]/P17[ISP_DAT] 的烧写/调试映射（IO_MAP bit0=0）
void  bsp_pin_output_enable(void);   // 开机 P03 上电后再把 AIP650/蜂鸣器脚切成输出
void  bsp_pin_485_direction(uint8 direction);
void  bsp_pin_power_enable(uint8 enable);
void  bsp_pin_led_set(uint8 led_index, uint8 on);
void  bsp_pin_buzzer_set(uint8 on);
uint8 bsp_pin_key_power_raw(void);
uint8 bsp_pin_key_unit_raw(void);

#endif // __BSP_PIN_H__
