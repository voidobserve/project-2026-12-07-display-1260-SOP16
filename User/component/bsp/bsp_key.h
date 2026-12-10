// encoding UTF-8
/******************************************************************************
 * 模块：bsp_key
 * 职责：两个按键（P02=K1 开关机/模式、P30=K2 单位切换）的扫描与事件
 * 来源：移植自通用按键驱动 key_driver（CLICK/LONG/HOLD/UP 事件模型），
 *       按本工程规范把原来的长函数等价拆成几个小函数，逻辑未改
 * 说明：CLICK 是"松手后才发"的单击事件；LONG 在按住到 2 s 时立即发一次
 ******************************************************************************/

#ifndef __BSP_KEY_H__
#define __BSP_KEY_H__

#include "include.h"

/* bsp_key_scan() 返回的事件位 */
#define BSP_KEY_EVENT_NONE         0x00u
#define BSP_KEY_EVENT_POWER_SHORT  0x01u   /* K1 短按：切显示内容 */
#define BSP_KEY_EVENT_POWER_LONG   0x02u   /* K1 长按 2 s：开机/关机 */
#define BSP_KEY_EVENT_UNIT_SHORT   0x04u   /* K2 短按：切单位 */

void  bsp_key_init(void);
void  bsp_key_tick_1ms(void);       /* 由 TMR0 1 ms 中断调用 */
uint8 bsp_key_scan(void);           /* 主循环调用，返回事件位 */
void  bsp_key_arm(uint8 armed);     /* 0 = 先等松手才认键（上电时键按着） */
uint8 bsp_key_raw_pressed(void);    /* 1 = 当前有键按下（原始电平） */

#endif /* __BSP_KEY_H__ */
