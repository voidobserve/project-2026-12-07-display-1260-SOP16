// encoding UTF-8
/******************************************************************************
 * 模块：bsp_key
 * 职责：两个按键的消抖、单击/长按事件（移植通用按键驱动的 key_driver_scan）
 * 说明：原驱动是一个 ~85 行的函数，这里按"时间/消抖 → 键值变化分支 →
 *       键值不变分支"等价拆开，判断顺序与条件与正本一致；
 *       正本里没有 PRESS 事件，单击（CLICK）本来就是"松手后才发"
 ******************************************************************************/

#include "bsp_key.h"
#include "bsp_pin.h"
#include "bsp_tick.h"
#include "user_config.h"

// 驱动内部事件（与通用按键驱动一致）
#define KEY_EVENT_NONE      0u
#define KEY_EVENT_CLICK     1u
#define KEY_EVENT_LONG      2u
#define KEY_EVENT_HOLD      3u
#define KEY_EVENT_UP        4u

// 单次扫描的结果
#define KEY_SCAN_END        0u
#define KEY_SCAN_NOTIFY     1u

typedef struct {
    const uint8  scan_times;        // 扫描周期，单位 ms
    volatile uint8 cur_scan_times;  // 1 ms 中断累加，扫描时清零
    volatile uint8 last_key;        // 上一次稳定键值

    volatile uint8 filter_value;    // 消抖：最近一次采样值
    volatile uint8 filter_cnt;      // 消抖：连续一致次数
    const uint8  filter_time;       // 连续一致多少次算稳定

    const uint8  long_time;         // 长按判定（扫描次数）
    const uint8  hold_time;         // HOLD 判定（扫描次数，本工程不用）
    volatile uint8 press_cnt;       // 按下以来过了多少次扫描

    volatile uint8 click_cnt;       // 连击计数（本工程只出单击）
    volatile uint8 click_delay_cnt; // 松手后等连击的延时计数
    const uint8  click_delay_time;  // 松手后等几下再报单击
    volatile uint8 notify_value;    // 延时待发键值

    uint8 (*get_value)(void);       // 读当前键值

    volatile uint8 latest_key_val;  // 最近一次事件里的键值
    volatile uint8 latest_key_event;// 最近一次事件
} key_driver_para_t;

static uint8 key_read_value(void);

static volatile key_driver_para_t key_para = {
    KEY_SCAN_PERIOD_MS,       // scan_times
    0u,                       // cur_scan_times
    KEY_VALUE_NONE,           // last_key
    KEY_VALUE_NONE,           // filter_value
    0u,                       // filter_cnt
    KEY_DEBOUNCE_TIMES,       // filter_time
    KEY_LONG_COUNT,           // long_time
    KEY_HOLD_COUNT,           // hold_time
    0u,                       // press_cnt
    0u,                       // click_cnt
    0u,                       // click_delay_cnt
    KEY_CLICK_DELAY_TIMES,    // click_delay_time
    KEY_VALUE_NONE,           // notify_value
    key_read_value,           // get_value
    0u,                       // latest_key_val
    KEY_EVENT_NONE            // latest_key_event
};

static uint8 key_armed;       // 0 = 先等松手才认键
static volatile uint8 key_long_key = KEY_VALUE_NONE; // 长按锁存（主循环取走前不会被 UP/CLICK 覆盖）

/**
 * @brief  读当前按键值（K1 优先）
 * @return 键值（KEY_VALUE_*，无键为 KEY_VALUE_NONE）
 */
static uint8 key_read_value(void)
{
    if (bsp_pin_key_power_raw() != 0u) {
        return KEY_VALUE_POWER;
    }
    if (bsp_pin_key_unit_raw() != 0u) {
        return KEY_VALUE_UNIT;
    }
    return KEY_VALUE_NONE;
}

/**
 * @brief  扫描节拍到了吗；到了顺手清零
 * @return 1 = 本拍扫描，0 = 未到
 */
static uint8 key_timing_ready(void)
{
    if (key_para.cur_scan_times < key_para.scan_times) {
        return 0u;
    }
    key_para.cur_scan_times = 0u;
    return 1u;
}

/**
 * @brief  消抖：连续 filter_time 次采样一致才算稳定
 * @param  cur_key 本次采到的键值
 * @return 1 = 消抖通过，0 = 还要等
 */
static uint8 key_debounced(uint8 cur_key)
{
    if ((cur_key != key_para.filter_value) && (key_para.filter_time != 0u)) {
        key_para.filter_cnt = 0u;
        key_para.filter_value = cur_key;
        return 0u;
    }
    if (key_para.filter_cnt < key_para.filter_time) {
        key_para.filter_cnt++;
        return 0u;
    }
    return 1u;
}

