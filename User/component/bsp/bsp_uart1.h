// encoding UTF-8
/******************************************************************************
 * 模块：bsp_uart1
 * 职责：485 通信口（UART1，9600 8N1；P12=TX、P13=RX、P11=DE），与探头通信
 * 注意：主板是 Modbus 主站，发送前拉 DE、发完释放；接收中断把字节搬进环形缓冲
 *       调试打印走 bsp_uart0（UART0/P27），两个口互不干扰
 ******************************************************************************/

#ifndef __BSP_UART1_H__
#define __BSP_UART1_H__

#include "include.h"
#include "user_config.h"

void  bsp_uart1_init(void);
#if POWER_LOW_POWER_EN
void  bsp_uart1_deinit(void);           // 进低功耗前：关 UART/中断/模块时钟，P11/P12 回安全态
#endif
void  bsp_uart1_tx_enable(void);       // P03=1 之后调用：P12 交给 uart1_tx（开机时一次）
void  bsp_uart1_send_byte(uint8 value); // 等空闲 → 写 DATA（唯一出口；不碰 DE）
uint8 bsp_uart1_get_byte(uint8 *value);
void  bsp_uart1_send(const uint8 *payload, uint8 length);
void  bsp_uart1_flush_rx(void);         // 丢弃接收缓冲里的字节（清自收/噪声）

#endif // __BSP_UART1_H__
