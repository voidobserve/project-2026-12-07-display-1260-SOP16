// encoding UTF-8
/******************************************************************************
 * 模块：bsp_buzzer
 * 职责：蜂鸣器"滴滴"节奏（定时器驱动），音源可用宏切换
 *   BUZZER_PASSIVE = 0：有源蜂鸣器，P16 低电平即响
 *   BUZZER_PASSIVE = 1：无源压电，TMR1 中断翻转 P16 出 2.7 kHz 方波
 * 用法：主循环只调 bsp_buzzer_chirp() 开个头，响/停的节拍由 TMR0 的 1 ms 中断推进
 ******************************************************************************/

#ifndef __BSP_BUZZER_H__
#define __BSP_BUZZER_H__

#include "include.h"

void  bsp_buzzer_init(void);
void  bsp_buzzer_chirp(uint8 count);    // 响 count 声，立刻返回
void  bsp_buzzer_stop(void);            // 立即闭嘴（不等这一声/这一轮响完）
void  bsp_buzzer_tick_1ms(void);        // 1 ms 节拍（TMR0 中断里调用）
uint8 bsp_buzzer_busy(void);            // 1 = 还在响/还没响完

#endif // __BSP_BUZZER_H__
