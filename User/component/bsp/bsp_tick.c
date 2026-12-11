// encoding UTF-8
/******************************************************************************
 * 模块：bsp_tick
 * 职责：TMR0 1 ms 中断维护 32 位毫秒计数；提供延时与取当前 tick
 * 注意：32 位计数在 8051 上是多字节读写，bsp_tick_ms() 用临界区保护
 ******************************************************************************/

#include "bsp_tick.h"
#include "bsp_irq.h"
#include "bsp_key.h"
#include "bsp_buzzer.h"
#include "user_config.h"

static volatile uint32 system_tick_ms;

/**
 * @brief  TMR0 1 ms 中断
 */
void TMR0_IRQHandler(void) interrupt TMR0_IRQn
{
    __IRQnIPnPush(TMR0_IRQn);

    if (TMR0_CONH & TMR_PRD_PND(0x1)) {
        TMR0_CONH |= TMR_PRD_PND(0x1);   // 写 1 清 pending
        system_tick_ms++;
        bsp_key_tick_1ms();              // 按键驱动的 1 ms 扫描节拍
        bsp_buzzer_tick_1ms();           // 蜂鸣器"响/停"节拍
    }

    __IRQnIPnPop(TMR0_IRQn);
}

/**
 * @brief  启动 1 ms 节拍
 * @note   只开 TMR0 的模块中断，总中断 IE_EA 由 main 统一打开
 */
void bsp_tick_init(void)
{
    TMR_ALLCON = TMR0_CNT_CLR(0x1);                                   // 计数清零
    TMR0_PRH = TMR_PERIOD_VAL_H((BSP_TICK_1MS_PERIOD >> 8) & 0xFFu);
    TMR0_PRL = TMR_PERIOD_VAL_L(BSP_TICK_1MS_PERIOD & 0xFFu);
    TMR0_CONH = TMR_PRD_PND(0x1) | TMR_PRD_IRQ_EN(0x1);
    TMR0_CONL = TMR_SOURCE_SEL(0x7) | TMR_PRESCALE_SEL(0x7) | TMR_MODE_SEL(0x1);

    __EnableIRQ(TMR0_IRQn);
}

/**
 * @brief  取当前毫秒计数
 * @return 开机以来的毫秒数（32 位回绕）
 */
uint32 bsp_tick_ms(void)
{
    uint32 tick_value;

    SYS_ENTER_CRITICAL_SECTION();
    tick_value = system_tick_ms;
    SYS_EXIT_CRITICAL_SECTION();

    return tick_value;
}

/**
 * @brief  忙等延时（毫秒）
 * @param  delay_ms : 延时长度，必须小于 65535
 * @note   依赖 TMR0 中断与 EA=1；只在主循环上下文使用
 */
void bsp_tick_delay_ms(uint16 delay_ms)
{
    uint32 start_tick;

    start_tick = bsp_tick_ms();
    while ((bsp_tick_ms() - start_tick) < delay_ms) {
        // 忙等，1 ms 粒度
    }
}
