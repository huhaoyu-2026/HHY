#include "stm32f10x.h"
#include "usart.h"

/**
  * @brief  主函数：USART1 与电脑收发数据
  * @note   1. USART1：PA9(TX) / PA10(RX)，115200 8N1，接板载 CH340；
  *         2. 上电或按板上 RESET 键后，程序重新执行，先向电脑发送 "reset"；
  *         3. 电脑发来的数据由 RXNE 中断收进环形缓冲区，
  *            主循环取出来原样回发（回显），实现收发双向通信。
  */
int main(void)
{
    uint8_t data;

    /* 1. 串口初始化：115200 8N1，打开接收中断 */
    USART1_Init(USART1_BAUD_RATE);

    /* 2. 复位（上电 / 按 RESET 键）后向电脑发送 reset */
    USART1_SendString("reset\r\n");

    /* 3. 开机提示，方便确认串口通路正常 */
    USART1_SendString("USART1 ready @115200 8N1\r\n");

    while (1)
    {
        /* 4. 取出缓冲区中的所有数据并回发给电脑 */
        while (USART1_ReadByte(&data) != 0U)
        {
            USART1_SendByte(data);

            /* 串口助手点“发送”通常带 \r\n，这里把换行补齐便于观察 */
            if (data == '\r')
            {
                USART1_SendString("\n");
            }
        }

        /* 此处为空闲时间，可继续加入 SOS 蜂鸣器、按键等其它任务 */
    }
}