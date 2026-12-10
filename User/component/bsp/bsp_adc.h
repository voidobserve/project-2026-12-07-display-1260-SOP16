// encoding UTF-8
/******************************************************************************
 * 模块：bsp_adc
 * 职责：P00 电池电压采样（内部 VCCA 参考，12 位）
 * 分压：9V --100K-- P00 --20K-- GND，满量程 3.3V 对应 9.9V
 ******************************************************************************/

#ifndef __BSP_ADC_H__
#define __BSP_ADC_H__

#include "include.h"

void   bsp_adc_init(void);
uint16 bsp_adc_read_raw(void);

#endif /* __BSP_ADC_H__ */
