#include "delay.h"

/* 全局毫秒计数，用于记录 SysTick 中断次数（1ms 中断一次） */
static volatile uint32_t g_ms_ticks = 0;

/* 初始化滴答定时器：时钟源为系统时钟 HCLK（72MHz），1ms 中断一次 */
void Delay_Init(void)
{
    SysTick_Config(SystemCoreClock / 1000);
}

/* 毫秒级延时，Delay_a(100) 即代表延时 100 毫秒 */
void Delay_a(uint32_t ms)
{
    uint32_t start = g_ms_ticks;
    while ((g_ms_ticks - start) < ms)
    {
        /* 等待滴答计数达到指定毫秒数 */
    }
}

/* 获取当前毫秒滴答计数 */
uint32_t Delay_GetTick(void)
{
    return g_ms_ticks;
}

/*
 * 滴答定时器中断服务函数。
 * 若工程的 stm32f10x_it.c 中已有 SysTick_Handler，请把 g_ms_ticks++;
 * 移入该函数，避免重复定义；否则保留在本文件即可。
 */
void SysTick_Handler(void)
{
    g_ms_ticks++;
}
