#ifndef __TRAFFIC_H
#define __TRAFFIC_H

#include "stm32f10x.h"

/* 野火指南者板载 RGB LED：红 = PB5，绿 = PB0，低电平点亮。
 * 板上没有独立黄灯，黄灯用“红 + 绿 同时点亮”的混色呈现。
 * 若你外接的是独立红黄绿灯模块，改下面三个宏即可。                */
#define TRAFFIC_GPIO_PORT   GPIOB
#define TRAFFIC_GPIO_CLK    RCC_APB2Periph_GPIOB
#define TRAFFIC_RED_PIN     GPIO_Pin_5
#define TRAFFIC_GREEN_PIN   GPIO_Pin_0

/* 各相位时长（毫秒），由 SysTick 1ms 计时，按需修改 */
#define TRAFFIC_RED_MS      5000U
#define TRAFFIC_GREEN_MS    5000U
#define TRAFFIC_YELLOW_MS   2000U
#define TRAFFIC_CYCLE_MS    (TRAFFIC_RED_MS + TRAFFIC_GREEN_MS + TRAFFIC_YELLOW_MS)

/* 工作模式 */
typedef enum
{
    TRAFFIC_MODE_AUTO = 0,   /* 自动循环：红 -> 绿 -> 黄 */
    TRAFFIC_MODE_RED,        /* 红灯常亮（串口发 1） */
    TRAFFIC_MODE_OFF         /* 全部熄灭（串口发 2） */
} Traffic_Mode_t;

/* 初始化 LED 引脚，默认进入自动循环 */
void Traffic_Init(void);

/* 切换模式；切回 AUTO 时从红灯重新开始计时 */
void Traffic_SetMode(Traffic_Mode_t mode);

/* 读取当前模式 */
Traffic_Mode_t Traffic_GetMode(void);

/* 主循环反复调用：非阻塞，内部按 SysTick 计数判断相位切换 */
void Traffic_Update(void);

/* 自动模式下当前相位剩余毫秒数（非自动模式返回 0） */
uint32_t Traffic_GetPhaseRemainMs(void);

#endif /* __TRAFFIC_H */