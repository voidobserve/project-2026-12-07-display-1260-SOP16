// encoding UTF-8
/******************************************************************************
 * 模块：receiver
 * 职责：收帧状态机（见 receiver.h）
 * 判帧依据：最后一个字节后静默 >= FRAME_IDLE_MS（9600 下 3.5 字符 = 3.65 ms）
 * 注意：坏帧静默丢弃（Modbus 从站本来就不应答坏帧），只记 overflow
 ******************************************************************************/

#include "receiver.h"
#include "bsp/bsp_uart1.h"
#include "bsp/bsp_tick.h"
#include "common/crc16.h"
#include "user_config.h"

/**
 * @brief  初始化一个收帧实例
 * @param  rx     : 实例
 * @param  buffer : 帧缓冲（>= RECEIVER_FRAME_MAX 字节）
 * @note   字节来源固定是 485（bsp_uart1）；原来那个 port 参数是 485 还在 UART0 上时
 *         留下的，已经没用了，删掉
 */
void receiver_init(receiver_t *rx, uint8 *buffer)
{
    rx->buffer         = buffer;
    rx->length         = 0u;
    rx->last_byte_tick = 0u;
    rx->frame_ready    = 0u;
    rx->overflow       = 0u;
}

/**
 * @brief  从串口环形缓冲搬字节、判帧、校验
 * @param  rx 接收上下文
 * @note   主循环每圈调用；不阻塞
 */
void receiver_poll(receiver_t *rx)
{
    uint8  received_byte;
    uint8  has_byte;
    uint16 crc_calculated;
    uint16 crc_received;

    if (rx->frame_ready != 0u) {
        return;             // 上一帧还没被取走
    }

    while (1) {
        has_byte = bsp_uart1_get_byte(&received_byte);
        if (has_byte == 0u) {
            break;
        }

        /* 溢出：丢掉已攒的半帧，从这一字节重新起帧（下面的帧头检查会重新判它） */
        if (rx->length >= RECEIVER_FRAME_MAX) {
            rx->length = 0u;
            if (rx->overflow < 0xFFu) {
                rx->overflow++;
            }
        }

        /* 帧首必须是本机轮询的从站地址：不是就丢掉重来。
         * 485 半双工 + 收发器回显，发完最后一字节时可能还有 1 个字节挂在接收通路上，
         * 没清干净就会粘在真应答前面；靠"首字节校验"对齐帧头，比卡时序可靠 */
        if ((rx->length == 0u) && (received_byte != PROBE_MODBUS_ADDR)) {
            continue;
        }

        rx->buffer[rx->length] = received_byte;
        rx->length++;
        rx->last_byte_tick = bsp_tick_ms();
    }

    if (rx->length == 0u) {
        return;
    }
    if ((bsp_tick_ms() - rx->last_byte_tick) < FRAME_IDLE_MS) {
        return;             // 帧还没结束
    }

    // 一帧结束：长度 + CRC 校验（CRC 低字节在前）
    if (rx->length >= RECEIVER_FRAME_MIN) {
        crc_calculated = crc16_modbus(rx->buffer, (uint8)(rx->length - 2u));
        crc_received = (uint16)rx->buffer[rx->length - 2u];
        crc_received |= (uint16)((uint16)rx->buffer[rx->length - 1u] << 8);
        if (crc_calculated == crc_received) {
            rx->frame_ready = 1u;
            return;
        }
    }

#if USER_DEBUG_LOG_ENABLE
    /* 台架诊断：收到了字节但 CRC 不过（波特率/回显/丢字节），与"一个字节都没收到"要分开看 */
    LOG("[R]bad len=%u\r\n", (uint16)rx->length);
#endif
    rx->length = 0u;        // 坏帧丢弃
}

/**
 * @brief  取走一帧
 * @param  rx 接收上下文
 * @param  frame 输出：帧缓冲
 * @param  length 输出：帧长度
 * @return 1 = 取到（长度写入 *length），0 = 没有
 */
uint8 receiver_take_frame(receiver_t *rx, uint8 *frame, uint8 *length)
{
    uint8 index;

    if (rx->frame_ready == 0u) {
        return 0u;
    }

    for (index = 0u; index < rx->length; index++) {
        frame[index] = rx->buffer[index];
    }
    *length = rx->length;

    rx->length = 0u;
    rx->frame_ready = 0u;
    return 1u;
}
