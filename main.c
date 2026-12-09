#include "stm32f10x.h"
#include "delay.h"
#include "beep.h"

/* 定义蜂鸣器状态枚举 */
typedef enum
{
    BEEP_STATE_ON = 0,   /* 蜂鸣器响状态 */
    BEEP_STATE_OFF       /* 蜂鸣器停状态 */
} BEEP_State_t;

int main(void)
{
    BEEP_State_t beep_state = BEEP_STATE_ON;

    /* 1. 硬件初始化 */
    Delay_Init();        /* 初始化滴答定时器 */
    Beep_Init();         /* 初始化蜂鸣器引脚 */

    while (1)
    {
        /* 2. 状态机：switch-case 配合 Delay_a 实现响 / 停交替 */
        switch (beep_state)
        {
            case BEEP_STATE_ON:
                Beep_On();
                Delay_a(100);          /* 响 100ms，毫秒数可自定义 */
                Beep_Off();
                beep_state = BEEP_STATE_OFF;
                break;

            case BEEP_STATE_OFF:
                Delay_a(100);          /* 停 100ms，毫秒数可自定义 */
                beep_state = BEEP_STATE_ON;
                break;

            default:
                beep_state = BEEP_STATE_ON;
                break;
        }
    }
}
