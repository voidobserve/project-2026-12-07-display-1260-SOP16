// encoding UTF-8
/******************************************************************************
 * 模块：bsp_adc
 * 职责：P00 电池电压采样（内部 VCCA 参考，12 位）
 * 注意：P00 要设成模拟口；读之前先触发，读 DATAH/DATAL 后清 DONE
 ******************************************************************************/

#include "bsp_adc.h"
#include "bsp_tick.h"
#include "user_config.h"

/**
 * @brief  ADC 初始化（P00 / 通道 0 / 内部 VCCA 参考）
 * @note   分压源阻抗约 16.7 kΩ（100K∥20K），默认 5 个采样时钟太短，
 *         这里把 ADC 时钟降到 6 MHz、采样时间加到 32 个时钟（约 5.3 µs）
 */
void bsp_adc_init(void)
{
    // P00 = 模拟口
    P0_MD0 &= (uint8)~GPIO_P00_MODE_SEL(0x3);
    P0_MD0 |= GPIO_P00_MODE_SEL(0x3);

    ADC_ACON1 &= (uint8)~(ADC_VREF_SEL(0x7) | ADC_EXREF_SEL(0x1));
    ADC_ACON1 |= (uint8)(ADC_VREF_SEL(0x2) | ADC_TEN_SEL(0x3));

    ADC_CFG1 &= (uint8)~ADC_CLK_SET(0x0F);
    ADC_CFG1 |= ADC_CLK_SET(ADC_CLOCK_DIV);          // ADC 时钟 = 48 MHz / (n+1)
    ADC_CFG2 = ADC_CHAN0_SMP_TIME(ADC_SAMPLE_CLOCKS);// 通道 0 采样时钟数 = n+1

    ADC_ACON0 = (uint8)(ADC_CMP_EN(0x1) | ADC_BIAS_EN(0x1) | ADC_BIAS_SEL(0x1));

    ADC_CHS0 = (uint8)(ADC_ANALOG_CHAN(0x0) | ADC_EXT_SEL(0x0));

    ADC_CFG0 |= (uint8)(ADC_CHAN0_EN(0x1) | ADC_EN(0x1));

    bsp_tick_delay_ms(1u);      // 等 ADC 模拟部分稳定（≥20 us）
}

/**
 * @brief  触发一次转换并读 12 位结果（0~4095）
 * @return 12 位 ADC 原始值（0~4095）
 */
uint16 bsp_adc_read_raw(void)
{
    uint16 adc_value;

    ADC_CFG0 |= (uint8)ADC_CHAN0_TRG(0x1);
    while (!(ADC_STA & ADC_CHAN0_DONE(0x1))) {
        // 等转换完成
    }
    ADC_STA = (uint8)ADC_CHAN0_DONE(0x1);

    adc_value  = (uint16)ADC_DATAH0;
    adc_value  = (uint16)(adc_value << 4);
    adc_value |= (uint16)(ADC_DATAL0 >> 4);

    return adc_value;
}
