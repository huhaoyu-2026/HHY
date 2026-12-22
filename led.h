#ifndef __LED_H
#define __LED_H

#include "stm32f10x.h"

/* 野火指南者板载 RGB LED，低电平点亮：
 *   红 = PB5，绿 = PB0，蓝 = PB1
 * 板上没有独立黄灯，黄灯用“红 + 绿 同时点亮”混色呈现。
 */
#define LED_GPIO_PORT   GPIOB
#define LED_GPIO_CLK    RCC_APB2Periph_GPIOB
#define LED_R_PIN       GPIO_Pin_5
#define LED_G_PIN       GPIO_Pin_0
#define LED_B_PIN       GPIO_Pin_1

/* 颜色掩码：bit0 红、bit1 绿、bit2 蓝 */
#define LED_COL_NONE    0x00U
#define LED_COL_RED     0x01U
#define LED_COL_GREEN   0x02U
#define LED_COL_BLUE    0x04U
#define LED_COL_RG      0x03U
#define LED_COL_RB      0x05U
#define LED_COL_GB      0x06U
#define LED_COL_RGB     0x07U
#define LED_COL_YELLOW  LED_COL_RG      /* 红+绿 = 黄 */

/* 红绿灯自动循环时长（毫秒） */
#define LED_RED_MS      5000U
#define LED_GREEN_MS    5000U
#define LED_YELLOW_MS   2000U

/* 工作模式 */
typedef enum
{
    LED_MODE_AUTO = 0,      /* 自动红绿灯：红 5s -> 绿 5s -> 黄 2s */
    LED_MODE_MANUAL,        /* 手动颜色：串口 1 红灯常亮 / K1 循环七彩 */
    LED_MODE_OFF            /* 全灭：串口 2 */
} Led_Mode_t;

/* 初始化三色 LED 引脚，默认全灭，进入自动红绿灯模式 */
void Led_Init(void);

/* LED 任务：所有点灯动作只在这一个任务里做，天然避免多任务抢 GPIO */
void Led_Task(void *argument);

/* 串口命令用：'0' 自动、'2' 全灭、'1' 红灯常亮 */
void Led_SetMode(Led_Mode_t mode);
void Led_SetManual(uint8_t color_mask);

/* K1 用：红 -> 绿 -> 蓝 -> 红绿 -> 红蓝 -> 绿蓝 -> 红绿蓝 循环 */
void Led_NextColor(void);

/* 读取当前模式 */
Led_Mode_t Led_GetMode(void);

#endif /* __LED_H */
