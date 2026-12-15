// encoding UTF-8
/******************************************************************************
 * 模块：app_display
 * 职责：数码管显示内容组织（温度 / 电导率）、切页与切单位、入水蜂鸣
 * 页面：0 温度（默认 ℃，可切 ℉）、1 电导率（µS/cm，无单位显示）
 * 按键：K1 短按切页；K2 短按在温度页切 ℃/℉；切页/切单位先显示 C/F/EC 1 s
 * 异常：探头离线显示 NC；数据无效/超量程显示 ----
 ******************************************************************************/

#ifndef __APP_DISPLAY_H__
#define __APP_DISPLAY_H__

#include "include.h"
#include "user_config.h"

void app_display_init(void);
void app_display_task(uint8 key_events);

#if DISPLAY_SELFTEST
void app_display_selftest(void);   // 只跑显示自检，直到长按关机才返回
#endif

#endif // __APP_DISPLAY_H__
