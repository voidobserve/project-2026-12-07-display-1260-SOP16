// encoding UTF-8
/******************************************************************************
 * 模块：app_display
 * 职责：显示内容组织（温度/电导率）、按键、入水蜂鸣
 * 段码：bit0=A … bit6=G，bit7=DP；共阴，1=亮
 ******************************************************************************/

#include "app_display.h"
#include "app_master.h"
#include "app_power.h"
#include "bsp/bsp_display.h"
#include "bsp/bsp_buzzer.h"
#include "bsp/bsp_tick.h"
#include "bsp/bsp_key.h"
#include "user_config.h"

#define DISPLAY_PAGE_TEMP  0u
#define DISPLAY_PAGE_COND  1u
#define DISPLAY_PAGE_COUNT 2u

#define DISPLAY_CODE_BLANK 0x00u
#define DISPLAY_CODE_MINUS 0x40u
#define DISPLAY_CODE_DP    0x80u

// 字母的 7 段近似码
#define DISPLAY_CHAR_C 0x39u // A,D,E,F
#define DISPLAY_CHAR_E 0x79u // A,D,E,F,G
#define DISPLAY_CHAR_F 0x71u // A,E,F,G
#define DISPLAY_CHAR_N 0x37u // A,B,C,E,F（大写 N）

// 数字的 7 段近似码
static const uint8 code display_font_digits[10] = {0x3Fu, 0x06u, 0x5Bu, 0x4Fu, 0x66u,
                                                   0x6Du, 0x7Du, 0x07u, 0x7Fu, 0x6Fu};

static uint8 display_segments[DISPLAY_DIGITS];
static uint8 display_written[DISPLAY_DIGITS];
static uint8 display_page;
static uint8 display_unit_fahrenheit;
static uint8 display_marker; // 1 = 正在显示 C/F/EC 标识
static uint32 display_marker_tick;
static uint32 display_last_refresh;
static uint32 display_last_keepalive;
static uint8 display_force;
static uint8 display_last_level;
static uint32 display_last_water_beep; // 上一次"有水"提示音的时刻（重复提醒用）

/**
 * @brief  全部清空
 */
static void display_fill_blank(void)
{
    uint8 index;

    for (index = 0u; index < DISPLAY_DIGITS; index++) {
        display_segments[index] = DISPLAY_CODE_BLANK;
    }
}

/**
 * @brief  显示 "----"
 */
static void display_fill_error(void)
{
    uint8 index;

    for (index = 0u; index < DISPLAY_DIGITS; index++) {
        display_segments[index] = DISPLAY_CODE_MINUS;
    }
}

/**
 * @brief  无符号整数右对齐显示（最多 4 位）
 * @param  value 右对齐无符号整数（0~9999）
 */
static void display_fill_uint(uint16 value)
{
    uint8 digits[DISPLAY_DIGITS];
    uint8 count;
    uint8 index;

    count = 0u;
    do {
        digits[count] = (uint8)(value % 10u);
        value = (uint16)(value / 10u);
        count++;
    } while ((value != 0u) && (count < DISPLAY_DIGITS));

    display_fill_blank();
    for (index = 0u; index < count; index++) {
        display_segments[DISPLAY_DIGITS - 1u - index] = display_font_digits[digits[index]];
    }
}

/**
 * @brief  有符号一位小数，数字靠右对齐
 * @param  value_x10 ×10 单位的数值（可负）
 * @return 1 = 放得下，0 = 超出 4 位
 * @note   负数时负号固定第 1 位、数字靠右：-12.0 → "-12.0"，-1.2 → "- 1.2"（第 2 位空）
 */
