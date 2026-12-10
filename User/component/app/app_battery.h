// encoding UTF-8
/******************************************************************************
 * 模块：app_battery
 * 职责：电池电压采样（开机后延时 2 s 再采，8 次平均），换算成 mV
 * 换算：adc * 3.3 V / 4095 * (100 + 20) / 20
 * 判低电带回差：低于 6.0 V 判低，高于 6.3 V 才恢复
 ******************************************************************************/

#ifndef __APP_BATTERY_H__
#define __APP_BATTERY_H__

#include "include.h"

void   app_battery_init(void);
void   app_battery_enable(uint8 enable);   /* 开机使能 / 关机停采 */
void   app_battery_task(void);
uint8  app_battery_is_low(void);

#endif /* __APP_BATTERY_H__ */
