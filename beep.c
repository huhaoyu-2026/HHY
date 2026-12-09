#include "beep.h"

/* 初始化蜂鸣器引脚：PA8 推挽输出，高电平鸣响 */
void Beep_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = BEEP_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(BEEP_PORT, &GPIO_InitStructure);

    BEEP_OFF;   /* 默认关闭蜂鸣器 */
}

/* 打开蜂鸣器 */
void Beep_On(void)
{
    BEEP_ON;
}

/* 关闭蜂鸣器 */
void Beep_Off(void)
{
    BEEP_OFF;
}
