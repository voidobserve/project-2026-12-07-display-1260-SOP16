// encoding UTF-8
/******************************************************************************
 * 模块：bsp_sleep
 * 职责：关机进 SLEEP（官方 SDK 序列）+ P02 唤醒通道配置 + IO 安全态
 * 注意：
 *   1. 进 SLEEP 前必须把系统时钟切到 64 kHz RC，这是官方 sleep_in 内部的顺序；
 *   2. 唤醒后 sleep_out 会把 48 MHz / LVD / POR 复原，接着由调用方重初始化
 *      TMR0 与按键，并把 IE_EA 重新打开；
 *   3. P03 保持"输出低"，防止 Q1/Q2 基极浮空把探头/485 电源误打开
 *   4. 整个模块受 `POWER_LOW_POWER_EN` 控制：为 0 时本文件不产生任何代码，
 *      误用 bsp_sleep_enter() 会直接编译报错（比链接期才发现好）
 ******************************************************************************/

#include "bsp_sleep.h"
#include "bsp_pin.h"
#include "bsp_tick.h"
#include "bsp_uart0.h"
#include "bsp_uart1.h"
#include "user_config.h"

#if POWER_LOW_POWER_EN

// PMU_CON2 里温度传感器/VPTAT_ADC 等位（官方例程按 0x70 整段处理）
#define PMU_CON2_ANA_BITS 0x70u
// PMU_CON0 里 VDD POR 与 VBG06_REF 位（官方例程按 0x60 整段处理）
#define PMU_CON0_REF_BITS 0x60u

/**
 * @brief  进入 SLEEP 前的寄存器序列（照抄官方 SLEEP_IO_Goon 例程）
 */
static void sleep_in(void)
{
    SYS_CON6 |= SYS_MPDN_CNT(0x3);     // 关程序存储器供电的延迟 = 4 个系统周期
    SYS_CON7 = (SYS_EXT_SLP_CNT(0x3) | // 退出低功耗各处延迟 = 4 个系统周期
                SYS_MTPUP_CNT(0x3) | SYS_OPM_LDO_CNT(0x3) | SYS_CLSM_LDO_CNT(0x3));
    SYS_CON8 |= SYS_LPSLP_DIS_ANA(0x1); // 一键关模拟模块（TK/AMP/CMP/ADC）
    /* 明确关掉"快速复位唤醒"：睡眠唤醒要的是"接着跑后续程序"（LP_SLEEP_GO_EN），
     * 不是复位重启。该位的复位默认值手册没写，显式清一次最稳
     * （2026-12-14 排查"长按唤醒后打印出来的却是开机横幅 uart0 init"时加的） */
    SYS_CON8 &= (uint8)~SYS_FAST_RST_EN(0x1);

    CLK_XOSC &= (uint8) ~(CLK_XOSC_LOW_EN(0x1) | CLK_XOSC_HIGH_EN(0x1));
    LVD_CON0 &= (uint8) ~(LVD_VCC_DETE_EN(0x1) | LVD_VDD_DETE_EN(0x1));
    PMU_CON2 &= (uint8)~PMU_CON2_ANA_BITS;

    CLK_CON0 &= (uint8)~CLK_SYSCLK_SEL(0x3); // 系统时钟选 RC64K
    FLASH_TIMEREG1 = 0x0;

    PMU_CON0 &= (uint8)~PMU_CON0_REF_BITS;
    CLK_ACON0 &= (uint8)~CLK_AIP_HRC_EN(0x1); // 关 HRC

    /* ★ 不要带 LP_GLIRC_EN！
     * 官方 SLEEP 例程的 LP_CON 里有 `LP_GLIRC_EN(1)`（"关闭 RC64K 低速时钟"），
     * 但已量产达标的同类 1260 工程（低功耗参考工程）里**没有这一位**：
     *   `LP_CON = (LP_IDLE_EN(1) | LP_SLEEP_GO_EN(1) | LP_SLEEP_EN(1));`
     * 睡眠里把 RC64K 关掉后，唤醒瞬间系统时钟还挂在 RC64K 上（sleep_in 里 CLK_CON0 选的就是它），
     * CPU 可能根本拿不到时钟去执行 sleep_out() → 表现为"睡了再也醒不过来、一行都打不出来" */
    LP_CON = (LP_IDLE_EN(0x1) | LP_SLEEP_GO_EN(0x1) | // 唤醒后继续执行后续程序
              LP_SLEEP_EN(0x1));                      // 进 SLEEP
}