static uint8 display_fill_decimal(int32 value_x10)
{
    int32 magnitude;
    uint16 integer_part;
    uint8 negative;
    uint8 pos;
    uint8 int_digits;
    uint8 remain;

    negative = (value_x10 < 0L) ? 1u : 0u;
    magnitude = (negative != 0u) ? (-value_x10) : value_x10;
    if (magnitude > 9999L) {
        return 0u;
    }

    integer_part = (uint16)(magnitude / 10L);
    int_digits = 1u;
    if (integer_part >= 100u) {
        int_digits = 3u;
    } else if (integer_part >= 10u) {
        int_digits = 2u;
    }
    if ((uint8)(int_digits + 1u + negative) > DISPLAY_DIGITS) {
        return 0u;
    }

    display_fill_blank();

    pos = DISPLAY_DIGITS;
    pos--;
    display_segments[pos] = display_font_digits[(uint8)(magnitude % 10L)];
    pos--;
    display_segments[pos] = display_font_digits[(uint8)(integer_part % 10u)];
    display_segments[pos] |= DISPLAY_CODE_DP;
    integer_part = (uint16)(integer_part / 10u);

    remain = (uint8)(int_digits - 1u);
    while (remain > 0u) {
        pos--;
        display_segments[pos] = display_font_digits[(uint8)(integer_part % 10u)];
        integer_part = (uint16)(integer_part / 10u);
        remain--;
    }

    if (negative != 0u) {
        display_segments[0] = DISPLAY_CODE_MINUS; // 负号固定最高位，数字仍在右侧对齐
    }
    return 1u;
}

/**
 * @brief  温度页：℃ 或 ℉，一位小数；超传感器量程返回 0
 * @return 1=已组码，0=超量程显示 ----
 */
static uint8 display_compose_temperature(void)
{
    int32 value_x10;

    value_x10 = (int32)app_master_temperature_x10();
    if ((value_x10 < (int32)DISPLAY_TEMP_MIN_X10) || (value_x10 > (int32)DISPLAY_TEMP_MAX_X10)) {
        return 0u;
    }

    if (display_unit_fahrenheit != 0u) {
        value_x10 = (value_x10 * TEMP_F_SCALE_NUM) / TEMP_F_SCALE_DEN + TEMP_F_OFFSET;
    }

    return display_fill_decimal(value_x10);
}

/**
 * @brief  电导率页：<1000 一位小数，>=1000 整数；越界返回 0
 * @return 1=已组码，0=无效/超量程显示 ----
 */
static uint8 display_compose_conductivity(void)
{
    uint16 value_x10;

    value_x10 = app_master_conductivity_x10();
    if (value_x10 > DISPLAY_COND_RAW_MAX) {
        return 0u;
    }

    if (value_x10 <= DISPLAY_COND_DECIMAL_MAX_X10) {
        return display_fill_decimal((int32)value_x10);
    }

    display_fill_uint((uint16)(value_x10 / 10u));
    return 1u;
}

/**
 * @brief  切页/切单位后的 1 s 标识：温度页 C 或 F，电导率页 EC
 */
static void display_fill_marker(void)
{
    if (display_page == DISPLAY_PAGE_TEMP) {
        if (display_unit_fahrenheit != 0u) {
            display_segments[DISPLAY_DIGITS - 1u] = DISPLAY_CHAR_F;
        } else {
            display_segments[DISPLAY_DIGITS - 1u] = DISPLAY_CHAR_C;
        }
        return;
    }

    display_segments[DISPLAY_DIGITS - 2u] = DISPLAY_CHAR_E;
    display_segments[DISPLAY_DIGITS - 1u] = DISPLAY_CHAR_C;
}

/**
 * @brief  按当前状态生成段码
 */
static void display_compose_current(void)
{
    uint8 ok;

    display_fill_blank();

    if (display_marker != 0u) {
        display_fill_marker();
        return;
    }

    if (app_master_is_offline() != 0u) {
        // 通讯断开：显示 nC
        display_segments[DISPLAY_DIGITS - 2u] = DISPLAY_CHAR_N;
        display_segments[DISPLAY_DIGITS - 1u] = DISPLAY_CHAR_C;
        return;
    }

    if (app_master_is_valid() == 0u) {
        display_fill_error();
        return;
    }

    if (display_page == DISPLAY_PAGE_TEMP) {
        ok = display_compose_temperature();
    } else {
        ok = display_compose_conductivity();
    }
    if (ok == 0u) {
        display_fill_error();
    }
}

/**
 * @brief  段码有变化（或强制）才写 AIP650（省电、少误码）
 * @param  force 1=无条件整屏重写，0=仅段码变化时写
 */
