#include "stm32f10x.h"
#include "delay.h"
#include "beep.h"

/* SOS 节拍：1 单位 = 150ms
 * 一组完整节奏 = ... --- ...  共 34 个单位，约 5.1 秒 */
#define SOS_UNIT_MS     150U

/* 两组 SOS 之间再额外停顿，避免听起来连成一片 */
#define SOS_IDLE_MS     1500U

int main(void)
{
    /* 1. 硬件初始化 */
    Delay_Init();        /* 初始化滴答定时器，提供 1ms 时基 */
    Beep_Init();         /* 初始化蜂鸣器引脚 PA8，默认关闭 */

    while (1)
    {
        /* 2. 播放一次 SOS：三短 三长 三短 */
        Beep_Sos(SOS_UNIT_MS);

        /* 3. 组间停顿后重复 */
        Delay_a(SOS_IDLE_MS);
    }
}