#include "stm32f10x.h"
#include <stdio.h>
#include "delay.h"
#include "usart.h"
#include "dht11.h"

/* 采样周期：DHT11 采样率 ≤1Hz（手册要求两次读取间隔 ≥1s），这里取 2s */
#define DHT11_SAMPLE_MS     2000U

/**
  * @brief  主函数：DHT11 温湿度 -> USART1 -> 电脑
  * @note   1. Delay_Init()：SysTick 1ms 做采样节拍，同时打开 DWT 供 Delay_us；
  *         2. DHT11_Init()：PB8 上拉输入，等 1s 让传感器稳定；
  *         3. 每 2s 读一次，按 "Temp:29C Humi:16%" 的格式发给电脑；
  *         4. 失败时打印错误原因，方便排查接线/上拉电阻。
  */
int main(void)
{
    DHT11_Data_t   dht;
    DHT11_Status_t status;
    uint32_t       last_ms;
    char           line[64];

    /* 1. 初始化时基、串口、传感器 */
    Delay_Init();
    USART1_Init(USART1_BAUD_RATE);
    DHT11_Init();               /* 内部已等待 1s 上电稳定 */

    /* 2. 开机横幅 */
    USART1_SendString("\r\nreset\r\n");
    USART1_SendString("---- DHT11 -> USART1 -> PC (SysTick + DWT timing) ----\r\n");
    USART1_SendString("Baud 115200 8-N-1. Sampling DHT11 every 2 seconds.\r\n");

    /* 3. 让第一次采样立即发生 */
    last_ms = Delay_GetTick() - DHT11_SAMPLE_MS;

    while (1)
    {
        if ((Delay_GetTick() - last_ms) >= DHT11_SAMPLE_MS)
        {
            last_ms += DHT11_SAMPLE_MS;     /* 固定节拍，不随读取耗时漂移 */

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
        }

        /* 此处空闲，可加入按键、LED 等其它任务，不影响 2s 采样节拍 */
    }
}