// encoding UTF-8
/******************************************************************************
 * 模块：bsp_tick
 * 职责：TMR0 1 ms 系统节拍（48 MHz / 128 = 375 kHz，375 个计数 = 1 ms）
 * 上下文：bsp_tick_init() 之后、EA=1 之前不要调用 bsp_tick_delay_ms()
 * 依赖：include.h、bsp_irq.h
 ******************************************************************************/

#ifndef __BSP_TICK_H__
#define __BSP_TICK_H__

#include "include.h"

/* 周期值 = 系统时钟 / 分频 / 1000 - 1 = 48000000/128/1000-1 = 374 */
#define BSP_TICK_1MS_PERIOD     ((SYSCLK / 128u / 1000u) - 1u)

void   bsp_tick_init(void);
void   bsp_tick_delay_ms(uint16 delay_ms);
uint32 bsp_tick_ms(void);

#endif /* __BSP_TICK_H__ */
