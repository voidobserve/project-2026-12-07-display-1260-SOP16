// encoding UTF-8
/******************************************************************************
 * 模块：bsp_pin
 * 职责：显示板引脚初始化与电平控制
 * 注意：上电第一步是 P03=0、P11=0（全断、485 收），其它脚随后
 ******************************************************************************/

#include "bsp_pin.h"
#include "user_config.h"

/**
 * @brief  显示板引脚初始化（上电即关机态：电源关、AIP650/蜂鸣器脚保持高阻）
 */
void bsp_pin_init(void)
{
    // 先把锁存器写成安全电平，再切输出，避免复位/切换瞬间的毛刺
    PIN_POWER_EN = BSP_POWER_OFF;
    P0_MD0 &= (uint8)~GPIO_P03_MODE_SEL(0x3);
    P0_MD0 |= GPIO_P03_MODE_SEL(0x1);

    PIN_485_DIR = BSP_485_DIR_RX;
    P1_MD0 &= (uint8)~GPIO_P11_MODE_SEL(0x3);
    P1_MD0 |= GPIO_P11_MODE_SEL(0x1);

    /* P12 是 485（UART1_TX）的复用脚：关机/睡前必须把 FOUT 交回 GPIO 再输出低。
     * 只写锁存器是无效的——FOUT_S12 还选着 uart1_tx 时，引脚由 UART 空闲电平（高）
     * 驱动，会经 SP3485 的 DI 倒灌进已经断电的 3.3V_SW（同一路还带 AIP650） */
    PIN_485_TX = 0;
    FOUT_S12 = GPIO_FOUT_AF_FUNC;
    P1_MD0 &= (uint8)~GPIO_P12_MODE_SEL(0x3);
    P1_MD0 |= GPIO_P12_MODE_SEL(0x1);

    // 按键：输入 + 内部上拉（按下为低）
    P0_MD0 &= (uint8)~GPIO_P02_MODE_SEL(0x3);
    P0_MD0 |= GPIO_P02_MODE_SEL(0x0);
    P0_PU |= GPIO_P02_PULL_UP(0x1);

    P3_MD0 &= (uint8)~GPIO_P30_MODE_SEL(0x3);
    P3_MD0 |= GPIO_P30_MODE_SEL(0x0);
    P3_PU |= GPIO_P30_PULL_UP(0x1);

    // LED：先写灭，再切输出（高=亮）
#if USER_DEBUG_LOG_ENABLE
    // P27 借给调试串口当 UART0_TX 了，不再配置成绿灯（bsp_uart0_init 会把它切成复用输出）
#else
    PIN_LED_GREEN = BSP_LED_OFF;
    P2_MD1 &= (uint8)~GPIO_P27_MODE_SEL(0x3); // P27 在 P2_MD1 的 bit7:6（P2_MD0 的 bit7:6 是 P23）
    P2_MD1 |= GPIO_P27_MODE_SEL(0x1);
#endif

    PIN_LED_RED = BSP_LED_OFF;
    P2_MD0 &= (uint8)~GPIO_P21_MODE_SEL(0x3);
    P2_MD0 |= GPIO_P21_MODE_SEL(0x1);

    /* AIP650 两线与蜂鸣器：P03 上电前保持输入（高阻），
     * 避免往未上电的 AIP650（板内无串阻）或蜂鸣器回路灌电流；
     * 开机时由 bsp_pin_output_enable() 切成输出 */
    P1_MD1 &= (uint8) ~(GPIO_P14_MODE_SEL(0x3) | GPIO_P15_MODE_SEL(0x3) | GPIO_P16_MODE_SEL(0x3));

    /* P14/P15 的上拉保持关闭：30 kΩ 上拉会把 3.3 V 灌进已经断电的 AIP650（同一路 3.3V_SW） */
    P1_PU &= (uint8)~(GPIO_P14_PULL_UP(0x1) | GPIO_P15_PULL_UP(0x1));


    // 清掉睡眠唤醒通道映射（睡眠时由 bsp_sleep 重新配置）
    FIN_S10 = 0x0;
}

