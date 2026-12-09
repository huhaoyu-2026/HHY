#include "beep.h"
#include "delay.h"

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

/* 点信号 “.”：响 1 单位，停 1 单位 */
void Beep_Dot(uint16_t unit_ms)
{
    Beep_On();
    Delay_a(unit_ms);
    Beep_Off();
    Delay_a(unit_ms);      /* 元素之间的 1 单位间隔 */
}

/* 划信号 “-”：响 3 单位，停 1 单位 */
void Beep_Dash(uint16_t unit_ms)
{
    Beep_On();
    Delay_a((uint32_t)unit_ms * 3U);
    Beep_Off();
    Delay_a(unit_ms);      /* 元素之间的 1 单位间隔 */
}

/* 完整 SOS：... --- ...
 * 时序：字母内元素间隔 1 单位（已含在 Dot/Dash 尾部）
 *       字母间隔 3 单位 -> 再补 2 单位
 *       组间隔   7 单位 -> 再补 6 单位                        */
void Beep_Sos(uint16_t unit_ms)
{
    uint8_t i;

    /* S：三短 */
    for (i = 0; i < 3; i++)
    {
        Beep_Dot(unit_ms);
    }
    Delay_a((uint32_t)unit_ms * 2U);   /* 补齐字母间隔 3 单位 */

    /* O：三长 */
    for (i = 0; i < 3; i++)
    {
        Beep_Dash(unit_ms);
    }
    Delay_a((uint32_t)unit_ms * 2U);   /* 补齐字母间隔 3 单位 */

    /* S：三短 */
    for (i = 0; i < 3; i++)
    {
        Beep_Dot(unit_ms);
    }
    Delay_a((uint32_t)unit_ms * 6U);   /* 补齐组间隔 7 单位 */
}