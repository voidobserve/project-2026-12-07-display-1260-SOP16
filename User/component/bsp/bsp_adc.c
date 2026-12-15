// encoding UTF-8
/******************************************************************************
 * 模块：bsp_adc
 * 职责：P00 电池电压采样（内部 2.4 V 参考，12 位）
 * 注意：P00 要设成模拟口；读之前先触发，读 DATAH/DATAL 后清 DONE
 ******************************************************************************/

#include "bsp_adc.h"
#include "user_config.h"

/**
 * @brief  ADC 初始化（P00 / 通道 0 / 内部 2.4 V 参考）
 * @note   参考电压用芯片内部的 2.4 V 带隙基准，不用 VCCA：电池落到 6 V 低电量时
 *         3.3 V 稳压块可能已经跌出稳压区，拿 VCCA 当参考会把"电池掉了多少"
 *         算成"读数没怎么变"；内部基准只跟带隙有关，跟电池/3.3 V 都无关。
 *         分压 1M/220K（≈5.55:1）：9 V → P00 约 1.62 V，对 2.4 V 参考留 0.78 V 余量
 *         （ADC 满量程对应电池约 13.3 V）。
 *         源阻抗约 180 kΩ（1M∥220K），采样时间给到 256 个时钟（3 MHz 下约 85 µs）；
 *         硬件建议 P00 对地并 100 nF，把高阻源变成低阻源
 * @note   末尾的 1 ms 延时用 SDK 的 delay_ms()（纯忙等），**不依赖 TMR0/中断**，
 *         所以总中断打开之前调用也安全（2026-12-11 用 tick 延时时踩过死等的坑）
 */
void bsp_adc_init(void)
{
    /* ADC 模块时钟（CLK_CON4 bit3）必须显式打开：不要依赖复位默认值 */
    CLK_CON4 |= (uint8)CLK_ADC_EN(0x1);

    // P00 = 模拟口
    P0_MD0 &= (uint8)~GPIO_P00_MODE_SEL(0x3);
    P0_MD0 |= GPIO_P00_MODE_SEL(0x3);

    /* 参考电压 = 内部 2.4 V：ADC_VREF_SEL 写 0x2，并且必须把 ADCSELINREF 置 1
     * 内部基准才会建立（写 0x2 却不开 ADCSELINREF 是无效配置）；
     * 此时 ADCSELEXREF 必须为 0（不开外部 P07 参考） */
    ADC_ACON1 &= (uint8)~(ADC_VREF_SEL(0x7) | ADC_INREF_SEL(0x1) | ADC_EXREF_SEL(0x1));
    ADC_ACON1 |= (uint8)(ADC_VREF_SEL(0x2) | ADC_INREF_SEL(0x1) | ADC_TEN_SEL(0x3));

    ADC_CFG1 &= (uint8)~ADC_CLK_SET(0x0F);
    ADC_CFG1 |= ADC_CLK_SET(ADC_CLOCK_DIV);           // ADC 时钟 = 48 MHz / (n+1)
    ADC_CFG2 = ADC_CHAN0_SMP_TIME(ADC_SAMPLE_CLOCKS); // 通道 0 采样时钟数 = n+1

    ADC_ACON0 = (uint8)(ADC_CMP_EN(0x1) | ADC_BIAS_EN(0x1) | ADC_BIAS_SEL(0x1));

    ADC_CHS0 = (uint8)(ADC_ANALOG_CHAN(0x0) | ADC_EXT_SEL(0x0));

    ADC_CFG0 |= (uint8)(ADC_CHAN0_EN(0x1) | ADC_EN(0x1));

    delay_ms(1u); // 等 ADC 模拟部分与内部基准稳定（≥20 us）：用 SDK 的忙等，不依赖 TMR0/中断
}

/**
 * @brief  触发一次转换并读 12 位结果（0~4095）
 * @return 12 位 ADC 原始值（0~4095）
 */
uint16 bsp_adc_read_raw(void)
{
    uint16 adc_value;
    uint16 guard;

    ADC_CFG0 |= (uint8)ADC_CHAN0_TRG(0x1);

    /* 有上限地等转换完成：正常约 85 µs（3 MHz、256 个采样时钟）。
     * 加超时是为了"ADC 时钟没开/被占住"时不把主循环和看门狗一起卡死——
     * 超时返回 0（电池分压下物理不可能出现 0），由上层当成"这次无效"跳过 */
    for (guard = 0u; guard < ADC_DONE_WAIT_LOOPS; guard++) {
        if ((ADC_STA & ADC_CHAN0_DONE(0x1)) != 0u) {
            break;
        }
    }
    if (guard >= ADC_DONE_WAIT_LOOPS) {
        return 0u;
    }
    ADC_STA = (uint8)ADC_CHAN0_DONE(0x1);

    adc_value  = (uint16)ADC_DATAH0;
    adc_value  = (uint16)(adc_value << 4);
    adc_value |= (uint16)(ADC_DATAL0 >> 4);

    return adc_value;
}