/**
 * @brief  关闭 P31[ISP_CLK] / P17[ISP_DAT] 的烧写/调试引脚映射
 * @note   `IO_MAP` bit0：0 = 不选 P31/P17 作烧写调试脚。
 *         写这个寄存器要先 `WDT_KEY=0x55` 解锁、写完 `WDT_KEY=0x00` 重新上锁（手册规定，不是 0xBB）。
 *         关掉之后 P17 悬空也不影响 CPU；不关的话 P17 必须上拉，否则会出现
 *         "能睡（几 µA）但按键唤不醒"的怪现象。
 *         **冷启动和睡眠唤醒都要调用**：唤醒路径会重跑 `system_init()`，不要指望寄存器状态能自动保留
 */
void bsp_pin_disable_isp(void)
{
    WDT_KEY = WDT_KEY_VAL(0x55);   // 解除 IO_MAP 写保护
    IO_MAP &= (uint8)~0x01u;       // bit0=0：不选 P31/P17 作 ISP 脚
    WDT_KEY = WDT_KEY_VAL(0x00);   // 重新上锁
}

/**
 * @brief  开机（P03 已上电）后把蜂鸣器脚切成输出，空闲电平为不响
 * @note   显示两线（P14/P15）归 bsp_display 管，用 bsp_display_pin_init()，这里不再重复配
 */
void bsp_pin_output_enable(void)
{
    PIN_BUZZER = BSP_BUZZER_OFF_LEVEL;

    P1_MD1 &= (uint8)~GPIO_P16_MODE_SEL(0x3);
    P1_MD1 |= GPIO_P16_MODE_SEL(0x1);
    FOUT_S16 = GPIO_FOUT_AF_FUNC;
}

/**
 * @brief  485 方向
 * @param  direction : BSP_485_DIR_RX / BSP_485_DIR_TX
 */
void bsp_pin_485_direction(uint8 direction)
{
    PIN_485_DIR = (direction == BSP_485_DIR_TX) ? 1 : 0;
}

/**
 * @brief  探头 9V + 3.3V_SW 电源使能（同时控制 485 芯片与数码管）
 * @param  enable : BSP_POWER_ON / BSP_POWER_OFF
 */
void bsp_pin_power_enable(uint8 enable)
{
    PIN_POWER_EN = (enable == BSP_POWER_ON) ? 1 : 0;
}

/**
 * @brief  LED 控制
 * @param  led_index : BSP_LED_GREEN（P27）/ BSP_LED_RED（P21）
 * @param  on        : BSP_LED_ON / BSP_LED_OFF
 * @note   USER_DEBUG_LOG_ENABLE=1 时 P27 借给调试串口，绿灯直接忽略
 */
void bsp_pin_led_set(uint8 led_index, uint8 on)
{
    uint8 level;

    level = (on == BSP_LED_ON) ? 1 : 0;
    if (led_index == BSP_LED_GREEN) {
#if USER_DEBUG_LOG_ENABLE
        // P27 是调试串口的 TX，绿灯不可用
#else
        PIN_LED_GREEN = level;
#endif
    } else if (led_index == BSP_LED_RED) {
        PIN_LED_RED = level;
    }
}

/**
 * @brief  蜂鸣器通断（有源：on=低电平响；无源由 bsp_buzzer 翻转）
 *
 * @param  on : 1 = 响，0 = 不响
 */
void bsp_pin_buzzer_set(uint8 on)
{
    PIN_BUZZER = (on != 0u) ? BSP_BUZZER_ON_LEVEL : BSP_BUZZER_OFF_LEVEL;
}

/**
 * @brief  K1 原始电平：1 = 按下
 * @return 1=K1 按下
 */
uint8 bsp_pin_key_power_raw(void)
{
    return (PIN_KEY_POWER == 0) ? 1u : 0u;
}

/**
 * @brief  K2 原始电平：1 = 按下
 * @return 1=K2 按下
 */
uint8 bsp_pin_key_unit_raw(void)
{
    return (PIN_KEY_UNIT == 0) ? 1u : 0u;
}