/**
 * @brief  唤醒后的寄存器恢复（照抄官方 SLEEP_IO_Goon 例程）
 */
static void sleep_out(void)
{
    SYS_CON8 &= (uint8)~SYS_LPSLP_DIS_ANA(0x1);
    PMU_CON0 |= PMU_CON0_REF_BITS;
    LVD_CON0 |= (LVD_VCC_DETE_EN(0x1) | LVD_VDD_DETE_EN(0x1));
    PMU_CON2 |= PMU_CON2_ANA_BITS;
    CLK_ACON0 |= CLK_AIP_HRC_EN(0x1);

    /* ★ 必须先等 HIRC 起振稳定，再切系统时钟。官方 sleep_out() 里没有这句，
     * 一旦 HRC 还没稳定就 `CLK_CON0` 切过去，CPU 取指会挂死在这里——
     * 现场就是"按下去电流变大、但什么都没执行（串口一行都打不出来）"。
     * `system_init()` 里那句 `__HIRC_DELAY` 是同一个原因，不能省 */
    __HIRC_DELAY;

    LP_WKPND |= LP_WKUP_0_PCLR(0x1); // 清通道 0 唤醒标志
    FLASH_TIMEREG1 = 0x58;           // FLASH 访问速度 = 系统时钟/3
    CLK_CON0 |= CLK_SYSCLK_SEL(0x3); // 系统时钟回 HIRC 48 MHz
}

/**
 * @brief  睡眠前的 IO 安全态
 */
static void sleep_io_config(void)
{
    // 全部引脚先设为模拟输入（漏电最小）
    P0_MD0 = 0xFFu;
    P0_MD1 = 0xFFu;
    P1_MD0 = 0xFFu;
    P1_MD1 = 0xFFu;
    P2_MD0 = 0xFFu;
    P2_MD1 = 0xFFu;
    P3_MD0 = 0xFFu;
    P3_MD1 = 0xFFu;

    /* 上拉/下拉/开漏全部关掉：
     *   显示两线 P14/P15 的内部上拉（bsp_display_pin_init 里开过）、P30 的按键上拉、
     *   以及各口的 ODN 都要清——模拟输入再挂一个 30 kΩ 上拉，照样会经外部回路漏电。
     *   只留 P02（唤醒脚，下面单独开）必须上拉 */
    P0_PU = 0x00u;
    P0_PD = 0x00u;
    P0_ODN = 0x00u;
    /* P17 原本是烧录数据脚、悬空会让 ICE/烧录接口乱（官方 SLEEP 例程要求上拉）；
     * 但 `main.c` 的 `system_bring_up()` 已经把 `IO_MAP` bit0 清零、关掉了 P31/P17 的
     * 烧录/调试映射，所以这里可以彻底清上拉。
     * **如果以后把系统里那句 `IO_MAP &= ~0x01` 去掉（恢复烧录功能），必须把 P17 上拉加回来**，
     * 否则现象是"能睡（几 µA）但按键唤不醒" */
    P1_PU = 0x00u;
    P1_PD = 0x00u;
    P1_ODN = 0x00u;
    P2_PU = 0x00u;
    P2_PD = 0x00u;
    P2_ODN = 0x00u;
    P3_PU = 0x00u;
    P3_PD = 0x00u;
    P3_ODN = 0x00u;

    // P03 输出低：电源必须保持关断，且不能被浮空基极误开
    P0_MD0 &= (uint8)~GPIO_P03_MODE_SEL(0x3);
    P0_MD0 |= GPIO_P03_MODE_SEL(0x1);
    PIN_POWER_EN = BSP_POWER_OFF;

    // 485 的 DI/DE 输出低：芯片断电时不倒灌。P12 必须先把 FOUT 交回 GPIO，
    // 否则输出源还是 uart1_tx（空闲为高），锁存器写 0 不生效
    FOUT_S12 = GPIO_FOUT_AF_FUNC;
    PIN_485_TX = 0;
    PIN_485_DIR = BSP_485_DIR_RX;
    P1_MD0 &= (uint8) ~(GPIO_P11_MODE_SEL(0x3) | GPIO_P12_MODE_SEL(0x3));
    P1_MD0 |= (uint8)(GPIO_P11_MODE_SEL(0x1) | GPIO_P12_MODE_SEL(0x1));

    // P02 = K1：输入 + 上拉，低电平唤醒
    P0_MD0 &= (uint8)~GPIO_P02_MODE_SEL(0x3);
    P0_MD0 |= GPIO_P02_MODE_SEL(0x0);
    P0_PU |= GPIO_P02_PULL_UP(0x1);
}

