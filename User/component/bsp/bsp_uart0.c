// encoding UTF-8
/******************************************************************************
 * 模块：bsp_uart0
 * 职责：调试打印串口（UART0，只发不收；TX 复用为 P27）——整体受 USER_DEBUG_LOG_ENABLE 控制
 * 说明：引脚做法与 SDK 的 debug_init() 一样——引脚设成输出(0x1) + FOUT 选 uart0_tx
 *       **P27 的模式位在 P2_MD1 的 bit7:6**（P2_MD0 的 bit7:6 是 P23）
 * 注意：USER_DEBUG_LOG_ENABLE=0 时本文件整段不参与编译：UART0 不初始化、不占 P27，
 *       P27 归绿灯（bsp_pin 里按开关决定配不配 LED）；此时 LOG(...) 也没有定义，
 *       调用点必须自己用 #if USER_DEBUG_LOG_ENABLE 包起来（见 user_config.h）
 ******************************************************************************/

#include "bsp_uart0.h"
#include "user_config.h"

#if USER_DEBUG_LOG_ENABLE

/**
 * @brief  调试串口初始化（UART0，9600 8N1，只发不收）
 */
void bsp_uart0_init(void)
{
    uint16 divider;

    divider = (uint16)((SYSCLK - DEBUG_UART_BAUD_RATE) / DEBUG_UART_BAUD_RATE);

    /* 模块时钟**第一个**打开：先有钟再写 BAUD/CON0，否则唤醒后（deinit 关过钟）
     * 这几个写会被丢掉，UART0 起不来，唤醒路径的打印全丢（与坑 53 同一个坑） */
    CLK_CON3 |= CLK_UART0_EN(0x1);

    // P27：输出 + 复用为 UART0_TX（模式位在 P2_MD1 的 bit7:6；P2_MD0 的 bit7:6 是 P23）
    P2_MD1 &= (uint8)~GPIO_P27_MODE_SEL(0x3);
    P2_MD1 |= GPIO_P27_MODE_SEL(0x1);
    FOUT_S27 = GPIO_FOUT_UART0_TX;

    UART0_BAUD1 = (uint8)((divider >> 8) & 0xFFu);
    UART0_BAUD0 = (uint8)(divider & 0xFFu);
    UART0_CON0 = UART_STOP_BIT(0x0) | UART_EN(0x1); // 只发，不开接收中断
}

#if POWER_LOW_POWER_EN
/**
 * @brief  进低功耗前去初始化：关 UART、关模块时钟、P27 交回 GPIO
 * @note   `sleep_in()` 只切系统时钟（RC64K），**不动 CLK_CON3**，UART 模块时钟在睡眠里
 *         仍然开着、白耗几个 µA；这里主动关掉，醒来由 bsp_uart0_init() 重新打开
 */
void bsp_uart0_deinit(void)
{
    UART0_CON0 = 0x00u;                    // 关 UART（UART_EN=0）
    CLK_CON3 &= (uint8)~CLK_UART0_EN(0x1); // 关 UART0 模块时钟
    FOUT_S27 = GPIO_FOUT_AF_FUNC;          // P27 交回 GPIO（后面 sleep 会把所有脚设模拟输入）
}
#endif // POWER_LOW_POWER_EN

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

#endif // USER_DEBUG_LOG_ENABLE
