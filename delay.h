#ifndef __DELAY_H
#define __DELAY_H

#include "stm32f10x.h"

/* 初始化滴答定时器（1ms 中断一次） */
void Delay_Init(void);

/* 毫秒级延时：Delay_a(100) 代表延时 100 毫秒，毫秒数可自定义 */
void Delay_a(uint32_t ms);

/* 获取当前毫秒滴答计数 */
uint32_t Delay_GetTick(void);

#endif /* __DELAY_H */