static void display_refresh(uint8 force)
{
    uint8 index;
    uint8 changed;

    changed = force;
    for (index = 0u; index < DISPLAY_DIGITS; index++) {
        if (display_segments[index] != display_written[index]) {
            changed = 1u;
        }
    }
    if (changed == 0u) {
        return;
    }

    bsp_display_show(display_segments);
#if USER_DEBUG_LOG_ENABLE
    LOG("[SEG] page=%u f=%u %02X %02X %02X %02X\r\n", (uint8)display_page, (uint8)display_unit_fahrenheit,
        (unsigned)display_segments[0], (unsigned)display_segments[1], (unsigned)display_segments[2],
        (unsigned)display_segments[3]);
#endif
    for (index = 0u; index < DISPLAY_DIGITS; index++) {
        display_written[index] = display_segments[index];
    }
}

/**
 * @brief  水位提示音：有水每 BUZZER_WATER_REPEAT_MS 响两声；没水立即闭嘴（关机那一声由 power_shutdown() 发）
 */
static void display_update_buzzer(void)
{
    uint8 level;
    uint32 now;

    // 数据无效/离线按"没水"处理：不能确认有水就不该一直响
    level = 0u;
    if (app_master_is_valid() != 0u) {
        level = app_master_level();
    }
    if (level == 0u) {
        if (display_last_level != 0u) {
            bsp_buzzer_stop(); // 水没了：立即闭嘴，不等这一轮响完
            display_last_level = 0u;
        }
        return;
    }
    now = bsp_tick_ms();
    if (display_last_level == 0u) {
        bsp_buzzer_chirp(BUZZER_CHIRP_COUNT); // 刚入水：立刻"滴滴"两声
        display_last_level = 1u;
        display_last_water_beep = now;
        return;
    }
    if ((uint32)(now - display_last_water_beep) >= BUZZER_WATER_REPEAT_MS) {
        display_last_water_beep = now;
        bsp_buzzer_chirp(BUZZER_CHIRP_COUNT); // 还在水里：隔一段时间再提醒
    }
}

/**
 * @brief  初始化（每次开机调用）：默认温度页、摄氏度，先显示 1 s 标识
 */
void app_display_init(void)
{
    uint32 now;
    uint8 index;

    now = bsp_tick_ms();

    display_page = DISPLAY_PAGE_TEMP;
    display_unit_fahrenheit = 0u;
    display_marker = 1u;
    display_marker_tick = now + DISPLAY_MARKER_MS;
    display_last_refresh = now;
    display_last_keepalive = now;
    display_force = 0u;
    display_last_level = 0u;

    display_fill_blank();
    for (index = 0u; index < DISPLAY_DIGITS; index++) {
        display_written[index] = 0xFFu; // 强制首帧写入
    }

    display_compose_current();
    display_refresh(1u);
}

/**
 * @brief  显示任务（主循环调用）
 * @param  key_events : bsp_key_scan() 的事件位
 */
void app_display_task(uint8 key_events)
{
    uint32 now;

    now = bsp_tick_ms();

    // K1 短按，切换显示页（温度/电导率）
    if ((key_events & BSP_KEY_EVENT_POWER_SHORT) != 0u) {
        display_page = (uint8)((display_page + 1u) % DISPLAY_PAGE_COUNT);
        display_marker = 1u;
        display_marker_tick = now + DISPLAY_MARKER_MS;
    }

    // K2 短按，切换温度单位（C/F）
    if ((key_events & BSP_KEY_EVENT_UNIT_SHORT) != 0u) {
        if (display_page == DISPLAY_PAGE_TEMP) {
            display_unit_fahrenheit ^= 1u;
            display_marker = 1u;
            display_marker_tick = now + DISPLAY_MARKER_MS;
        }
    }

#if BUZZER_TEST_ON_KEY
    if ((key_events & (BSP_KEY_EVENT_POWER_SHORT | BSP_KEY_EVENT_UNIT_SHORT)) != 0u) {
        bsp_buzzer_chirp(BUZZER_CHIRP_COUNT); // 台架测试：短按就响
    }
#endif

    if ((display_marker != 0u) && ((int32)(now - display_marker_tick) >= 0)) {
        display_marker = 0u;
    }

    /* 定期重发使能（0x48）并整屏重写：AIP650 上电首帧可能被 POR 吃掉，
     * 长排线干扰也可能打乱显存，靠这个自恢复 */
    if ((uint32)(now - display_last_keepalive) >= DISPLAY_KEEPALIVE_MS) {
        display_last_keepalive = now;
        bsp_display_set_brightness(DISPLAY_BRIGHTNESS);
        display_force = 1u;
    }

    if ((uint32)(now - display_last_refresh) >= DISPLAY_REFRESH_MS) {
        display_last_refresh = now;
        display_compose_current();
        display_refresh(display_force);
        display_force = 0u;
    }

    display_update_buzzer();
}

