#ifndef __DELAY_H
#define __DELAY_H

#include "stm32f10x.h"

/* 时基说明（FreeRTOS 版）：
 *   - 毫秒级延时交给 vTaskDelay()，节拍来自 FreeRTOS 的 SysTick（1ms）；
 *   - 本模块只保留 DWT 周期计数器提供的微秒级延时，
 *     供 DHT11 这类单总线器件使用，不占用任何定时器外设。
 */

/* 打开 DWT 周期计数器（必须在第一次 Delay_us 之前调用一次） */
void Delay_Init(void);

/* 微秒级延时（阻塞，DWT->CYCCNT 计数，72MHz 下精度约 14ns） */
void Delay_us(uint32_t us);

/* 毫秒级延时：
 *   调度器已启动 -> vTaskDelay()，让出 CPU，不做无谓的忙等；
 *   调度器未启动（main 里初始化阶段）-> 用 DWT 忙等，保证可用。
 */
void Delay_a(uint32_t ms);

#endif /* __DELAY_H */
