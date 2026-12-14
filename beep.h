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

/* 阻塞式点 / 划，便于单独调试（依赖 Delay_a） */
void Beep_Dot(uint16_t unit_ms);
void Beep_Dash(uint16_t unit_ms);

/* ---------------- 中断驱动的 SOS（主用） ---------------- */

/* 启动 SOS：调用后立即返回，节奏由 SysTick 1ms 中断推进 */
void Beep_SosStart(uint16_t unit_ms);

/* 停止 SOS 并关闭蜂鸣器 */
void Beep_SosStop(void);

/* 查询是否正在播放：1 = 播放中 */
uint8_t Beep_SosIsRunning(void);

/* 1ms 节拍处理：必须在 SysTick_Handler 中每 1ms 调用一次 */
void Beep_SosTick(void);

#endif /* __BEEP_H */