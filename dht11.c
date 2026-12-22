#include "dht11.h"
#include "delay.h"
#include "usart.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>

/* ============ DHT11 单总线时序（手册） ============
 * 1. 主机拉低 ≥18ms，然后释放总线（上拉电阻拉高 20~40us）
 * 2. 从机应答：低 80us + 高 80us
 * 3. 连续 40 bit，每 bit：低 50us + 高电平
 *      高 26~28us -> 数据 0
 *      高 70us    -> 数据 1
 * 4. 40 bit = 湿度整数、湿度小数、温度整数、温度小数、校验和
 *    校验和 = 前 4 字节之和的低 8 位
 *
 * FreeRTOS 下的关键点：
 *   40 bit 的读取总共约 4~5ms，全部在 taskENTER_CRITICAL() 里完成，
 *   期间屏蔽 SysTick，避免系统节拍抢占把这几个 us 的时序拉长读错。
 * ================================================= */

#define DHT11_START_LOW_MS      20U     /* 起始低电平，手册要求 ≥18ms */
#define DHT11_RELEASE_US        30U     /* 释放总线后的等待 */
#define DHT11_TIMEOUT_US        100U    /* 单个电平跳变超时（正常最长 80us） */
#define DHT11_SAMPLE_US         40U     /* 采样点：40us 时有 1、无 0 */

/* ---------- 引脚方向切换 ---------- */

static void DHT11_SetOutput(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.GPIO_Pin   = DHT11_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(DHT11_PORT, &GPIO_InitStructure);
}

static void DHT11_SetInput(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.GPIO_Pin  = DHT11_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;   /* 上拉输入，释放总线即为高 */
    GPIO_Init(DHT11_PORT, &GPIO_InitStructure);
}

static uint8_t DHT11_Level(void)
{
    return (uint8_t)GPIO_ReadInputDataBit(DHT11_PORT, DHT11_PIN);
}

/**
  * @brief  等待总线到达指定电平
  * @retval 1 = 等到，0 = 超时
  */
static uint8_t DHT11_WaitLevel(uint8_t level, uint16_t timeout_us)
{
    while (DHT11_Level() != level)
    {
        if (timeout_us == 0U)
        {
            return 0U;
        }

        timeout_us--;
        Delay_us(1U);
    }

    return 1U;
}

/**
  * @brief  读应答 + 40 bit 数据（必须在临界区内调用）
  */
static DHT11_Status_t DHT11_ReadFrame(uint8_t *buf)
{
    uint8_t i;
    uint8_t j;

    /* 应答低 80us */
    if (DHT11_WaitLevel(0U, DHT11_TIMEOUT_US) == 0U)
    {
        return DHT11_ERR_NO_RESPONSE;
    }

    /* 应答高 80us */
    if (DHT11_WaitLevel(1U, DHT11_TIMEOUT_US) == 0U)
    {
        return DHT11_ERR_NO_RESPONSE;
    }

    /* 第一个 bit 的 50us 低电平 */
    if (DHT11_WaitLevel(0U, DHT11_TIMEOUT_US) == 0U)
    {
        return DHT11_ERR_NO_RESPONSE;
    }

    /* 连续读 40 bit：低电平结束 -> 等 40us 采样 -> 等低电平回来 */
    for (i = 0U; i < 5U; i++)
    {
        for (j = 0U; j < 8U; j++)
        {
            if (DHT11_WaitLevel(1U, DHT11_TIMEOUT_US) == 0U)
            {
                return DHT11_ERR_TIMEOUT;
            }

            Delay_us(DHT11_SAMPLE_US);

            buf[i] <<= 1;

            if (DHT11_Level() != 0U)        /* 40us 后仍为高 -> 1 */
            {
                buf[i] |= 1U;
            }

            if (DHT11_WaitLevel(0U, DHT11_TIMEOUT_US) == 0U)
            {
                return DHT11_ERR_TIMEOUT;
            }
        }
    }

    return DHT11_OK;
}

