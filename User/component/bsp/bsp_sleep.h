// encoding UTF-8
/******************************************************************************
 * 模块：bsp_sleep
 * 职责：关机低功耗（SLEEP 模式 + P02 低电平唤醒）
 * 来源：寄存器序列照抄官方 SDK 例程 SLEEP/SLEEP_IO_Goon 的 sleep_in/sleep_out
 * 说明：进睡眠前把全部 IO 置模拟输入（漏电最小），只把 P03 留成输出低、
 *       P02 配成唤醒通道、P17 上拉；唤醒后由调用方重新初始化引脚与节拍
 ******************************************************************************/

#ifndef __BSP_SLEEP_H__
#define __BSP_SLEEP_H__

#include "include.h"
#include "user_config.h"

#if POWER_LOW_POWER_EN
void  bsp_sleep_enter(void);      // 阻塞：配好唤醒源后进 SLEEP，被 P02 唤醒才返回
uint8 bsp_sleep_was_entered(void); // 1 = 上一次确实进了 SLEEP（0 说明没睡成，台架查电流用）
#endif

#endif // __BSP_SLEEP_H__
