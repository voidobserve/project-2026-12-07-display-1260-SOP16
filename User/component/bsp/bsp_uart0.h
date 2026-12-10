// encoding UTF-8
/******************************************************************************
 * 模块：bsp_uart0
 * 职责：485 串口（9600 8N1；P12=TX、P13=RX、P11=DE），与探头通信
 * 注意：主板是 Modbus 主站，发送前拉 DE，发完释放；接收中断搬字节
 ******************************************************************************/

#ifndef __BSP_UART0_H__
#define __BSP_UART0_H__

#include "include.h"
#include "user_config.h"

void  bsp_uart0_init(void);
uint8 bsp_uart0_get_byte(uint8 *value);
void  bsp_uart0_send(const uint8 *payload, uint8 length);
void  bsp_uart0_flush_rx(void);        // 丢弃接收缓冲里的字节（清自收/噪声）
void  bsp_uart0_set_busy(uint8 busy);  // 1=Modbus 事务进行中，调试打印要让路

#if USER_DEBUG_LOG_ENABLE
void  bsp_uart0_log_byte(uint8 value);   // printf 重定向用：按行缓冲，\n 时整行发到 485
#endif

#endif // __BSP_UART0_H__
