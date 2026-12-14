// encoding UTF-8
/******************************************************************************
 * 模块：bsp_uart0
 * 职责：调试打印串口（UART0，只发不收；TX 复用为 P27）
 * 开关：整个模块受 USER_DEBUG_LOG_ENABLE 控制——
 *       1 → 本模块初始化 UART0 并接管 P27（绿灯被屏蔽）
 *       0 → 本模块整段不编译（不初始化 UART0、不占 P27，P27 归绿灯）；
 *           此时 LOG(...) 也没有定义，调用点必须自己用 #if USER_DEBUG_LOG_ENABLE 包起来
 * 注意：485 通信用 bsp_uart1（UART1，P12/P13/P11），与本模块无关
 ******************************************************************************/

#ifndef __BSP_UART0_H__
#define __BSP_UART0_H__

#include "include.h"
#include "user_config.h"

#if USER_DEBUG_LOG_ENABLE

void bsp_uart0_init(void);
#if POWER_LOW_POWER_EN
void bsp_uart0_deinit(void);           // 进低功耗前：关 UART 与模块时钟、P27 交回 GPIO
#endif
void bsp_uart0_send_byte(uint8 value); // 等空闲 → 写 DATA（唯一出口）

#endif // USER_DEBUG_LOG_ENABLE

#endif // __BSP_UART0_H__
