// encoding UTF-8
/******************************************************************************
 * 模块：app_power
 * 职责：开关机状态机（上电默认关机）
 *   关机：关外设 + 等松手 -> 进 SLEEP（POWER_LOW_POWER_EN=0 时只关外设、原地等键），长按 K1 2 s 开机
 *   开机：P03 上电 -> 显示/UART/ADC 初始化 -> 轮询；长按 K1 2 s 关机
 *   灯：正常开机绿灯亮、红灯灭；电池低于 6.0 V 时绿灯灭、只亮红灯（6.3 V 恢复）
 ******************************************************************************/

#ifndef __APP_POWER_H__
#define __APP_POWER_H__

#include "include.h"

void  app_power_init(void);
void  app_power_off_loop(void);   // 阻塞：关机态（含 SLEEP），长按 2 s 开机才返回
void  app_power_on_enter(void);   // 开机：P03/显示/UART/ADC/电池 初始化
uint8 app_power_is_on(void);
void  app_power_task(uint8 key_events);   // 开机态：长按关机、更新指示灯

#endif // __APP_POWER_H__