/**
  * @brief  初始化：打开时钟，数据脚设为上拉输入（总线空闲高电平）
  */
void DHT11_Init(void)
{
    RCC_APB2PeriphClockCmd(DHT11_GPIO_CLK, ENABLE);

    DHT11_SetInput();

    /* 上电稳定：DHT11 要求通电后至少 1s 才能读取 */
    Delay_a(DHT11_POWERUP_MS);
}

/**
  * @brief  读取一次温湿度
  * @param  data：读取结果
  * @retval DHT11_OK 或具体错误码
  * @note   起始信号的 20ms 用 Delay_a（有调度器时是 vTaskDelay，会让出 CPU）；
  *         40 bit 的 4~5ms 在临界区里跑，保证 μs 级时序不被打断。
  */
DHT11_Status_t DHT11_Read(DHT11_Data_t *data)
{
    uint8_t        buf[5] = {0U, 0U, 0U, 0U, 0U};
    uint8_t        checksum;
    DHT11_Status_t status;

    if (data == 0)
    {
        return DHT11_ERR_TIMEOUT;
    }

    /* 1. 主机起始信号：拉低 ≥18ms（这一步允许被调度，不影响从机） */
    DHT11_SetOutput();
    GPIO_ResetBits(DHT11_PORT, DHT11_PIN);
    Delay_a(DHT11_START_LOW_MS);

    /* 2. 释放总线，从这一刻开始时序敏感 */
    DHT11_SetInput();
    Delay_us(DHT11_RELEASE_US);

    taskENTER_CRITICAL();
    status = DHT11_ReadFrame(buf);
    taskEXIT_CRITICAL();

    if (status != DHT11_OK)
    {
        return status;
    }

    /* 3. 校验：前 4 字节之和的低 8 位 */
    checksum = (uint8_t)(buf[0] + buf[1] + buf[2] + buf[3]);

    if (checksum != buf[4])
    {
        return DHT11_ERR_CHECKSUM;
    }

    data->humidity        = buf[0];
    data->humidity_dec    = buf[1];
    data->temperature     = buf[2];
    data->temperature_dec = buf[3];

    return DHT11_OK;
}

/**
  * @brief  状态码转文字
  */
const char *DHT11_StatusString(DHT11_Status_t status)
{
    switch (status)
    {
        case DHT11_OK:
            return "OK";

        case DHT11_ERR_NO_RESPONSE:
            return "no response";

        case DHT11_ERR_TIMEOUT:
            return "timeout";

        case DHT11_ERR_CHECKSUM:
            return "checksum error";

        default:
            return "unknown";
    }
}

/**
  * @brief  温湿度任务：每 2s 采一次，格式化后经 USART1 发给电脑
  * @note   用 vTaskDelay 形成固定周期，期间 CPU 归其它任务，
  *         不需要任何定时器外设。
  */
void DHT11_Task(void *argument)
{
    DHT11_Data_t   dht;
    DHT11_Status_t status;
    char           line[64];

    (void)argument;

    for (;;)
    {
        status = DHT11_Read(&dht);

        if (status == DHT11_OK)
        {
            if ((dht.humidity_dec == 0U) && (dht.temperature_dec == 0U))
            {
                sprintf(line, "Temp:%dC Humi:%d%%\r\n",
                        (int)dht.temperature, (int)dht.humidity);
            }
            else
            {
                sprintf(line, "Temp:%d.%dC Humi:%d.%d%%\r\n",
                        (int)dht.temperature, (int)dht.temperature_dec,
                        (int)dht.humidity, (int)dht.humidity_dec);
            }
        }
        else
        {
            sprintf(line, "DHT11 read fail: %s\r\n", DHT11_StatusString(status));
        }

        USART1_SendString(line);

        vTaskDelay(pdMS_TO_TICKS(DHT11_SAMPLE_MS));
    }
}
