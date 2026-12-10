// encoding UTF-8
/******************************************************************************
 * 模块：transmitter
 * 职责：Modbus RTU 主站请求组帧（主板 → 探头）
 * 注意：只发请求，不解析应答；应答由 receiver + app_master 处理
 ******************************************************************************/

#ifndef __TRANSMITTER_H__
#define __TRANSMITTER_H__

#include "include.h"

/* 0x03 读保持寄存器 */
uint8 transmitter_request_read(uint8 slave, uint16 start_address,
                               uint8 register_count);

#endif /* __TRANSMITTER_H__ */

