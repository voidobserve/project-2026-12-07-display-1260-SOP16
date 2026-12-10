// encoding UTF-8
/******************************************************************************
 * 模块：bsp_display
 * 职责：AIP650（AiP650E）四位共阴数码管驱动，两线接口（P15=DIN、P14=CLK）
 * 协议：类 I2C，无地址；每帧 = 命令字节 + 数据字节
 *   0x48 控制（bit0 开显示，bit3 七/八段，bit6..4 亮度）
 *   0x68/0x6A/0x6C/0x6E 写第 1~4 位段码（bit0=A ... bit6=G, bit7=DP）
 * 注意：上电要先写显存、再开显示；每换一次显示要发 4 帧
 ******************************************************************************/

#ifndef __BSP_DISPLAY_H__
#define __BSP_DISPLAY_H__

#include "include.h"
#include "user_config.h"

#define DISPLAY_DIGITS      4u

void bsp_display_init(void);
void bsp_display_off(void);                           // 关显示（关机前调用）
void bsp_display_set_brightness(uint8 brightness);   // 0=最亮，7=最暗
void bsp_display_show(const uint8 *segments);         // 4 字节段码，左→右

#if (DISPLAY_SELFTEST) || (DISPLAY_ACK_REPORT)
void  bsp_display_set_ack_mode(uint8 release_mode);   // 1=第 9 拍释放 DIN，0=推挽拉高
uint8 bsp_display_ack_ok(void);                       // 上一帧是否有 ACK
void  bsp_display_ack_clear(void);                    // 清 ACK 标志
#endif

#endif // __BSP_DISPLAY_H__