/**
 * @brief  配置 P02 为 SLEEP 唤醒通道 0
 */
static void sleep_wake_config(void)
{
    FIN_S10 = GPIO_FIN_SEL_P02;
    bsp_tick_delay_ms(1u);

    /* 这里**不要读写 LP_CON**：`LP_ISD_DIS_LP_EN`(bit3) 由 sleep_in() 末尾对 LP_CON 的
     * 整字节赋值保证为 0（= ISD 模式下允许低功耗），不需要再 RMW；
     * 唤醒后写 LP_CON 等于重新下睡眠命令（见坑 47），删掉更稳 */
    LP_WKPND = LP_WKUP_0_PCLR(0x1);
    LP_WKCON = (uint8)(LP_WKUP_0_EDG(0x1) | // 低电平触发
                       LP_WKUP_0_EN(0x1));
}

/**
 * @brief  关看门狗
 * @note   WDT 用常开的 32 kHz RC，默认 2 s 复位；SLEEP 期间到点会复位整个系统，
 *         所以进睡眠前必须关掉，否则"关机"会变成每 ~2 s 复位一次
 */
static void sleep_wdt_disable(void)
{
    WDT_KEY = WDT_KEY_VAL(0xDD);
}

/**
 * @brief  唤醒后重开看门狗（1 s 周期，主循环每秒多次喂狗）
 */
static void sleep_wdt_enable(void)
{
    WDT_KEY = WDT_KEY_VAL(0x55);     // 解除写保护
    WDT_CON = WDT_PRESCALE_SEL(0x7); // 1 s
    WDT_KEY = WDT_KEY_VAL(0xCC);     // 使能
}

/**
 * @brief  睡前关外设：**只停计数、只关模拟**，一律不动模块时钟树
 * @note   做法对照已量产达标的同类 1260 工程（低功耗参考工程）里的 `low_power_in()`：
 *         TMR0 停计数、ADC 关 CMP/BIAS/EN、UART 关 EN，而 CLK_CON2/3/4 一处都不碰。
 *         之前为了省电去清 CLK_CON3，唤醒后必须逐个重开，漏一个就卡死（TMR0 时钟没重开
 *         -> `bsp_tick_delay_ms()` 死等 -> 电流反而变大）。省那点电不值得这个风险。
 *         TMR1 本工程没用到（有源蜂鸣器不走 PWM/TMR1），所以不必管
 */
static void sleep_peripheral_off(void)
{
    TMR0_CONL &= (uint8)~TMR_MODE_SEL(0x03); // 停 TMR0 计数（模块时钟留着，唤醒即用）
    TMR0_CONH |= TMR_PRD_PND(0x1);           // 清 pending：留着的话刚进 SLEEP 就被它拽醒

    ADC_ACON0 &= (uint8) ~(ADC_CMP_EN(0x1) |  // 关内部比较器
                           ADC_BIAS_EN(0x1)); // 关内部偏置电流（之前 ~100 µA 的大头）
    ADC_CFG0 &= (uint8)~ADC_EN(0x1);          // 关 ADC
}

