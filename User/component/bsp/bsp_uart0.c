// encoding UTF-8
/******************************************************************************
 * 模块：bsp_uart0
 * 职责：调试打印串口（UART0，只发不收；TX 复用为 P27）
 * 说明：引脚做法与 SDK 的 debug_init() 一样——引脚设成输出(0x1) + FOUT 选 uart0_tx
 * 注意：P27 原来是绿灯；USER_DEBUG_LOG_ENABLE=1 时绿灯功能在 bsp_pin 里被屏蔽
 ******************************************************************************/

#include "bsp_uart0.h"
#include "user_config.h"

/**
 * @brief  调试串口初始化（UART0，9600 8N1，只发不收）
 */
void bsp_uart0_init(void)
{
    uint16 divider;

    divider = (uint16)((SYSCLK - DEBUG_UART_BAUD_RATE) / DEBUG_UART_BAUD_RATE);

    // P27：输出 + 复用为 UART0_TX
    P2_MD1 &= (uint8)~GPIO_P27_MODE_SEL(0x3);
    P2_MD1 |= GPIO_P27_MODE_SEL(0x1);
    FOUT_S27 = GPIO_FOUT_UART0_TX;

    UART0_BAUD1 = (uint8)((divider >> 8) & 0xFFu);
    UART0_BAUD0 = (uint8)(divider & 0xFFu);
    UART0_CON0 = UART_STOP_BIT(0x0) | UART_EN(0x1); // 只发，不开接收中断
}

/**
 * @brief  发一个字节（调试打印的唯一出口）
 * @param  value 要发的字节
 * @note   先等空闲再写：UART0_DATA 只有一级，字节还在发时再写会覆盖上一个字节；
 *         等待带 UART_TX_WAIT_LOOPS 超时，串口异常时不死等
 */
void bsp_uart0_send_byte(uint8 value)
{
    uint16 guard;

    guard = UART_TX_WAIT_LOOPS;
    while ((guard != 0u) && ((UART0_STA & UART_TX_DONE(0x1)) == 0u)) {
        guard--;
    }
    UART0_DATA = value;
}

#if USER_DEBUG_LOG_ENABLE
/**
 * @brief  printf 的字节出口（C51 的库函数 printf 会自动回调 putchar）
 * @param  c 要打印的字符
 * @return 原样返回 c（Keil 的库函数要求这个签名）
 * @note   这个口是专门的调试口，直接发、不用缓冲、不用等谁让路；
 *         代价是一个字符约 1 ms，整行 60 字节约 60 ms，只影响打印本身
 */
char putchar(char c)
{
    bsp_uart0_send_byte((uint8)c);
    return c;
}
#endif
