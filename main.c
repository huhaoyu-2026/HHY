#include "stm32f10x.h"
#include "delay.h"
#include "usart.h"
#include "traffic.h"

/**
  * @brief  主函数：SysTick 定时的红绿灯 + 串口命令控制
  * @note   1. Delay_Init() 配置 SysTick 1ms 中断，作为红绿灯的精准时基；
  *         2. Traffic_Update() 非阻塞，按 Delay_GetTick() 判断相位；
  *         3. 串口命令（115200 8N1）：
  *              '1' -> 红灯亮（停止自动循环）
  *              '2' -> 全部熄灭
  *              '0' -> 恢复自动循环（红 5s -> 绿 5s -> 黄 2s）
  */
int main(void)
{
    uint8_t data;

    /* 1. 时基、红绿灯、串口初始化 */
    Delay_Init();           /* SysTick：1ms 一次，精准计时基准 */
    Traffic_Init();         /* PB5 红 / PB0 绿，初始全灭，进入自动循环 */
    USART1_Init(USART1_BAUD_RATE);

    /* 2. 复位/上电提示 */
    USART1_SendString("reset\r\n");
    USART1_SendString("traffic light ready @115200 8N1\r\n");
    USART1_SendString("1: RED on   2: all off   0: auto cycle\r\n");

    while (1)
    {
        /* 3. 红绿灯相位刷新：非阻塞，不会拖慢串口响应 */
        Traffic_Update();

        /* 4. 处理串口命令 */
        while (USART1_ReadByte(&data) != 0U)
        {
            switch (data)
            {
                case '1':
                    Traffic_SetMode(TRAFFIC_MODE_RED);
                    USART1_SendString("OK: RED ON\r\n");
                    break;

                case '2':
                    Traffic_SetMode(TRAFFIC_MODE_OFF);
                    USART1_SendString("OK: ALL OFF\r\n");
                    break;

                case '0':
                    Traffic_SetMode(TRAFFIC_MODE_AUTO);
                    USART1_SendString("OK: AUTO CYCLE\r\n");
                    break;

                default:
                    /* 其它字符忽略 */
                    break;
            }
        }
    }
}