/**
 * @brief  唤醒后收尾：关唤醒通道，并记录本轮是否真睡过
 * @note   **不要在这里写 `LP_CON`**：它是"下睡眠指令"的寄存器，唤醒后再写一次
 *         （哪怕是清位）硬件会立刻又进 SLEEP，表现为日志停在 `[W][C0]` 后不动。
 *         官方例程与量产达标的同类 1260 工程唤醒后都不碰 `LP_CON`
 */
static void sleep_after_wake(void)
{
    /* ★ 唤醒后**绝对不要再去写 LP_CON**！
     * `LP_CON` 是"下睡眠指令"的寄存器：对它做 `&= ...` 这种读-改-写，等于在唤醒后又
     * 重新下发了一遍睡眠命令，硬件立刻再次进 SLEEP —— 现场表现就是日志停在
     * `[W][C0]` 之后再也不动（芯片又睡回去了）。
     * 官方 SLEEP 例程和量产达标的同类 1260 工程，唤醒后都**不碰 LP_CON**，只清唤醒通道。 */
    LP_WKCON = 0x00u; // 关唤醒通道（下次睡前再开）
}

/**
 * @brief  关机低功耗：配好 IO/唤醒源后进 SLEEP，被 P02 唤醒才返回
 */
void bsp_sleep_enter(void)
{
    SYS_WDT_FEED();

#if USER_DEBUG_LOG_ENABLE
    /* 台架诊断：每次进 SLEEP 前打一行。日志里能看到 [Sleep] 但按键后没有任何后续
     * -> 说明芯片根本没被唤醒（查唤醒源），而不是唤醒后卡住 */
    printf("[Sleep]\r\n");
#endif

/* 串口是唯一"关-开成对"设计的模块：deinit 关 UART_EN + 自己的模块时钟位，
     * 开机后 bsp_uart0_init()/bsp_uart1_init() 会成对打开。
     * 关机态**必须**关掉 UART0：P27 与绿灯共用，UART0 开着时 TX 空闲为高 ->
     * 关机态绿灯会一直亮着（用户看得见）、还多耗电流 */
#if USER_DEBUG_LOG_ENABLE
    bsp_uart0_deinit();
#endif
    bsp_uart1_deinit();

    sleep_io_config();
    sleep_wake_config(); // 里面有一小段延时，必须在 IE_EA=0 之前做
    sleep_peripheral_off();

    sleep_wdt_disable(); // 睡眠期间不能让看门狗把系统复位

    /* 清 sleep 标志用**赋值**而不是 |=：SYS_PND 的 bit0/bit2 是"写 1 触发系统软复位"，
     * 读-改-写会把上次残留的复位标志又写回去，等于临睡前给自己一发软复位 */
    SYS_PND = (uint8)SYS_LP_STA_CLR(0x1);

    // 切 64 kHz 期间不要让 TMR0/UART 中断插进来
    /* 注意：函数返回时 IE_EA 仍是 0，由调用方 power_wake_restore() 里的 IE_EA=1 恢复
     * （官方例程与量产工程同构；将来若新增调用点，必须自己把中断开回来） */
    IE_EA = 0;

    sleep_in();
    sleep_out();

#if USER_DEBUG_LOG_ENABLE
    /* 临时诊断（USER_DEBUG_LOG_ENABLE=1 才有）：唤醒后立刻把调试口开回来打标记。
     * 看到 "[W]"      = 芯片确实是从 SLEEP 出来的（不是复位）；
     * 没看到 [W] 但随后出现 "uart0 init" = 唤醒变成了复位重启；
     * 有 [W] 但后面出现 "uart0 init"       = 醒后流程崩了、被看门狗复位 */
    bsp_uart0_init();
    LOG("[W]\r\n");
#endif

    sleep_after_wake();
    sleep_wdt_enable(); // 把狗开回来

#if USER_DEBUG_LOG_ENABLE
    LOG("[E]\r\n");
#endif
}

#endif // POWER_LOW_POWER_EN
