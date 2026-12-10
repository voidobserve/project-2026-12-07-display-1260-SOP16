// encoding UTF-8
/******************************************************************************
 * 模块：app_master
 * 职责：主板侧探头轮询状态机（Modbus 主站）
 ******************************************************************************/

#include "app_master.h"
#include "bsp/bsp_tick.h"
#include "bsp/bsp_uart0.h"
#include "transmitter/transmitter.h"
#include "user_config.h"

#define MASTER_STATE_IDLE         0u
#define MASTER_STATE_POWER_WAIT   1u
#define MASTER_STATE_RESP_WAIT    2u
#define MASTER_STATE_POLL_WAIT    3u

static uint8  master_state;
static uint8  master_retry;
static uint32 master_deadline;
static uint32 master_next_poll;

static uint8  master_valid;
static uint16 master_status_word;
static int16  master_temperature;
static uint16 master_conductivity;
static uint8  master_level;
static uint8  master_error_count;

/**
 * @brief  清空一帧里的测量缓存（不动"最后一次有效值"的显示策略由显示层决定）
 */
static void master_clear_cache(void)
{
    master_valid        = 0u;
    master_status_word  = 0u;
    master_temperature  = 0;
    master_conductivity = 0u;
    master_level        = 0u;
}

/**
 * @brief  发一次 6 寄存器读请求（0x0002~0x0007）
 * @param  now 当前毫秒节拍
 */
static void master_send_poll(uint32 now)
{
    master_retry = 0u;
    bsp_uart0_set_busy(1u);          // 事务开始：调试打印让路
    (void)transmitter_request_read(PROBE_MODBUS_ADDR, PROBE_POLL_REG_START,
                                   PROBE_POLL_REG_COUNT);
    master_deadline = now + PROBE_RESP_TIMEOUT_MS;
    master_state = MASTER_STATE_RESP_WAIT;
}

/**
 * @brief  重发一次当前请求
 * @param  now 当前毫秒节拍
 */
static void master_resend(uint32 now)
{
    (void)transmitter_request_read(PROBE_MODBUS_ADDR, PROBE_POLL_REG_START,
                                   PROBE_POLL_REG_COUNT);
    master_deadline = now + PROBE_RESP_TIMEOUT_MS;
}

/**
 * @brief  应答超时：先重试，再记一次失败
 * @param  now 当前毫秒节拍
 */
static void master_handle_timeout(uint32 now)
{
    if (master_retry < PROBE_RETRY_MAX) {
        master_retry++;
        master_resend(now);
        return;
    }

    master_error_count++;
    if (master_error_count >= PROBE_OFFLINE_FAIL_COUNT) {
        master_valid = 0u;
        master_error_count = PROBE_OFFLINE_FAIL_COUNT;
    }
    master_state = MASTER_STATE_POLL_WAIT;
    master_next_poll = now + PROBE_POLL_PERIOD_MS;
    bsp_uart0_set_busy(0u);         // 事务结束（超时放弃）
}

/**
 * @brief  初始化：只清状态，不上电
 */
void app_master_init(void)
{
    master_state        = MASTER_STATE_IDLE;
    master_retry        = 0u;
    master_deadline     = 0u;
    master_next_poll    = 0u;
    master_error_count  = 0u;
    master_clear_cache();
}

/**
 * @brief  开机启动：等探头 9V 稳定后开始轮询
 */
void app_master_start(void)
{
    uint32 now;

    now = bsp_tick_ms();

    master_state       = MASTER_STATE_POWER_WAIT;
    master_retry       = 0u;
    master_deadline    = now + PROBE_POWER_ON_DELAY_MS;
    master_next_poll   = now;
    master_error_count = 0u;
    master_clear_cache();
}

/**
 * @brief  关机停止：清缓存、待机
 */
void app_master_stop(void)
{
    master_state       = MASTER_STATE_IDLE;
    master_retry       = 0u;
    master_error_count = 0u;
    bsp_uart0_set_busy(0u);
    master_clear_cache();
}

/**
 * @brief  状态机任务（主循环调用）
 */
void app_master_task(void)
{
    uint32 now;

    now = bsp_tick_ms();

    switch (master_state) {
    case MASTER_STATE_POWER_WAIT:
        if ((int32)(now - master_deadline) >= 0) {
            master_send_poll(now);
        }
        break;

    case MASTER_STATE_RESP_WAIT:
        if ((int32)(now - master_deadline) >= 0) {
            master_handle_timeout(now);
        }
        break;

    case MASTER_STATE_POLL_WAIT:
        if ((int32)(now - master_next_poll) >= 0) {
            master_send_poll(now);
        }
        break;

    default:
        master_state = MASTER_STATE_IDLE;
        break;
    }
}

/**
 * @brief  处理探头应答帧（0x03，6 个寄存器 = 12 字节数据）
 * @param  frame 应答帧（地址/功能码/字节数/12 字节数据/CRC）
 * @param  length 帧总长度（字节）
 */
void app_master_handle_frame(const uint8 *frame, uint8 length)
{
    if (master_state != MASTER_STATE_RESP_WAIT) {
        return;
    }
    if (length != PROBE_POLL_FRAME_MIN) {
        return;
    }
    if (frame[0] != PROBE_MODBUS_ADDR) {
        return;
    }
    if (frame[1] != 0x03u) {
        return;                     // 异常帧：等超时重试
    }
    if (frame[2] != PROBE_POLL_BYTES) {
        return;
    }

    master_status_word  = (uint16)(((uint16)frame[3] << 8) | frame[4]);
    master_temperature  = (int16)(((uint16)frame[7] << 8) | frame[8]);
    master_conductivity = (uint16)(((uint16)frame[9] << 8) | frame[10]);
    // 0x0007 是 16 位寄存器（大端），液位是整字非零，不能只看高字节
    master_level        = (uint8)(((((uint16)frame[13] << 8) | frame[14]) != 0u) ? 1u : 0u);

    master_valid = ((master_status_word & PROBE_STATUS_DATA_VALID) != 0u) ? 1u : 0u;
    master_error_count = 0u;

    master_state = MASTER_STATE_POLL_WAIT;
    master_next_poll = bsp_tick_ms() + PROBE_POLL_PERIOD_MS;
    bsp_uart0_set_busy(0u);         // 事务结束（收到有效应答）
}

/**
 * @brief  数据是否有效（探头状态位 bit0）
 * @return 1=探头状态位 bit0=1（数据有效）
 */
uint8 app_master_is_valid(void)
{
    return master_valid;
}

/**
 * @brief  是否已判定离线（连续失败 3 次）
 * @return 1=连续失败达 PROBE_OFFLINE_FAIL_COUNT
 */
uint8 app_master_is_offline(void)
{
    return (master_error_count >= PROBE_OFFLINE_FAIL_COUNT) ? 1u : 0u;
}

/**
 * @brief  温度 ×10 ℃（有符号）
 * @return 温度 ×10 ℃（有符号）
 */
int16 app_master_temperature_x10(void)
{
    return master_temperature;
}

/**
 * @brief  电导率 ×10 µS/cm
 * @return 电导率 ×10 µS/cm
 */
uint16 app_master_conductivity_x10(void)
{
    return master_conductivity;
}

/**
 * @brief  液位（0=无水，1=有水）
 * @return 1=探头接触水面（0x0007 非零）
 */
uint8 app_master_level(void)
{
    return master_level;
}
