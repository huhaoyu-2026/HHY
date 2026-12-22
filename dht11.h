#ifndef __DHT11_H
#define __DHT11_H

#include "stm32f10x.h"

/* ================= 接线（按你的照片） =================
 * DHT11 引脚：1 VCC  2 DATA  3 NC  4 GND（从上到下 / 从网格面看）
 *   VCC  -> 5V（DHT11 支持 3.3~5.5V，5V 更稳）
 *   DATA -> PB8（I2S/SPI2 排针上的 B8），需要 4.7k~10k 上拉到 VCC
 *   GND  -> GND
 * 若你实际插的不是 PB8，只改下面三个宏即可，其它代码不用动。
 * ===================================================== */
#define DHT11_PORT          GPIOB
#define DHT11_PIN           GPIO_Pin_8
#define DHT11_GPIO_CLK      RCC_APB2Periph_GPIOB

/* 上电后首次读数前的稳定时间（ms），DHT11 手册要求 ≥1s */
#define DHT11_POWERUP_MS    1000U

/* 采样周期（ms）：DHT11 采样率上限 1Hz，这里取 2s，与之前的串口输出一致 */
#define DHT11_SAMPLE_MS     2000U

/* 返回状态 */
typedef enum
{
    DHT11_OK = 0,               /* 读取成功且校验通过 */
    DHT11_ERR_NO_RESPONSE,      /* 传感器没有应答（接线/上拉/供电问题） */
    DHT11_ERR_TIMEOUT,          /* 读取过程中超时（时序被打断） */
    DHT11_ERR_CHECKSUM          /* 校验和错误 */
} DHT11_Status_t;

/* 读到的数据（DHT11 小数位通常恒为 0） */
typedef struct
{
    uint8_t humidity;           /* 湿度整数部分 %RH */
    uint8_t humidity_dec;       /* 湿度小数部分 */
    uint8_t temperature;        /* 温度整数部分 ℃ */
    uint8_t temperature_dec;    /* 温度小数部分 */
} DHT11_Data_t;

/* 初始化数据引脚（输入上拉，总线空闲为高） */
void DHT11_Init(void);

/* 读一次温湿度：阻塞约 25ms（含 20ms 起始信号） */
DHT11_Status_t DHT11_Read(DHT11_Data_t *data);

/* 状态码转文字，方便串口打印 */
const char *DHT11_StatusString(DHT11_Status_t status);

/* ---------------- FreeRTOS 任务 ----------------
 * 每 DHT11_SAMPLE_MS 读一次，格式化后经 USART1 发到电脑：
 *   Temp:29C Humi:16%
 * ---------------------------------------------- */
void DHT11_Task(void *argument);

#endif /* __DHT11_H */
