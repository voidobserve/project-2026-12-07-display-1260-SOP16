// encoding UTF-8
/******************************************************************************
 * 模块：bsp_uart0
 * 职责：485 初始化/收发（9600 8N1；P12=TX、P13=RX、P11=DE）
 * 时序：DE 拉高 -> 1 ms -> 逐字节发 -> 最后字节完 -> 1 ms -> DE 拉低
 ******************************************************************************/

#include "bsp_uart0.h"
#include "bsp_ring.h"
#include "bsp_pin.h"
#include "bsp_tick.h"

/* 缓冲区由 ISR 写、主循环读；8051 单字节访问不会撕裂，先后顺序由 bsp_ring 的
 * volatile head/tail 保证，所以这里不再加 volatile（加了两边的 uint8* 接口要跟着改） */
static uint8 xdata uart0_rx_buffer[BSP_UART_RX_BUFFER_SIZE];
static bsp_ring_t  uart0_rx_ring;

/**
 * @brief  UART0 接收中断：只把字节搬进环形缓冲
 */
void UART0_IRQHandler(void) interrupt UART0_IRQn
{
    uint8 received_byte;

    __IRQnIPnPush(UART0_IRQn);

    if (UART0_STA & UART_RX_DONE(0x1)) {
        received_byte = UART0_DATA;
        BSP_RING_PUT_FROM_ISR(&uart0_rx_ring, received_byte);
    }

    __IRQnIPnPop(UART0_IRQn);
}

/**
 * @brief  UART0 初始化（P12/P13，485 方向脚 P11）
 */
void bsp_uart0_init(void)
{
    uint16 divider;

    divider = (uint16)((SYSCLK - UART_BAUD_RATE) / UART_BAUD_RATE);

    // P12：输出 + 复用为 UART0_TX（接 SP3485 DI）
    P1_MD0 &= (uint8)~GPIO_P12_MODE_SEL(0x3);
    P1_MD0 |= GPIO_P12_MODE_SEL(0x1);
    FOUT_S12 = GPIO_FOUT_UART0_TX;

    // P13：输入 + 复用为 UART0_RX（接 SP3485 RO）
    P1_MD0 &= (uint8)~GPIO_P13_MODE_SEL(0x3);
    P1_MD0 |= GPIO_P13_MODE_SEL(0x0);
    FIN_S7 = GPIO_FIN_SEL_P13;

    UART0_BAUD1 = (uint8)((divider >> 8) & 0xFFu);
    UART0_BAUD0 = (uint8)(divider & 0xFFu);
    UART0_CON0 = UART_STOP_BIT(0x0) | UART_RX_IRQ_EN(0x1) | UART_EN(0x1);

    bsp_ring_init(&uart0_rx_ring, uart0_rx_buffer, BSP_UART_RX_BUFFER_SIZE);
    bsp_pin_485_direction(BSP_485_DIR_RX);

    __EnableIRQ(UART0_IRQn);
}

/**
 * @brief  从接收环形缓冲取一个字节
 * @param  value 输出：取出的字节
 * @return 1=取到，0=无数据
 */
uint8 bsp_uart0_get_byte(uint8 *value)
{
    return bsp_ring_get(&uart0_rx_ring, value);
}

/**
 * @brief  向 485 总线发一帧（Modbus 请求）
 * @param  payload 待发数据
 * @param  length 字节数
 */
void bsp_uart0_send(const uint8 *payload, uint8 length)
{
    uint8 index;

    bsp_pin_485_direction(BSP_485_DIR_TX);
    bsp_tick_delay_ms(1u);

    for (index = 0u; index < length; index++) {
        while (!(UART0_STA & UART_TX_DONE(0x1))) {
            // 等上一字节发完
        }
        UART0_DATA = payload[index];
    }

    while (!(UART0_STA & UART_TX_DONE(0x1))) {
        // 等最后字节发完
    }
    bsp_tick_delay_ms(1u);
    bsp_pin_485_direction(BSP_485_DIR_RX);
}

#if USER_DEBUG_LOG_ENABLE
/**
 * @brief  调试打印用：DE 打开→发一个字节→释放（很慢，只用于台架）
 * @param  value 要发送的字节（不切换 DE）
 */
void bsp_uart0_send_byte_bypass(uint8 value)
{
    bsp_pin_485_direction(BSP_485_DIR_TX);
    bsp_tick_delay_ms(1u);
    while (!(UART0_STA & UART_TX_DONE(0x1))) {
        // 等发送空闲
    }
    UART0_DATA = value;
    while (!(UART0_STA & UART_TX_DONE(0x1))) {
        // 等发送完成
    }
    bsp_tick_delay_ms(1u);
    bsp_pin_485_direction(BSP_485_DIR_RX);
}
#endif