/**
 * @brief  发出一帧按键事件（清连击状态 + 记录最新事件）
 * @param  key_value 稳定后的键值
 * @param  key_event 事件码（CLICK/LONG/HOLD）
 */
static void key_notify(uint8 key_value, uint8 key_event)
{
    key_para.click_cnt = 0u;
    key_para.notify_value = KEY_VALUE_NONE;
    key_para.latest_key_val = key_value;
    key_para.latest_key_event = key_event;
}

/**
 * @brief  键值发生变化（按下 / 松开）的分支
 * @param  cur_key 本次键值
 * @param  key_value 输出：稳定键值
 * @param  key_event 输出：事件码
 * @return KEY_SCAN_NOTIFY 或 KEY_SCAN_END
 */
static uint8 key_level_change(uint8 cur_key, uint8 *key_value, uint8 *key_event)
{
    if (cur_key == KEY_VALUE_NONE) {
        // 松开：长按/ HOLD 之后松开报 UP；否则开始等连击
        if (key_para.press_cnt >= key_para.long_time) {
            *key_value = key_para.last_key;
            *key_event = KEY_EVENT_UP;
            return KEY_SCAN_NOTIFY;
        }
        key_para.click_delay_cnt = 1u;
        return KEY_SCAN_END;
    }

    // 新按下：重新计时；同一键连击则累加次数
    key_para.press_cnt = 1u;
    if (cur_key != key_para.notify_value) {
        key_para.click_cnt = 1u;
        key_para.notify_value = cur_key;
    } else {
        key_para.click_cnt++;
    }
    return KEY_SCAN_END;
}

/**
 * @brief  键值没变（按住 / 没按）的分支：长按、HOLD、松手出单击
 * @param  cur_key 本次键值
 * @param  key_value 输出：稳定键值
 * @param  key_event 输出：事件码
 * @return KEY_SCAN_NOTIFY 或 KEY_SCAN_END
 */
static uint8 key_steady(uint8 cur_key, uint8 *key_value, uint8 *key_event)
{
    if (cur_key == KEY_VALUE_NONE) {
        if (key_para.click_cnt == 0u) {
            return KEY_SCAN_END;
        }
        if (key_para.click_delay_cnt > key_para.click_delay_time) {
            *key_value = key_para.notify_value;
            *key_event = KEY_EVENT_CLICK;
            return KEY_SCAN_NOTIFY;
        }
        key_para.click_delay_cnt++;
        return KEY_SCAN_END;
    }

    if (key_para.press_cnt < 255u) {
        key_para.press_cnt++;
    }
    if (key_para.press_cnt == key_para.long_time) {
        /* 长按单独锁存：松手报 UP 走的是同一个"最新事件"邮箱，主循环被拖住时
         * UP 会把还没取走的 LONG 顶掉，表现就是"长按了却没响应" */
        key_long_key = cur_key;
        *key_value = cur_key;
        *key_event = KEY_EVENT_LONG;
        return KEY_SCAN_NOTIFY;
    }
    /* HOLD 事件故意不报（本工程用不到）：它会在长按 2.55 s 时覆盖掉还没被主循环取走的
     * LONG 事件，主循环被 Modbus 轮询拖住时就会"长按了却没关机" */
    return KEY_SCAN_END;
}

/**
 * @brief  扫描一次（等价通用按键驱动 key_driver_scan 的主流程）
 */
static void key_driver_scan(void)
{
    uint8 cur_key;
    uint8 key_value;
    uint8 key_event;
    uint8 status;

    if (key_timing_ready() == 0u) {
        return;
    }

    cur_key = key_para.get_value();
    if (key_debounced(cur_key) == 0u) {
        return;
    }

    key_value = KEY_VALUE_NONE;
    key_event = KEY_EVENT_NONE;
    if (cur_key != key_para.last_key) {
        status = key_level_change(cur_key, &key_value, &key_event);
    } else {
        status = key_steady(cur_key, &key_value, &key_event);
    }
    if (status == KEY_SCAN_NOTIFY) {
        key_notify(key_value, key_event);
    }
    key_para.last_key = cur_key;
}

/**
 * @brief  按键初始化（不动 const 成员，只清运行时状态）
 */
