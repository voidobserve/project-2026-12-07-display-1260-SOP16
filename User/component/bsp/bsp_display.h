// encoding UTF-8
/******************************************************************************
 * 模块：bsp_display
 * 职责：AIP650（AiP650E）四位共阴数码管驱动，两线接口（P15=DIN、P14=CLK）
 * 协议：类 I2C，无地址；每帧 = 命令字节 + 数据字节
 *   0x48 控制（bit0 开显示，bit3 七/八段，bit6..4 亮度）
 *   0x68/0x6A/0x6C/0x6E 写第 1~4 位段码（bit0=A ... bit6=G, bit7=DP）
 * 注意：`bsp_display_init()` 先开显示 → 清 4 位显存 → 再开一次显示；每换一次显示要发 4 帧
 *       第 9 个时钟只放开 DIN（切输入），不能推挽——那一拍是芯片在驱动
 ******************************************************************************/

#ifndef __BSP_DISPLAY_H__
#define __BSP_DISPLAY_H__

#include "include.h"
#include "user_config.h"

#define DISPLAY_DIGITS      4u

void bsp_display_init(void);
void bsp_display_pin_init(void);                      // P14/P15 切成输出（空闲高），不碰 P03
void bsp_display_off(void);                           // 关显示（关机前调用）
void bsp_display_set_brightness(uint8 brightness);    // 0=最亮，7=最暗
void bsp_display_show(const uint8 *segments);         // 4 字节段码，左→右

#if DISPLAY_SELFTEST
void bsp_display_ack_clear(void);                     // 清 ACK 标志（值由 report 打印）
#endif

#if USER_DEBUG_LOG_ENABLE
void  bsp_display_report(uint8 tag);                  // 打印显示口电平/模式/帧数/ACK
#define BSP_DISPLAY_REPORT(tag)   bsp_display_report(tag)
#else
#define BSP_DISPLAY_REPORT(tag)   ((void)0)
#endif

#endif // __BSP_DISPLAY_H__