#if DISPLAY_SELFTEST
static const uint8 selftest_all_on[DISPLAY_DIGITS] = {0xFFu, 0xFFu, 0xFFu, 0xFFu};
static const uint8 selftest_all_off[DISPLAY_DIGITS] = {0x00u, 0x00u, 0x00u, 0x00u};
static const uint8 selftest_number[DISPLAY_DIGITS] = {0x06u, 0x5Bu, 0x4Fu, 0x66u};       // "1234"
static const uint8 selftest_temp[DISPLAY_DIGITS] = {0x00u, 0x5Bu, 0x6Du | 0x80u, 0x4Fu}; // "25.3"

/**
 * @brief  自检等待：每 10 ms 扫一次键并喂狗，长按关机时返回 0
 * @param  delay_ms 等待毫秒数
 * @return 1=等完，0=期间被关机
 */
static uint8 selftest_wait(uint16 delay_ms)
{
    uint16 elapsed;
    uint8 events;

    for (elapsed = 0u; elapsed < delay_ms; elapsed = (uint16)(elapsed + KEY_SCAN_PERIOD_MS)) {
        SYS_WDT_FEED();
        events = bsp_key_scan();
        app_power_task(events);
        if (app_power_is_on() == 0u) {
            return 0u;
        }
        bsp_tick_delay_ms(KEY_SCAN_PERIOD_MS);
    }
    return 1u;
}

/**
 * @brief  一轮自检图案：全亮 -> 逐位 -> 逐段 -> 全灭
 * @note   第 9 拍固定"释放 DIN"：保持推挽那一版实测点不亮——那一拍是芯片在驱动 DIN，
 *         两个都驱动会把帧丢掉
 */
static void selftest_pattern_round(void)
{
    uint8 index;
    uint8 segments[DISPLAY_DIGITS];

    bsp_display_set_brightness(DISPLAY_SELFTEST_BRIGHTNESS);
    BSP_DISPLAY_REPORT(3u); // 3 = 每轮开始（看流程是否还在跑、帧数是否在涨）

    // 全部显示
    bsp_display_show(selftest_all_on);
    if (selftest_wait(1600u) == 0u) {
        return;
    }

    // 逐位 显示 8 和 小数点
    for (index = 0u; index < DISPLAY_DIGITS; index++) {
        segments[0] = 0u;
        segments[1] = 0u;
        segments[2] = 0u;
        segments[3] = 0u;
        segments[index] = 0xFFu;
        bsp_display_show(segments);
        if (selftest_wait(800u) == 0u) {
            return;
        }
    }

    // 所有位对应的数码管， 逐段 显示 a - h
    for (index = 0u; index < 8u; index++) { 
        segments[0] = (uint8)(1u << index);
        segments[1] = (uint8)(1u << index);
        segments[2] = (uint8)(1u << index);
        segments[3] = (uint8)(1u << index);
        bsp_display_show(segments);
        if (selftest_wait(400u) == 0u) {
            return;
        }
    }

    /* 数字/小数点：一眼确认位序和段码换算（应显示 1234 和 25.3） */
    // 显示 1234
    bsp_display_show(selftest_number);
    if (selftest_wait(1200u) == 0u) {
        return;
    }
    
    // 显示 25.3
    bsp_display_show(selftest_temp);
    if (selftest_wait(1200u) == 0u) {
        return;
    }

    // 全部熄灭
    bsp_display_show(selftest_all_off);
    (void)selftest_wait(800u);
}

/**
 * @brief  显示自检入口：先打一行状态，再循环跑图案
 * @note   不自带蜂鸣：ACK 看 `[DSP]` 打印里的 ack 字段，免得每次开机都滴滴。
 *         只跑显示，不碰探头/电池。
 */
void app_display_selftest(void)
{
    bsp_display_ack_clear();
    bsp_display_set_brightness(DISPLAY_SELFTEST_BRIGHTNESS);
    bsp_display_show(selftest_all_on);

    while (1) {
        SYS_WDT_FEED();
        selftest_pattern_round();
        if (app_power_is_on() == 0u) {
            return; // 长按 K1 已关机（P03 断电）：退出自检，交回 main 的正常流程
        }
    }
}
#endif