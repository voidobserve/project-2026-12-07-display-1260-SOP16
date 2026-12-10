// encoding UTF-8
/******************************************************************************
 * 模块：bsp_ring
 * 职责：单生产者/单消费者环形缓冲（串口收字节用）
 * 约定：容量必须是 2 的幂，索引用掩码取模（8051 上避免除法）
 * 上下文：put 在中断里调用，get 在主循环调用
 ******************************************************************************/

#ifndef __BSP_RING_H__
#define __BSP_RING_H__

#include "include.h"

typedef struct {
    uint8 *buffer;             /* 缓冲首地址（由调用者提供） */
    uint8  size_mask;          /* 容量 - 1 */
    volatile uint8 head;       /* 生产者写（中断） */
    volatile uint8 tail;       /* 消费者写（主循环） */
    volatile uint8 overflow;   /* 满时丢字节计数（调试用） */
} bsp_ring_t;

void  bsp_ring_init(bsp_ring_t *ring, uint8 *buffer, uint8 size);
uint8 bsp_ring_get(bsp_ring_t *ring, uint8 *value);

/* 中断里用的"放入字节"：用宏展开而不是函数，避免两个 UART 中断都调用
 * 同一个非重入函数（BL51 会报 L15 MULTIPLE CALL TO SEGMENT）。
 * 满时丢新字节并计数，不覆盖旧数据。 */
#define BSP_RING_PUT_FROM_ISR(ring, value)                                  \
    do {                                                                    \
        uint8 ring_next_head;                                               \
        ring_next_head = (uint8)(((ring)->head + 1u) & (ring)->size_mask);  \
        if (ring_next_head == (ring)->tail) {                               \
            if ((ring)->overflow < 0xFFu) {                                 \
                (ring)->overflow++;                                         \
            }                                                               \
        } else {                                                            \
            (ring)->buffer[(ring)->head] = (value);                         \
            (ring)->head = ring_next_head;                                  \
        }                                                                   \
    } while (0)

#endif /* __BSP_RING_H__ */
