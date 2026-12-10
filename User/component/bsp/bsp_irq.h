// encoding UTF-8
/******************************************************************************
 * 模块：bsp_irq
 * 职责：临界区（关/开全局中断），保存并恢复进入前的 EA 状态，支持嵌套
 * 上下文：主循环/普通函数里使用；ISR 内不要调用（中断本来就是关的）
 * 注意：临界区只放几条指令的共享数据操作，禁止 printf/等待/长循环
 ******************************************************************************/

#ifndef __BSP_IRQ_H__
#define __BSP_IRQ_H__

#include "include.h"

void  sys_irq_enter_critical(void);
void  sys_irq_exit_critical(void);

#endif /* __BSP_IRQ_H__ */
