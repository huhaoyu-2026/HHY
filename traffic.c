#include "traffic.h"
#include "delay.h"

/* 相位编号：0 红、1 绿、2 黄、3 全灭 */
#define PHASE_RED       0U
#define PHASE_GREEN     1U
#define PHASE_YELLOW    2U
#define PHASE_OFF       3U
#define PHASE_INVALID   0xFFU

static Traffic_Mode_t s_mode = TRAFFIC_MODE_AUTO;

/* 自动模式本轮起点（毫秒计数），用绝对时间比较，不累积误差 */
static uint32_t s_cycle_start_ms = 0U;

/* 已经输出过的相位，避免每轮循环都重复写 GPIO */
static uint8_t s_phase = PHASE_INVALID;

/**
  * @brief  输出红 / 绿两路电平（低电平点亮）
  */
static void Traffic_Output(uint8_t red_on, uint8_t green_on)
{
    if (red_on != 0U)
    {
        GPIO_ResetBits(TRAFFIC_GPIO_PORT, TRAFFIC_RED_PIN);
    }
    else
    {
        GPIO_SetBits(TRAFFIC_GPIO_PORT, TRAFFIC_RED_PIN);
    }

    if (green_on != 0U)
    {
        GPIO_ResetBits(TRAFFIC_GPIO_PORT, TRAFFIC_GREEN_PIN);
    }
    else
    {
        GPIO_SetBits(TRAFFIC_GPIO_PORT, TRAFFIC_GREEN_PIN);
    }
}

/**
  * @brief  初始化红绿灯引脚：PB5/PB0 推挽输出，初始全灭
  */
void Traffic_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(TRAFFIC_GPIO_CLK, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = TRAFFIC_RED_PIN | TRAFFIC_GREEN_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(TRAFFIC_GPIO_PORT, &GPIO_InitStructure);

    /* 高电平 = 熄灭 */
    GPIO_SetBits(TRAFFIC_GPIO_PORT, TRAFFIC_RED_PIN | TRAFFIC_GREEN_PIN);

    s_mode           = TRAFFIC_MODE_AUTO;
    s_cycle_start_ms = Delay_GetTick();
    s_phase          = PHASE_INVALID;
}

/**
  * @brief  切换工作模式
  * @note   切回 AUTO 时把起点重置到当前时刻，保证从红灯重新开始
  */
void Traffic_SetMode(Traffic_Mode_t mode)
{
    s_mode = mode;

    if (mode == TRAFFIC_MODE_AUTO)
    {
        s_cycle_start_ms = Delay_GetTick();
    }

    s_phase = PHASE_INVALID;    /* 强制下一次 Update 重新输出 */
}

/**
  * @brief  读取当前模式
  */
Traffic_Mode_t Traffic_GetMode(void)
{
    return s_mode;
}

/**
  * @brief  周期处理：根据 SysTick 毫秒计数决定当前相位
  * @note   非阻塞，主循环里反复调用；相位按绝对时间计算，
  *         即使某次调用晚了几毫秒，也会立即纠正，不会累积误差。
  */
void Traffic_Update(void)
{
    uint8_t  phase;
    uint32_t now;
    uint32_t elapsed;

    switch (s_mode)
    {
        case TRAFFIC_MODE_RED:
            phase = PHASE_RED;
            break;

        case TRAFFIC_MODE_OFF:
            phase = PHASE_OFF;
            break;

        case TRAFFIC_MODE_AUTO:
        default:
            now     = Delay_GetTick();
            elapsed = now - s_cycle_start_ms;

            /* 跨过整周期：起点按整周期对齐，避免误差累积 */
            if (elapsed >= TRAFFIC_CYCLE_MS)
            {
                s_cycle_start_ms += (elapsed / TRAFFIC_CYCLE_MS) * TRAFFIC_CYCLE_MS;
                elapsed = now - s_cycle_start_ms;
            }

            if (elapsed < TRAFFIC_RED_MS)
            {
                phase = PHASE_RED;
            }
            else if (elapsed < (TRAFFIC_RED_MS + TRAFFIC_GREEN_MS))
            {
                phase = PHASE_GREEN;
            }
            else
            {
                phase = PHASE_YELLOW;
            }
            break;
    }

    if (phase != s_phase)
    {
        s_phase = phase;

        switch (phase)
        {
            case PHASE_RED:
                Traffic_Output(1U, 0U);     /* 红亮 */
                break;

            case PHASE_GREEN:
                Traffic_Output(0U, 1U);     /* 绿亮 */
                break;

            case PHASE_YELLOW:
                Traffic_Output(1U, 1U);     /* 红+绿 = 黄 */
                break;

            case PHASE_OFF:
            default:
                Traffic_Output(0U, 0U);     /* 全灭 */
                break;
        }
    }
}

/**
  * @brief  自动模式下当前相位剩余毫秒
  */
uint32_t Traffic_GetPhaseRemainMs(void)
{
    uint32_t elapsed;
    uint32_t phase_elapsed;
    uint32_t phase_total;

    if (s_mode != TRAFFIC_MODE_AUTO)
    {
        return 0U;
    }

    elapsed = (Delay_GetTick() - s_cycle_start_ms) % TRAFFIC_CYCLE_MS;

    if (elapsed < TRAFFIC_RED_MS)
    {
        phase_elapsed = elapsed;
        phase_total   = TRAFFIC_RED_MS;
    }
    else if (elapsed < (TRAFFIC_RED_MS + TRAFFIC_GREEN_MS))
    {
        phase_elapsed = elapsed - TRAFFIC_RED_MS;
        phase_total   = TRAFFIC_GREEN_MS;
    }
    else
    {
        phase_elapsed = elapsed - TRAFFIC_RED_MS - TRAFFIC_GREEN_MS;
        phase_total   = TRAFFIC_YELLOW_MS;
    }

    return phase_total - phase_elapsed;
}