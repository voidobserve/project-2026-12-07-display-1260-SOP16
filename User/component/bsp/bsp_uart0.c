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
static uint8 uart0_bus_busy;          // 1 = Modbus 事务进行中（调试打印让路）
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
    bsp_uart0_flush_rx();           // 清掉复位前残留/上电噪声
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

/**
 * @brief  丢弃接收缓冲里的所有字节
 * @note   打印时 485 会把我们自己发的字节回显到 RX，打完先清掉，
 *         免得这些字节混进探头的应答帧
 */
void bsp_uart0_flush_rx(void)
{
    uint8 dummy;
    uint8 guard;

    for (guard = 0u; guard < BSP_UART_RX_BUFFER_SIZE; guard++) {
        if (bsp_ring_get(&uart0_rx_ring, &dummy) == 0u) {
            break;
        }
    }
}

/**
 * @brief  标记 Modbus 事务是否在进行
 * @param  busy 1=正在等探头应答，调试打印要让路
 */
void bsp_uart0_set_busy(uint8 busy)
{
    uart0_bus_busy = (busy != 0u) ? 1u : 0u;
}

#if USER_DEBUG_LOG_ENABLE
static uint8 xdata uart0_log_buffer[UART_LOG_BUFFER_SIZE];
static uint8       uart0_log_length;

/**
 * @brief  把缓冲的一整行发到 485（一次 DE 包住整行）
 * @note   整行只占一次总线；等 Modbus 事务结束再发，避免和探头应答撞车
 */
static void uart0_log_flush(void)
{
    uint16 waited_ms;
    uint8  index;

    if (uart0_log_length == 0u) {
        return;
    }

    // 等 Modbus 事务结束（应答会先收进缓冲，等我们打完再处理）
    waited_ms = 0u;
    while ((uart0_bus_busy != 0u) && (waited_ms < UART_LOG_BUSY_WAIT_MS)) {
        SYS_WDT_FEED();
        bsp_tick_delay_ms(5u);
        waited_ms = (uint16)(waited_ms + 5u);
    }
    if (uart0_bus_busy != 0u) {
        uart0_log_length = 0u;      // 等太久：这行丢掉，别把总线搞乱
        return;
    }

    bsp_pin_485_direction(BSP_485_DIR_TX);
    bsp_tick_delay_ms(1u);
    for (index = 0u; index < uart0_log_length; index++) {
        while (!(UART0_STA & UART_TX_DONE(0x1))) {
            // 等上一字节发完
        }
        UART0_DATA = uart0_log_buffer[index];
    }
    while (!(UART0_STA & UART_TX_DONE(0x1))) {
        // 等最后字节发完
    }
    bsp_tick_delay_ms(1u);
    bsp_pin_485_direction(BSP_485_DIR_RX);

    uart0_log_length = 0u;
    bsp_uart0_flush_rx();           // 清掉自己的回显
}

/**
 * @brief  调试打印一个字节：按行缓冲，遇到 \n 整行发出去
 * @param  value 要打印的字节（printf 的 putchar 直接调用）
 */
void bsp_uart0_log_byte(uint8 value)
{
    if (uart0_log_length >= (UART_LOG_BUFFER_SIZE - 1u)) {
        uart0_log_flush();
    }

    uart0_log_buffer[uart0_log_length] = value;
    uart0_log_length++;

    if (value == (uint8)'\n') {
        uart0_log_flush();
    }
}
#endif
