// encoding UTF-8
/******************************************************************************
 * 模块：app_battery
 * 职责：电池电压采样与低电判断（带回差、开机延时）
 ******************************************************************************/

#include "app_battery.h"
#include "bsp/bsp_adc.h"
#include "bsp/bsp_tick.h"
#include "user_config.h"

static uint8  battery_enabled;
static uint8  battery_ready;      // 已完成首次 8 次平均
static uint8  battery_low;
static uint16 battery_mv_value;
static uint32 battery_next_tick;

/**
 * @brief  ADC 原始值换算成电池 mV
 * @param  adc_raw 12 位 ADC 原始值（0~4095）
 * @return 电池电压（mV）
 */
static uint16 battery_adc_to_mv(uint16 adc_raw)
{
    uint32 mv;

    /* 分两步算：一次乘完会溢出 uint32。
     *   1 M + 220 K 时分压比 1220/220，
     *   4095 * 2400 * 1220 ≈ 1.2e10 > 4.29e9（uint32 上限），必须拆开 */
    mv = ((uint32)adc_raw * BATTERY_ADC_VREF_MV) / BATTERY_ADC_MAX; // P00 引脚上的 mV
    mv = (mv * (BATTERY_DIVIDER_R_TOP_K + BATTERY_DIVIDER_R_BOTTOM_K)) /
         BATTERY_DIVIDER_R_BOTTOM_K;                                 // 按分压比还原电池电压
    return (uint16)mv;
}

/**
 * @brief  采一次 ADC 并换算成电池 mV
 * @return 电池电压（mV）；0 = ADC 超时/异常（分压下物理上不可能），本次采样无效
 */
static uint16 battery_sample_mv(void)
{
    uint16 raw;

    /* 分压电阻改成 1 M / 220 K 后源阻抗约 180 kΩ，第一次转换的采样电容充不满、读数偏低；
     * 先空转一次把采样电容预充上，第二次才是准的（硬件建议 P00 对地并 100 nF） */
    (void)bsp_adc_read_raw();
    raw = bsp_adc_read_raw();
    if (raw == 0u) {
        return 0u;
    }
    return battery_adc_to_mv(raw);
}

/**
 * @brief  按回差更新低电标志
 */
static void battery_update_low(void)
{
    if (battery_low == 0u) {
        if (battery_mv_value < BATTERY_LOW_MV) {
            battery_low = 1u;
        }
    } else if (battery_mv_value >= BATTERY_RECOVER_MV) {
        battery_low = 0u;
    }
}

/**
 * @brief  初始化（默认停采）
 */
void app_battery_init(void)
{
    battery_enabled   = 0u;
    battery_ready     = 0u;
    battery_low       = 0u;
    battery_mv_value  = 0u;
    battery_next_tick = 0u;
}

/**
 * @brief  使能/停止采样；使能后先等 2 s 再采（避开探头上电的电压跌落）
 * @param  enable 1=开始采样，0=停机并清状态
 */
void app_battery_enable(uint8 enable)
{
    if (enable != 0u) {
        battery_enabled   = 1u;
        battery_ready     = 0u;
        battery_low       = 0u;
        battery_next_tick = bsp_tick_ms() + BATTERY_SETTLE_MS;
    } else {
        battery_enabled = 0u;
        battery_ready   = 0u;
        battery_low     = 0u;
    }
}

/**
 * @brief  采样任务（非阻塞）
 */
void app_battery_task(void)
{
    uint32 now;
    uint32 sum;
    uint8  index;
    uint16 sample_mv;

    if (battery_enabled == 0u) {
        return;
    }

    now = bsp_tick_ms();
    if ((int32)(now - battery_next_tick) < 0) {
        return;
    }
    battery_next_tick = now + BATTERY_SAMPLE_MS;

    if (battery_ready == 0u) {
        // 首次：连续采 8 次求平均；任何一次无效（ADC 超时）就整轮作废、下一轮重来
        sum = 0u;
        for (index = 0u; index < (uint8)(1u << BATTERY_FILTER_SHIFT); index++) {
            sample_mv = battery_sample_mv();
            if (sample_mv == 0u) {
                return;
            }
            sum += (uint32)sample_mv;
        }
        battery_mv_value = (uint16)(sum >> BATTERY_FILTER_SHIFT);
        battery_ready = 1u;
    } else {
        // 之后：一阶滤波（新值占 1/8）；本次无效就保持旧值，避免把 0 mV 滤进去
        sample_mv = battery_sample_mv();
        if (sample_mv != 0u) {
            battery_mv_value = (uint16)(((uint32)battery_mv_value *
                                         ((1u << BATTERY_FILTER_SHIFT) - 1u) + sample_mv) >>
                                        BATTERY_FILTER_SHIFT);
        }
    }

    battery_update_low();
}

/**
 * @brief  是否低电压（首次采样完成前不报低电）
 * @return 1=低电；首次采样完成前恒 0
 */
uint8 app_battery_is_low(void)
{
    if ((battery_ready != 0u) && (battery_low != 0u)) {
        return 1u;
    }
    return 0u;
}
