#ifndef __BEEP_H
#define __BEEP_H

#include "stm32f10x.h"

/* 蜂鸣器引脚：原理图网络标号 BEEP PA8，高电平鸣响 */
#define BEEP_PIN        GPIO_Pin_8
#define BEEP_PORT       GPIOA

#define BEEP_ON         GPIO_SetBits(BEEP_PORT, BEEP_PIN)
#define BEEP_OFF        GPIO_ResetBits(BEEP_PORT, BEEP_PIN)

/* SOS 默认节拍：1 个单位 = 150ms
 * 点（.）= 1 单位响 + 1 单位停
 * 划（-）= 3 单位响 + 1 单位停
 * 字母间隔 = 3 单位停，组间隔 = 7 单位停          */
#define BEEP_SOS_UNIT_MS    150U

/* 初始化蜂鸣器引脚 */
void Beep_Init(void);

/* 蜂鸣器开 / 关 */
void Beep_On(void);
void Beep_Off(void);

/* 阻塞式点 / 划，便于单独调试 */
void Beep_Dot(uint16_t unit_ms);
void Beep_Dash(uint16_t unit_ms);

/* ---------------- FreeRTOS 任务化的 SOS ----------------
 * 任务里用 vTaskDelay 播放，不用定时器、不占用中断，
 * 一个元素最长 450ms，所以最坏 450ms 内响应“停”操作。
 * ------------------------------------------------------ */

/* 蜂鸣器任务：由 main 创建，内部无限循环播放 SOS */
void Beep_Task(void *argument);

/* 开关 SOS（K2 按键 / 串口命令调用），并唤醒任务 */
void Beep_SosToggle(void);

/* 查询 SOS 当前是否处于开启状态：1 = 开 */
uint8_t Beep_SosIsOn(void);

/* 直接指定开 / 关 */
void Beep_SosSet(uint8_t on);

#endif /* __BEEP_H */
