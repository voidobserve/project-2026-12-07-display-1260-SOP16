// encoding UTF-8
/******************************************************************************
 * 模块：bsp_uart1
 * 职责：485 初始化/收发（9600 8N1；P12=TX、P13=RX、P11=DE）
 * 时序：DE 拉高 -> 1 ms -> 逐字节发 -> 最后一个字节发完 -> 清接收缓冲 -> 1 ms -> DE 拉低
 * 注意：逐字节发送只有 bsp_uart1_send_byte() 一处实现
 *       调试打印是另一个口（UART0/P27），所以这里不需要"给打印让路"
 ******************************************************************************/

#include "bsp_uart1.h"
#include "bsp_ring.h"
#include "bsp_pin.h"
#include "bsp_tick.h"

#include "user_config.h"

static uint8 xdata uart1_rx_buffer[BSP_UART_RX_BUFFER_SIZE];
static bsp_ring_t uart1_rx_ring;

/**
 * @brief  UART1 接收中断：只把字节搬进环形缓冲
 */
void UART1_IRQHandler(void) interrupt UART1_IRQn
{
    uint8 received_byte;

    __IRQnIPnPush(UART1_IRQn);

    if (UART1_STA & UART_RX_DONE(0x1)) {
        received_byte = UART1_DATA;
        BSP_RING_PUT_FROM_ISR(&uart1_rx_ring, received_byte);
    }

    __IRQnIPnPop(UART1_IRQn);
}

/**
 * @brief  把 P12 交给 UART1_TX（模式 0x1 + FOUT=uart1_tx）
 * @note   **只能在 P03=1（3.3V_SW 已上电）之后调用**：bsp_uart1_init() 在 P03=0 时也会执行
 *         （上电 system_bring_up 与唤醒 power_wake_restore），那时把 P12 交给 uart1_tx
 *         （空闲高）会经 SP3485 的 DI 倒灌进断电的 3.3V_SW（见坑 34）。
 *         所以由 app_power_on_enter() 在 P03 上电并等稳定后调用一次；发送函数里不再每次重设
 *         （调试打印已搬到 P27，P12 不再被其它功能占用；运行期间没有别处会改 P12 的复用）
 */
void bsp_uart1_tx_enable(void)
{
    P1_MD0 &= (uint8)~GPIO_P12_MODE_SEL(0x3);
    P1_MD0 |= GPIO_P12_MODE_SEL(0x1);
    FOUT_S12 = GPIO_FOUT_UART1_TX;
}

/**
 * @brief  等 UART1 发送空闲（带超时，UART 异常时不死等）
 * @note   UART_TX_DONE：0 = 正在发送，1 = 空闲
 */
static void bsp_uart1_wait_idle(void)
{
    uint16 guard;

    guard = UART_TX_WAIT_LOOPS;
    while ((guard != 0u) && ((UART1_STA & UART_TX_DONE(0x1)) == 0u)) {
        guard--;
    }
}

/**
 * @brief  UART1 初始化（P13=RX，485 方向脚 P11）
 * @note   **这里不路由 P12**：上电初始化时 P03 还是 0（3.3V_SW 没电），若此时把 P12 交给
 *         uart1_tx（空闲为高），会经 SP3485 的 DI 倒灌进断电的 3.3V_SW。
 *         P12 的复用由 app_power_on_enter() 在 P03 上电后调 bsp_uart1_tx_enable() 完成
 */
void bsp_uart1_init(void)
{
    uint16 divider;

    divider = (uint16)((SYSCLK - UART_BAUD_RATE) / UART_BAUD_RATE);

    /* 模块时钟**第一个**打开：后面写的 BAUD/CON0 都在这个模块里，
     * 先有钟再配寄存器（顺序反了的话，某些情况下寄存器写会丢） */
    CLK_CON3 |= CLK_UART1_EN(0x1);

    // P13：输入 + 复用为 UART1_RX（接 SP3485 RO）
    P1_MD0 &= (uint8)~GPIO_P13_MODE_SEL(0x3);
    P1_MD0 |= GPIO_P13_MODE_SEL(0x0);
    FIN_S8 = GPIO_FIN_SEL_P13;

    UART1_BAUD1 = (uint8)((divider >> 8) & 0xFFu);
    UART1_BAUD0 = (uint8)(divider & 0xFFu);
    UART1_CON0 = UART_STOP_BIT(0x0) | UART_RX_IRQ_EN(0x1) | UART_EN(0x1);

    bsp_ring_init(&uart1_rx_ring, uart1_rx_buffer, BSP_UART_RX_BUFFER_SIZE);
    bsp_uart1_flush_rx(); // 清掉复位前残留/上电噪声
    bsp_pin_485_direction(BSP_485_DIR_RX);

    /* P12 在这里**保持 GPIO 输出低、不路由**：本函数在 P03=0（3.3V_SW 断电）时也会被调用，
     * 此时交给 uart1_tx（空闲高）会经 SP3485 的 DI 倒灌进断电的 3.3V_SW。
     * 路由由 app_power_on_enter() 在 P03 上电稳定后调 bsp_uart1_tx_enable() 完成 */
    PIN_485_TX = 0;
    FOUT_S12 = GPIO_FOUT_AF_FUNC;
    P1_MD0 &= (uint8)~GPIO_P12_MODE_SEL(0x3);
    P1_MD0 |= GPIO_P12_MODE_SEL(0x1);

    __EnableIRQ(UART1_IRQn);

}

