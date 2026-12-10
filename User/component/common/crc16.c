// encoding UTF-8
/******************************************************************************
 * 模块：crc16
 * 职责：CRC-16/MODBUS 逐位实现（poly=0x8005 反射 0xA001、init=0xFFFF）
 * 发送顺序：CRC 低字节在前、高字节在后
 * 注意：首版用逐位算法（代码小、好核对）；若以后 CPU 时间紧再换查表
 ******************************************************************************/

#include "crc16.h"

/**
 * @brief  把一个字节并入 CRC 余式
 * @param  crc_value : 当前余式
 * @param  value     : 新字节
 * @return 更新后的余式
 */
static uint16 crc16_update_byte(uint16 crc_value, uint8 value)
{
    uint8 bit_index;

    crc_value ^= (uint16)value;
    for (bit_index = 0u; bit_index < 8u; bit_index++) {
        if ((crc_value & 0x0001u) != 0u) {
            crc_value = (uint16)((crc_value >> 1) ^ 0xA001u);
        } else {
            crc_value = (uint16)(crc_value >> 1);
        }
    }

    return crc_value;
}

/**
 * @brief  计算 CRC-16/MODBUS
 * @param  payload : 数据首地址
 * @param  length  : 字节数（不含 CRC 本身）
 * @return 16 位 CRC（低字节先发）
 */
uint16 crc16_modbus(const uint8 *payload, uint8 length)
{
    uint16 crc_value;

    crc_value = 0xFFFFu;
    while (length > 0u) {
        crc_value = crc16_update_byte(crc_value, *payload);
        payload++;
        length--;
    }

    return crc_value;
}
