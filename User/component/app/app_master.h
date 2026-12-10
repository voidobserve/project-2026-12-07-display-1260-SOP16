// encoding UTF-8
/******************************************************************************
 * 模块：app_master
 * 职责：探头轮询状态机（Modbus 主站）
 *   开机 -> 等探头 9V 稳定 -> 每 1 s 读 0x0002~0x0007 共 6 个寄存器
 *   （状态/故障/温度/电导率/TDS/液位一次读完，状态位与测量值同帧）
 *   失败重试 2 次；连续 3 次失败判离线（显示 nC），保留最后一次有效值
 ******************************************************************************/

#ifndef __APP_MASTER_H__
#define __APP_MASTER_H__

#include "include.h"

void   app_master_init(void);
void   app_master_start(void);      /* 开机：从头开始轮询（P03 已由 app_power 打开） */
void   app_master_stop(void);       /* 关机：停轮询并清缓存 */
void   app_master_task(void);
void   app_master_handle_frame(const uint8 *frame, uint8 length);

uint8  app_master_is_valid(void);   /* 探头状态位 bit0：数据有效 */
uint8  app_master_is_offline(void); /* 连续失败 3 次：通讯离线 */
int16  app_master_temperature_x10(void);
uint16 app_master_conductivity_x10(void);
uint8  app_master_level(void);

#endif /* __APP_MASTER_H__ */
