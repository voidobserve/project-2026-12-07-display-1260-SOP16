// encoding UTF-8
/******************************************************************************
 * 模块：bsp_uart0
 * 职责：485 串口（9600 8N1；P12=TX、P13=RX、P11=DE），与探头通信
 * 注意：主板是 Modbus 主站，发送前拉 DE，发完释放；接收中断搬字节
 ******************************************************************************/

#ifndef __BSP_UART0_H__
#define __BSP_UART0_H__

#include "include.h"
#include "../../user_config.h"

void  bsp_uart0_init(void);
uint8 bsp_uart0_get_byte(uint8 *value);
void  bsp_uart0_send(const uint8 *payload, uint8 length);

#if USER_DEBUG_LOG_ENABLE
void  bsp_uart0_send_byte_bypass(uint8 value);
#endif

#endif /* __BSP_UART0_H__ */
