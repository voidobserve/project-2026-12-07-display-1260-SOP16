// encoding UTF-8
/******************************************************************************
 * 模块：bsp_buzzer
 * 职责：蜂鸣器"滴滴"节奏（非阻塞），音源可用宏切换
 *   BUZZER_PASSIVE = 0：有源蜂鸣器，P16 低电平即响
 *   BUZZER_PASSIVE = 1：无源压电，TMR1 中断翻转 P16 出 2.7 kHz 方波
 * 节电：只在需要时响几十毫秒，其余时间 TMR1 停计数、引脚保持不响电平
 ******************************************************************************/

#ifndef __BSP_BUZZER_H__
#define __BSP_BUZZER_H__

#include "include.h"

void  bsp_buzzer_init(void);
void  bsp_buzzer_chirp(uint8 count);   /* 响 count 声，非阻塞 */
void  bsp_buzzer_task(void);
uint8 bsp_buzzer_busy(void);           /* 1 = 还在响/还没响完 */

#endif /* __BSP_BUZZER_H__ */
