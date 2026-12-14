#include "stm32f10x.h"
#include "delay.h"
#include "beep.h"

/* SOS 节拍：1 单位 = 150ms，一轮 ... --- ... 共 34 个单位（约 5.1 秒） */
#define SOS_UNIT_MS     150U

/**
  * @brief  主函数：SOS 完全由 SysTick 中断驱动
  * @note   1. Delay_Init() 配置 SysTick 1ms 中断；
  *         2. Beep_SosStart() 只负责启动状态机，立即返回；
  *         3. 之后每次 SysTick 中断里调用 Beep_SosTick() 推进节奏，
  *            主循环完全是空闲的，可以随时加别的任务。
  */
int main(void)
{
    /* 1. 硬件初始化 */
    Delay_Init();        /* 配置 SysTick：1ms 中断一次 */
    Beep_Init();         /* 初始化蜂鸣器引脚 PA8，默认关闭 */

    /* 2. 启动 SOS 求救信号，函数立即返回 */
    Beep_SosStart(SOS_UNIT_MS);

    /* 3. 主循环空闲：节奏由中断推进，这里不阻塞 */
    while (1)
    {
        /* 可在此加入按键、LED 等其它任务，不会影响 SOS 节奏 */
    }
}