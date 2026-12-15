#ifndef __DELAY_H
#define __DELAY_H

#include "stm32f10x.h"

/* 可注册的 1ms 滴答回调数量上限（蜂鸣器、红绿灯等模块各自注册） */
#define DELAY_TICK_CB_MAX   4U

typedef void (*Delay_TickCallback_t)(void);

/* 初始化滴答定时器（1ms 中断一次），会清空已注册的回调 */
void Delay_Init(void);

/* 毫秒级延时（阻塞）：Delay_a(100) 代表延时 100 毫秒 */
void Delay_a(uint32_t ms);

/* 获取当前毫秒滴答计数（上电以来），可用于非阻塞定时 */
uint32_t Delay_GetTick(void);

/* 注册 1ms 回调，返回 1 表示成功，0 表示槽位已满 */
uint8_t Delay_AddTickCallback(Delay_TickCallback_t cb);

#endif /* __DELAY_H */