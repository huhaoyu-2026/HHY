#ifndef __BEEP_H
#define __BEEP_H

#include "stm32f10x.h"

/* 蜂鸣器引脚：原理图网络标号 BEEP PA8，高电平鸣响 */
#define BEEP_PIN        GPIO_Pin_8
#define BEEP_PORT       GPIOA

#define BEEP_ON         GPIO_SetBits(BEEP_PORT, BEEP_PIN)
#define BEEP_OFF        GPIO_ResetBits(BEEP_PORT, BEEP_PIN)

/* 初始化蜂鸣器引脚 */
void Beep_Init(void);

/* 蜂鸣器开 / 关 */
void Beep_On(void);
void Beep_Off(void);

#endif /* __BEEP_H */
