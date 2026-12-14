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
static uint8 tick_self_heal_done; // 1 = 已经做过一次"节拍自愈"，避免死循环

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
 * @note   **必须显式打开 TMR0 的模块时钟**：复位后它默认是开的，所以以前不写也能跑；
 *         但 `bsp_sleep_enter()` 睡前会把 `CLK_CON3` 清零（TMR0/TMR1/UART0/UART1/TMR2/I2C/SPI/CRC），
 *         醒来若没人重开，TMR0 就不计数 -> `bsp_tick_delay_ms()` 永远等不到 -> 唤醒后整个流程卡死，
 *         只能等看门狗复位（现场表现："关机后按不醒、没声音、电流还是几~几十 µA"）
 */
void bsp_tick_init(void)
{
    CLK_CON3 |= CLK_TMR0_EN(0x1);                                     // TMR0 模块时钟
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
 * @note   **带自愈与兜底**：万一节拍没在走（TMR0 模块时钟没开、中断被关、唤醒路径没恢复好），
 *         这里不能死等——现场表现就是"按键唤醒后卡在这里：电流从几 µA 跳到 mA、屏也不亮"。
 *         先尝试重新初始化节拍，再不行直接返回，绝不无限循环
 */
void bsp_tick_delay_ms(uint16 delay_ms)
{
    uint32 start_tick;
    uint32 last_tick;
    uint16 idle_rounds = 0u;

    start_tick = bsp_tick_ms();
    last_tick  = start_tick;
    while ((uint32)(bsp_tick_ms() - start_tick) < (uint32)delay_ms) {
        uint32 now = bsp_tick_ms();

        if (now != last_tick) {      // 节拍在动：清自愈/空转计数，正常等
            last_tick = now;
            idle_rounds = 0u;
            tick_self_heal_done = 0u;
            continue;
        }
        /* 判据是"节拍连续多久一点没动"，不是按空转圈数硬算时间：
         * 40000 圈在 48 MHz 下约 40~120 ms，节拍正常时绝碰不到 */
        if (++idle_rounds >= 40000u) {
            idle_rounds = 0u;
            if (tick_self_heal_done != 0u) {
                return;              // 已经重开过一次还不动：直接返回，别把整机卡死
            }
            tick_self_heal_done = 1u;
            bsp_tick_init();         // 重开 TMR0（模块时钟 + 计数 + 中断）
            start_tick = bsp_tick_ms();
            last_tick  = start_tick;
        }
    }
    tick_self_heal_done = 0u;
}