#if POWER_LOW_POWER_EN
/**
 * @brief  进低功耗前去初始化：关中断、关 UART 与模块时钟，P11/P12 回安全态
 * @note   P12 必须先写锁存器再交回 FOUT，否则引脚还由 uart1_tx 的空闲高电平驱动，
 *         会经 SP3485 的 DI 倒灌进已断电的 3.3V_SW（见坑 34）
 */
void bsp_uart1_deinit(void)
{

    __DisableIRQ(UART1_IRQn);
    UART1_CON0 = 0x00u;                    // 关 UART（UART_EN=0）
    CLK_CON3 &= (uint8)~CLK_UART1_EN(0x1); // 关 UART1 模块时钟

    PIN_485_TX = 0;
    FOUT_S12 = GPIO_FOUT_AF_FUNC;
    bsp_pin_485_direction(BSP_485_DIR_RX);
}
#endif // POWER_LOW_POWER_EN

/**
 * @brief  发一个字节（485 的唯一字节出口）
 * @param  value 要发的字节
 * @note   先等空闲再写：UART1_DATA 只有一级，字节还在发的时候再写会覆盖上一个字节；
 *         等待带 UART_TX_WAIT_LOOPS 超时，UART 异常时不死等。本函数不碰 DE
 */
void bsp_uart1_send_byte(uint8 value)
{
    bsp_uart1_wait_idle();
    UART1_DATA = value;
}

/**
 * @brief  从接收环形缓冲取一个字节
 * @param  value 输出：取出的字节
 * @return 1=取到，0=无数据
 */
uint8 bsp_uart1_get_byte(uint8 *value)
{
    return bsp_ring_get(&uart1_rx_ring, value);
}

/**
 * @brief  丢弃接收缓冲里的所有字节
 * @note   485 收发器会把自己发的字节回显到 RX：init 时清一次上电噪声，
 *         每次发送完（末字节发完、DE 还没放开时）清一次回显，免得混进探头的应答帧
 */
void bsp_uart1_flush_rx(void)
{
    uint8 dummy;
    uint8 guard;

    for (guard = 0u; guard < BSP_UART_RX_BUFFER_SIZE; guard++) {
        if (bsp_ring_get(&uart1_rx_ring, &dummy) == 0u) {
            break;
        }
    }
}

/**
 * @brief  向 485 总线发一帧（Modbus 请求）
 * @param  payload 待发数据
 * @param  length 字节数
 * @note   整帧只开关一次 DE；逐字节交给 bsp_uart1_send_byte()；
 *         发完清一次接收缓冲，别让回显和探头应答拼成一条长帧
 */
void bsp_uart1_send(const uint8 *payload, uint8 length)
{
    uint8 index;

    bsp_pin_485_direction(BSP_485_DIR_TX);

    bsp_tick_delay_ms(1u);

    for (index = 0u; index < length; index++) {
        bsp_uart1_send_byte(payload[index]);
    }

    bsp_uart1_wait_idle(); // 最后一个字节发完再放 DE（1 ms 延时不足一个字节 1.04 ms）

    /* 清 RX 放在"自己这一帧刚发完、探头还没开始答"的这一刻：
     * 收发器把自己发的字节回显到 RX，这些字节此刻已经全部进缓冲；
     * 若像以前那样放到 DE 放开之后（还要再等 1 ms），探头应答快的型号
     * （t3.5 之前的首字节可能 1~2 ms 就到）就会被一起冲掉，表现是偶发/永久 NC */
    bsp_uart1_flush_rx();

    bsp_tick_delay_ms(1u);
    bsp_pin_485_direction(BSP_485_DIR_RX);
}