void bsp_key_init(void)
{
    key_para.cur_scan_times = 0u;
    key_para.last_key = KEY_VALUE_NONE;
    key_para.filter_value = KEY_VALUE_NONE;
    key_para.filter_cnt = 0u;
    key_para.press_cnt = 0u;
    key_para.click_cnt = 0u;
    key_para.click_delay_cnt = 0u;
    key_para.notify_value = KEY_VALUE_NONE;
    key_para.latest_key_val = KEY_VALUE_NONE;
    key_para.latest_key_event = KEY_EVENT_NONE;
    key_long_key = KEY_VALUE_NONE;
    key_armed = 1u;
}

/**
 * @brief  1 ms 节拍（TMR0 中断里调用）
 * @note   **扫描也放在这里**：`press_cnt` 是按"扫描次数 × 10 ms"算长按时间的，
 *         如果只在主循环里扫，主循环被 Modbus 等待/显示刷新拖慢时扫描次数就不够，
 *         2 s 按下去 press_cnt 攒不到 200 -> 出不了 LONG 事件
 *         （现场现象：关机态能长按开机，开机态长按却关不了机）
 */
void bsp_key_tick_1ms(void)
{
    if (key_para.cur_scan_times < 255u) {
        key_para.cur_scan_times++;
    }
    key_driver_scan();   // 内部 key_timing_ready() 到 10 ms 才真正采样
}

/**
 * @brief  是否允许认键（0 = 等松手）
 * @param  armed 1=正常认键，0=等键松开后才认
 */
void bsp_key_arm(uint8 armed)
{
    key_armed = (armed != 0u) ? 1u : 0u;
}

/**
 * @brief  电源键 K1（P02）当前是否按下（原始电平，不消抖）
 * @return 1=K1 按下
 * @note   **只看 K1**：K1 是开关机键，也是 SLEEP 唯一唤醒源；"等松手再睡"只认 K1，
 *         否则 K2 卡住/受潮会永远挡住关机，变成断着电满速跑、电池耗干。
 *         K2（P30）只在开机态切单位，不参与开关机/睡眠判定
 */
uint8 bsp_key_power_raw_pressed(void)
{
    return (bsp_pin_key_power_raw() != 0u) ? 1u : 0u;
}

/**
 * @brief  扫描并取事件（主循环调用，读完即清，防重复处理）
 * @return BSP_KEY_EVENT_xxx 位组合
 * @note   真正的采样在 1 ms 节拍（`bsp_key_tick_1ms()`）里做，这里只取事件；
 *         这样长按计时按真实时间走，不受主循环卡顿影响
 */
uint8 bsp_key_scan(void)
{
    uint8 events;
    uint8 key_value;
    uint8 key_event;

    if ((key_armed == 0u) && (bsp_key_power_raw_pressed() == 0u)) {
        key_armed = 1u;   // 上电时键按着、但已松开：立即恢复认键
    }

    /* 采样在 1 ms 中断里跑，事件是中断写的、这里读并清零：
     * 读-清必须原子，否则中断恰好插在"读事件"与"清事件"之间会丢掉刚产生的事件 */
    SYS_ENTER_CRITICAL_SECTION();
    if (key_long_key != KEY_VALUE_NONE) {
        key_event = KEY_EVENT_LONG;   // 长按优先，且永远不会被 UP/CLICK 覆盖
        key_value = key_long_key;
        key_long_key = KEY_VALUE_NONE;
        key_para.latest_key_val = KEY_VALUE_NONE;
        key_para.latest_key_event = KEY_EVENT_NONE;
    } else {
        key_event = key_para.latest_key_event;
        key_value = key_para.latest_key_val;
        key_para.latest_key_val = KEY_VALUE_NONE;
        key_para.latest_key_event = KEY_EVENT_NONE;
    }
    SYS_EXIT_CRITICAL_SECTION();

    if (key_event == KEY_EVENT_NONE) {
        return BSP_KEY_EVENT_NONE;
    }

    if (key_armed == 0u) {
        // 上电时键按着：等到松手（UP/CLICK）才认键
        if ((key_event == KEY_EVENT_UP) || (key_event == KEY_EVENT_CLICK)) {
            key_armed = 1u;
        }
        return BSP_KEY_EVENT_NONE;
    }

    events = BSP_KEY_EVENT_NONE;
    if (key_event == KEY_EVENT_CLICK) {
        if (key_value == KEY_VALUE_POWER) {
            events = BSP_KEY_EVENT_POWER_SHORT;
        } else if (key_value == KEY_VALUE_UNIT) {
            events = BSP_KEY_EVENT_UNIT_SHORT;
        }
    } else if (key_event == KEY_EVENT_LONG) {
        if (key_value == KEY_VALUE_POWER) {
            events = BSP_KEY_EVENT_POWER_LONG;
        }
    } else {
        // HOLD / UP 本工程不用
    }
    return events;
}
