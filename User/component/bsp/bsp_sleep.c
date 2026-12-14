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
#define PMU_CON2_ANA_BITS      0x70u
// PMU_CON0 里 VDD POR 与 VBG06_REF 位（官方例程按 0x60 整段处理）
#define PMU_CON0_REF_BITS      0x60u

/**
 * @brief  进入 SLEEP 前的寄存器序列（照抄官方 SLEEP_IO_Goon 例程）
 */
static void sleep_in(void)
{
    SYS_CON6 |= SYS_MPDN_CNT(0x3);              // 关程序存储器供电的延迟 = 4 个系统周期
    SYS_CON7  = (SYS_EXT_SLP_CNT(0x3) |         // 退出低功耗各处延迟 = 4 个系统周期
                 SYS_MTPUP_CNT(0x3)   |
                 SYS_OPM_LDO_CNT(0x3) |
                 SYS_CLSM_LDO_CNT(0x3));
    SYS_CON8 |= SYS_LPSLP_DIS_ANA(0x1);        // 一键关模拟模块（TK/AMP/CMP/ADC）

    CLK_XOSC &= (uint8)~(CLK_XOSC_LOW_EN(0x1) | CLK_XOSC_HIGH_EN(0x1));
    LVD_CON0 &= (uint8)~(LVD_VCC_DETE_EN(0x1) | LVD_VDD_DETE_EN(0x1));
    PMU_CON2 &= (uint8)~PMU_CON2_ANA_BITS;

    CLK_CON0 &= (uint8)~CLK_SYSCLK_SEL(0x3);    // 系统时钟选 RC64K
    FLASH_TIMEREG1 = 0x0;

    PMU_CON0 &= (uint8)~PMU_CON0_REF_BITS;
    CLK_ACON0 &= (uint8)~CLK_AIP_HRC_EN(0x1);   // 关 HRC

    LP_CON = (LP_IDLE_EN(0x1)      |
              LP_SLEEP_GO_EN(0x1)  |            // 唤醒后继续执行后续程序
              LP_GLIRC_EN(0x1)     |            // 睡眠中 gate 掉 RC64K（仅 GPIO 唤醒可用）
              LP_SLEEP_EN(0x1));                // 进 SLEEP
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

    LP_WKPND |= LP_WKUP_0_PCLR(0x1);            // 清通道 0 唤醒标志
    FLASH_TIMEREG1 = 0x58;                     // FLASH 访问速度 = 系统时钟/3
    CLK_CON0 |= CLK_SYSCLK_SEL(0x3);            // 系统时钟回 HIRC 48 MHz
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
     *   只留两个必须的：P17（烧录数据脚）和 P02（唤醒脚，下面单独开） */
    P0_PU  = 0x00u;
    P0_PD  = 0x00u;
    P0_ODN = 0x00u;
    // P1_PU  = (uint8)GPIO_P17_PULL_UP(0x1);
    P1_PU = 0x00u;
    P1_PD  = 0x00u;
    P1_ODN = 0x00u;
    P2_PU  = 0x00u;
    P2_PD  = 0x00u;
    P2_ODN = 0x00u;
    P3_PU  = 0x00u;
    P3_PD  = 0x00u;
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
    P1_MD0 &= (uint8)~(GPIO_P11_MODE_SEL(0x3) | GPIO_P12_MODE_SEL(0x3));
    P1_MD0 |= (uint8)(GPIO_P11_MODE_SEL(0x1) | GPIO_P12_MODE_SEL(0x1));

    // P02 = K1：输入 + 上拉，低电平唤醒
    P0_MD0 &= (uint8)~GPIO_P02_MODE_SEL(0x3);
    P0_MD0 |= GPIO_P02_MODE_SEL(0x0);
    P0_PU  |= GPIO_P02_PULL_UP(0x1);
}

/**
 * @brief  配置 P02 为 SLEEP 唤醒通道 0
 */
static void sleep_wake_config(void)
{
    FIN_S10 = GPIO_FIN_SEL_P02;
    bsp_tick_delay_ms(1u);

    LP_CON &= (uint8)~LP_ISD_DIS_LP_EN(0x1);    // 允许 ISD 模式下进低功耗
    LP_WKPND = LP_WKUP_0_PCLR(0x1);
    LP_WKCON = (uint8)(LP_WKUP_0_EDG(0x1) |     // 低电平触发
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
    WDT_KEY = WDT_KEY_VAL(0x55);          // 解除写保护
    WDT_CON = WDT_PRESCALE_SEL(0x7);      // 1 s
    WDT_KEY = WDT_KEY_VAL(0xCC);          // 使能
}

/**
 * @brief  关机低功耗：配好 IO/唤醒源后进 SLEEP，被 P02 唤醒才返回
 */
void bsp_sleep_enter(void)
{
    SYS_WDT_FEED();

    /* 省电：sleep_in() 只切系统时钟（RC64K），不动 CLK_CON3，UART 模块时钟在睡眠里
     * 还开着、白耗几个 µA；睡前主动关掉。醒来由 power_wake_restore() 重新 init */
#if USER_DEBUG_LOG_ENABLE
    bsp_uart0_deinit();
#endif
    bsp_uart1_deinit();

    sleep_io_config();
    sleep_wake_config();          // 里面有一小段延时，必须在 IE_EA=0 之前做

    /* 关模块时钟：sleep_in() 只切系统时钟（RC64K）+ 一键关模拟模块，**不动 CLK_CON3/CLK_CON4**，
     * TMR0/TMR1/UART0/UART1/ADC 的时钟树在睡眠期间还在跑、白耗电流。
     * 醒来由 power_wake_restore() 里各自的 init 重新打开 */
    CLK_CON3 = 0x00u;
    CLK_CON4 &= (uint8)~CLK_ADC_EN(0x1);
    ADC_CFG0 &= (uint8)~ADC_EN(0x1);

    sleep_wdt_disable();          // 睡眠期间不能让看门狗把系统复位

    // 切 64 kHz 期间不要让 TMR0/UART 中断插进来
    IE_EA = 0;

    sleep_in();
    sleep_out();

    sleep_wdt_enable();           // 醒来立刻把狗开回来

    // 唤醒后关掉唤醒通道（下次睡眠前再开），等调用方重新初始化
    LP_WKCON = 0x00u;
}

#endif // POWER_LOW_POWER_EN
