#include "delay.h"

/* 全局毫秒计数，记录 SysTick 中断次数（1ms 一次），32 位约 49.7 天回绕 */
static volatile uint32_t g_ms_ticks = 0;

/* 1ms 回调表：各模块自己注册，delay 不再直接依赖任何具体模块 */
static Delay_TickCallback_t s_tick_cb[DELAY_TICK_CB_MAX];

/**
  * @brief  初始化 SysTick（1ms）和 DWT 周期计数器（μs 延时）
  * @note   必须在其它模块注册回调之前调用
  */
void Delay_Init(void)
{
    uint8_t i;

    for (i = 0U; i < DELAY_TICK_CB_MAX; i++)
    {
        s_tick_cb[i] = 0;
    }

    /* 1ms 滴答中断 */
    SysTick_Config(SystemCoreClock / 1000);

    /* 打开 DWT 周期计数器：Cortex-M3 内核自带，不用占用任何定时器外设 */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

/**
  * @brief  阻塞式毫秒延时
  * @note   用无符号差值比较，计数回绕也不会出错
  */
void Delay_a(uint32_t ms)
{
    uint32_t start = g_ms_ticks;

    while ((g_ms_ticks - start) < ms)
    {
        /* 等待滴答计数达到指定毫秒数 */
    }
}

/**
  * @brief  阻塞式微秒延时，基于 DWT 周期计数
  * @note   72MHz 下 1μs = 72 个周期；计数是硬件自增，不受中断影响
  */
void Delay_us(uint32_t us)
{
    uint32_t start = DWT->CYCCNT;
    uint32_t ticks = us * (SystemCoreClock / 1000000U);

    while ((DWT->CYCCNT - start) < ticks)
    {
    }
}

/**
  * @brief  读取当前毫秒计数（非阻塞定时的时基）
  */
uint32_t Delay_GetTick(void)
{
    return g_ms_ticks;
}

/**
  * @brief  注册 1ms 回调
  * @retval 1 = 成功，0 = 没有空槽或参数非法
  */
uint8_t Delay_AddTickCallback(Delay_TickCallback_t cb)
{
    uint8_t i;

    if (cb == 0)
    {
        return 0U;
    }

    for (i = 0U; i < DELAY_TICK_CB_MAX; i++)
    {
        if (s_tick_cb[i] == cb)
        {
            return 1U;              /* 已注册过，避免重复 */
        }
    }

    for (i = 0U; i < DELAY_TICK_CB_MAX; i++)
    {
        if (s_tick_cb[i] == 0)
        {
            s_tick_cb[i] = cb;
            return 1U;
        }
    }

    return 0U;
}

/**
  * @brief  SysTick 中断（1ms），全工程唯一入口
  * @note   1. 毫秒计数 +1；
  *         2. 依次调用各模块注册的 1ms 回调（蜂鸣器 SOS 等）。
  */
void SysTick_Handler(void)
{
    uint8_t i;
    Delay_TickCallback_t cb;

    g_ms_ticks++;

    for (i = 0U; i < DELAY_TICK_CB_MAX; i++)
    {
        cb = s_tick_cb[i];

        if (cb != 0)
        {
            cb();
        }
    }
}