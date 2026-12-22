#ifndef __KEY_H
#define __KEY_H

#include "stm32f10x.h"

/* 野火指南者按键：上拉输入，按下为低电平
 *   KEY1 = PA0（切换 LED 颜色）
 *   KEY2 = PC13（开关蜂鸣器 SOS）
 */
#define KEY_GPIO_CLK    RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOC
#define KEY1_PORT       GPIOA
#define KEY1_PIN        GPIO_Pin_0
#define KEY2_PORT       GPIOC
#define KEY2_PIN        GPIO_Pin_13

/* 扫描周期与消抖：每 20ms 采一次，连续 3 次一致才认账 */
#define KEY_SCAN_MS     20U
#define KEY_DEBOUNCE_N  3U

/* 初始化按键引脚为上拉输入 */
void Key_Init(void);

/* 按键任务：20ms 轮询，按下就分别通知 LED / 蜂鸣器 */
void Key_Task(void *argument);

#endif /* __KEY_H */
