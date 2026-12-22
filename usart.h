#ifndef __USART_H
#define __USART_H

#include "stm32f10x.h"
#include <stdio.h>

/* 野火指南者：USART1 接板载 CH340 转 USB，可直接和电脑串口助手通信
 * TX = PA9，RX = PA10
 * 默认参数：115200 8N1，无流控                              */
#define USART1_BAUD_RATE    115200U

#define USART1_TX_PIN       GPIO_Pin_9
#define USART1_RX_PIN       GPIO_Pin_10
#define USART1_GPIO_PORT    GPIOA
#define USART1_GPIO_CLK     RCC_APB2Periph_GPIOA
#define USART1_CLK          RCC_APB2Periph_USART1

/* 接收环形缓冲区大小，必须是 2 的幂或至少能被整除使用 */
#define USART1_RX_BUF_SIZE  256U

/* 初始化 USART1：baud 为波特率，常用 115200 */
void USART1_Init(uint32_t baud);

/* 发送一个字节（阻塞等待发送寄存器空） */
void USART1_SendByte(uint8_t byte);

/* 发送字符串（以 '\0' 结尾） */
void USART1_SendString(const char *str);

/* 发送指定长度的数据 */
void USART1_SendBuffer(const uint8_t *buf, uint16_t len);

/* 非阻塞读取一个字节：返回 1 表示读到，0 表示缓冲区空 */
uint8_t USART1_ReadByte(uint8_t *byte);

/* 当前缓冲区中可读的字节数 */
uint16_t USART1_ReadAvailable(void);

/* 清空接收缓冲区 */
void USART1_ClearRxBuffer(void);

/* ---------------- FreeRTOS 任务化收数据 ----------------
 * 中断只做“收字节 + 给二值信号量”，任务被信号量唤醒后处理命令：
 *   '1' -> 红灯常亮      '2' -> 全部熄灭      '0' -> 恢复自动红绿灯
 * 其它字符原样回显。
 * ------------------------------------------------------ */
void USART1_Task(void *argument);

#endif /* __USART_H */
