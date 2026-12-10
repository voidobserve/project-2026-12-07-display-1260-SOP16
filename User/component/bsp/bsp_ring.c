// encoding UTF-8
/******************************************************************************
 * 模块：bsp_ring
 * 职责：环形缓冲实现；满时丢新字节并计数（不覆盖旧数据，保序）
 * 注意：size 必须是 2 的幂，且 <= 256
 ******************************************************************************/

#include "bsp_ring.h"

/**
 * @brief  初始化环形缓冲
 * @param  ring   : 控制块
 * @param  buffer : 数据区（调用者静态分配）
 * @param  size   : 容量，必须是 2 的幂
 */
void bsp_ring_init(bsp_ring_t *ring, uint8 *buffer, uint8 size)
{
    ring->buffer    = buffer;
    ring->size_mask = (uint8)(size - 1u);
    ring->head      = 0u;
    ring->tail      = 0u;
    ring->overflow  = 0u;
}

/**
 * @brief  取出一个字节（主循环调用）
 * @param  ring 环形缓冲
 * @param  value 输出：取出的字节
 * @return 1 = 取到，0 = 空
 */
uint8 bsp_ring_get(bsp_ring_t *ring, uint8 *value)
{
    if (ring->head == ring->tail) {
        return 0u;
    }

    *value = ring->buffer[ring->tail];
    ring->tail = (uint8)((ring->tail + 1u) & ring->size_mask);
    return 1u;
}
