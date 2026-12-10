// encoding UTF-8
/******************************************************************************
 * 模块：transmitter
 * 职责：Modbus RTU 主站请求组帧（0x03 读 / 0x06 写）
 ******************************************************************************/

#include "transmitter.h"
#include "../bsp/bsp_uart0.h"
#include "../common/crc16.h"
#include "../../user_config.h"

static uint8 xdata transmitter_frame[8];

/**
 * @brief  0x03 读保持寄存器请求（8 字节）
 */
uint8 transmitter_request_read(uint8 slave, uint16 start_address,
                               uint8 register_count)
{
    uint16 crc_value;

    transmitter_frame[0] = slave;
    transmitter_frame[1] = 0x03u;
    transmitter_frame[2] = (uint8)((start_address >> 8) & 0xFFu);
    transmitter_frame[3] = (uint8)(start_address & 0xFFu);
    transmitter_frame[4] = 0x00u;
    transmitter_frame[5] = register_count;

    crc_value = crc16_modbus(transmitter_frame, 6u);
    transmitter_frame[6] = (uint8)(crc_value & 0xFFu);
    transmitter_frame[7] = (uint8)((crc_value >> 8) & 0xFFu);

    bsp_uart0_send(transmitter_frame, 8u);
    return 8u;
}


