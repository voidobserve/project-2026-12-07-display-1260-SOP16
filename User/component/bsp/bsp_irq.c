// encoding UTF-8
/******************************************************************************
 * 模块：bsp_irq
 * 职责：临界区实现。8051 只有 EA 一个全局中断开关，没有优先级嵌套，
 *       这里用计数实现"可嵌套的临界区"，并且只在最外层保存/恢复 EA。
 * 依赖：include.h（IE_EA 在 tx8C126x.h 里定义为 0xAF）
 ******************************************************************************/

#include "bsp_irq.h"

/* 嵌套层数：0 = 不在临界区 */
static uint8 irq_critical_nesting_count;
/* 最外层进入前的 EA 状态，用于退出时恢复（避免把本来就关着的中断打开） */
static uint8 irq_critical_previous_enable;

/**
 * @brief  进入临界区
 * @note   允许嵌套；最外层才真正关中断
 */
void sys_irq_enter_critical(void)
{
    if (irq_critical_nesting_count == 0u) {
        irq_critical_previous_enable = (uint8)IE_EA;
        IE_EA = 0;
    }
    irq_critical_nesting_count++;
}

/**
 * @brief  退出临界区
 * @note   与 sys_irq_enter_critical() 配对；多余调用会被忽略
 */
void sys_irq_exit_critical(void)
{
    if (irq_critical_nesting_count == 0u) {
        return;
    }

    irq_critical_nesting_count--;
    if (irq_critical_nesting_count == 0u) {
        IE_EA = (irq_critical_previous_enable != 0u) ? 1 : 0;
    }
}
