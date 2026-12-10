// encoding UTF-8
/******************************************************************************
 * 模块：receiver
 * 职责：收帧状态机（本工程只有 485 一路，port 参数保留为接口兼容）
 * 判帧依据：最后一个字节后静默 >= FRAME_IDLE_MS（9600 下 3.5 字符 = 3.65 ms）
 * 注意：坏帧静默丢弃（Modbus 主站自己会超时重试）
 ******************************************************************************/

#ifndef __RECEIVER_H__
#define __RECEIVER_H__

#include "include.h"

#define RECEIVER_PORT_UART0    0u

typedef struct {
    uint8  *buffer;          /* 由调用者静态分配，>= RECEIVER_FRAME_MAX */
    uint8   length;
    uint32  last_byte_tick;
    uint8   port;
    uint8   frame_ready;
    uint8   overflow;
} receiver_t;

void  receiver_init(receiver_t *rx, uint8 port, uint8 *buffer);
void  receiver_poll(receiver_t *rx);
uint8 receiver_take_frame(receiver_t *rx, uint8 *frame, uint8 *length);

#endif /* __RECEIVER_H__ */
