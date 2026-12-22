/*==============================================================================
 * dwt.h —— 补 DWT 内核周期计数器定义
 *
 * 说明：本工程用的 CMSIS core_cm3.h 是较早版本，里面没有 DWT 寄存器定义，
 *       而 main.c / delay.c / lcd.c / mpu.c 的微秒延时都要用 DWT->CYCCNT。
 *       这里只补用到的两个寄存器，不动官方库文件。
 *============================================================================*/
#ifndef __DWT_H
#define __DWT_H

#include "stm32f10x.h"

/* DWT 寄存器组（只放用到的 CTRL 和 CYCCNT，地址与手册一致） */
typedef struct
{
    volatile uint32_t CTRL;      /* 0xE0001000 */
    volatile uint32_t CYCCNT;    /* 0xE0001004 */
} Dwt_Type;

#define DWT_BASE_ADDR               0xE0001000UL
#define DWT                         ((Dwt_Type *)DWT_BASE_ADDR)
#define DWT_CTRL_CYCCNTENA_Msk      (1UL << 0)

#endif
