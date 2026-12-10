// encoding UTF-8
/******************************************************************************
 * 模块：bsp_buzzer
 * 职责：蜂鸣器"滴滴"节奏；有源/无源由 user_config 的 BUZZER_PASSIVE 选择
 * 时序：响 BUZZER_ON_MS → 停 BUZZER_GAP_MS → 响 …，共 count 声
 ******************************************************************************/

#include "bsp_buzzer.h"
#include "bsp_pin.h"
#include "bsp_tick.h"
#include "user_config.h"

#define BUZZER_STATE_IDLE   0u
#define BUZZER_STATE_ON     1u
#define BUZZER_STATE_GAP    2u

#if BUZZER_PASSIVE
// TMR1 半周期 = 48 MHz / 128 / (2 × 2700 Hz) ≈ 69 个计数 ≈ 184 µs → 约 2.72 kHz
#define BUZZER_TMR1_HALF_PERIOD  ((uint16)((SYSCLK / 128u / (BUZZER_TONE_HZ * 2u)) - 1u))
#endif

static uint8  buzzer_state;
static uint8  buzzer_remain;
static uint32 buzzer_deadline;

/**
 * @brief  开始发声
 */
static void buzzer_tone_start(void)
{
#if BUZZER_PASSIVE
    TMR_ALLCON = TMR1_CNT_CLR(0x1);
    TMR1_PRH = TMR_PERIOD_VAL_H((BUZZER_TMR1_HALF_PERIOD >> 8) & 0xFFu);
    TMR1_PRL = TMR_PERIOD_VAL_L(BUZZER_TMR1_HALF_PERIOD & 0xFFu);
    TMR1_CONH = TMR_PRD_PND(0x1) | TMR_PRD_IRQ_EN(0x1);
    TMR1_CONL = TMR_SOURCE_SEL(0x7) | TMR_PRESCALE_SEL(0x7) | TMR_MODE_SEL(0x1);
#else
    bsp_pin_buzzer_set(1u);
#endif
}

/**
 * @brief  停止发声（TMR1 停计数、引脚回到不响电平）
 */
static void buzzer_tone_stop(void)
{
#if BUZZER_PASSIVE
    TMR1_CONL = TMR_MODE_SEL(0x0);
    TMR1_CONH = TMR_PRD_PND(0x1);
#endif
    bsp_pin_buzzer_set(0u);
}

#if BUZZER_PASSIVE
/**
 * @brief  TMR1 半周期中断：翻转蜂鸣器引脚出方波
 */
void TMR1_IRQHandler(void) interrupt TMR1_IRQn
{
    __IRQnIPnPush(TMR1_IRQn);

    if (TMR1_CONH & TMR_PRD_PND(0x1)) {
        TMR1_CONH |= TMR_PRD_PND(0x1);
        PIN_BUZZER = (PIN_BUZZER != 0) ? 0 : 1;   // 翻转出方波
    }

    __IRQnIPnPop(TMR1_IRQn);
}
#endif

/**
 * @brief  初始化：不响、TMR1 准备好（无源模式）
 */
void bsp_buzzer_init(void)
{
    buzzer_state = BUZZER_STATE_IDLE;
    buzzer_remain = 0u;
    buzzer_deadline = 0u;
    buzzer_tone_stop();

#if BUZZER_PASSIVE
    CLK_CON3 |= CLK_TMR1_EN(0x1);
    __EnableIRQ(TMR1_IRQn);
#endif
}

/**
 * @brief  响 count 声"滴滴"（非阻塞）
 * @param  count : 声数，0 表示不响
 */
void bsp_buzzer_chirp(uint8 count)
{
    if (count == 0u) {
        return;
    }

    buzzer_remain = count;
    buzzer_state = BUZZER_STATE_ON;
    buzzer_deadline = bsp_tick_ms() + BUZZER_ON_MS;
    buzzer_tone_start();
}

/**
 * @brief  节奏推进（主循环调用）
 */
void bsp_buzzer_task(void)
{
    uint32 now;

    if (buzzer_state == BUZZER_STATE_IDLE) {
        return;
    }

    now = bsp_tick_ms();
    if ((int32)(now - buzzer_deadline) < 0) {
        return;
    }

    if (buzzer_state == BUZZER_STATE_ON) {
        buzzer_tone_stop();
        if (buzzer_remain > 0u) {
            buzzer_remain--;
        }
        if (buzzer_remain > 0u) {
            buzzer_state = BUZZER_STATE_GAP;
            buzzer_deadline = now + BUZZER_GAP_MS;
        } else {
            buzzer_state = BUZZER_STATE_IDLE;
        }
        return;
    }

    // GAP 结束：开始下一声
    buzzer_state = BUZZER_STATE_ON;
    buzzer_deadline = now + BUZZER_ON_MS;
    buzzer_tone_start();
}

/**
 * @brief  是否还在响（关机时等它响完再断电）
 * @return 1=还在响或等间隔，0=空闲
 */
uint8 bsp_buzzer_busy(void)
{
    return (buzzer_state != BUZZER_STATE_IDLE) ? 1u : 0u;
}
