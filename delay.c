#include "delay.h"
#include "beep.h"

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
 * 滴答定时器中断服务函数（1ms 一次），本工程唯一的 SysTick 入口。
 * 注意：User\stm32f10x_it.c 中原来那个空的 SysTick_Handler 已删除，
 *       否则会与本函数重复定义，链接报错。
 *
 * 中断里做两件事：
 *   1. 毫秒计数 +1，供 Delay_a / Delay_GetTick 使用；
 *   2. 调用 Beep_SosTick()，由中断推进 SOS 节奏（非阻塞）。
 * 两者都只做简单运算和 GPIO 翻转，中断开销极小。
 */
void SysTick_Handler(void)
{
    g_ms_ticks++;
    Beep_SosTick();
}