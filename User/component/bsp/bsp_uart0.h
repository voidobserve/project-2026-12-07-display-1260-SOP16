// encoding UTF-8
/******************************************************************************
 * 模块：bsp_uart0
 * 职责：调试打印串口（UART0，只发不收；TX 复用为 P27）
 * 注意：USER_DEBUG_LOG_ENABLE=1 时 P27 归本模块，**绿灯不再可用**（bsp_pin 里已屏蔽）
 *       485 通信用 bsp_uart1（UART1，P12/P13/P11），两个口互不干扰，
 *       所以打印不用再给 Modbus 让路、也不用清回显
 ******************************************************************************/

#ifndef __BSP_UART0_H__
#define __BSP_UART0_H__

#include "include.h"
#include "user_config.h"

void bsp_uart0_init(void);
void bsp_uart0_send_byte(uint8 value); // 等空闲 → 写 DATA（唯一出口）

#if USER_DEBUG_LOG_ENABLE
/* printf 的重定向出口就定义在 bsp_uart0.c 里（char putchar(char c)）：
 * 谁往调试口打印由这个模块负责，main.c 只管流程，不掺打印细节 */
#endif

#endif // __BSP_UART0_H__
