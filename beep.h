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
#define BEEP_SOS_UNIT_MS    150

/* 初始化蜂鸣器引脚 */
void Beep_Init(void);

/* 蜂鸣器开 / 关 */
void Beep_On(void);
void Beep_Off(void);

/* 点信号 “.”：响 unit_ms，停 unit_ms */
void Beep_Dot(uint16_t unit_ms);

/* 划信号 “-”：响 3*unit_ms，停 unit_ms */
void Beep_Dash(uint16_t unit_ms);

/* 完整 SOS（... --- ...）一次，尾随 7 单位的组间隔
 * 注意：该函数为阻塞式，整组共 34 个单位时长（150ms 节拍约 5.1 秒） */
void Beep_Sos(uint16_t unit_ms);

#endif /* __BEEP_H */