#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "delay.h"
#include "usart.h"
#include "led.h"
#include "key.h"
#include "beep.h"
#include "dht11.h"

/* ============ 任务参数（栈单位是 word，1 word = 4 字节） ============ */
#define LED_TASK_PRIO       3U
#define LED_TASK_STACK      192U

#define KEY_TASK_PRIO       4U      /* 按键要跟手，给最高优先级 */
#define KEY_TASK_STACK      128U

#define BEEP_TASK_PRIO      2U
#define BEEP_TASK_STACK     128U

#define DHT11_TASK_PRIO     2U
#define DHT11_TASK_STACK    256U

#define USART_TASK_PRIO     3U
#define USART_TASK_STACK    256U

/**
  * @brief  主函数：初始化外设 -> 创建 5 个任务 -> 启动调度器
  * @note   全部不用定时器，等待全靠 vTaskDelay / 任务通知：
  *           1. LED   —— 红绿灯自动循环（红5s/绿5s/黄2s）+ 手动颜色
  *           2. KEY   —— 20ms 轮询，K1 换色、K2 开关 SOS
  *           3. BEEP  —— SOS 打拍子（vTaskDelay，不占中断）
  *           4. DHT11 —— 每 2s 采一次，串口打印 Temp/Humi
  *           5. USART —— 等信号量收命令：1/2/0/b
  */
int main(void)
{
    /* 1. 中断优先级分组：4 位全给抢占优先级，FreeRTOS 临界区才能正常工作 */
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);

    /* 2. 外设初始化（调度器还没起来，Delay_a 走 DWT 忙等） */
    Delay_Init();                       /* DWT：给 DHT11 提供 μs 级延时 */
    USART1_Init(USART1_BAUD_RATE);      /* PA9/PA10，115200 8N1，RX 中断 + 信号量 */
    Led_Init();                         /* PB5/PB0/PB1 三色 LED */
    Key_Init();                         /* PA0 / PC13 */
    Beep_Init();                        /* PA8 */
    DHT11_Init();                       /* PB8，内部等 1s 稳定 */

    /* 3. 开机横幅 */
    USART1_SendString("\r\nreset\r\n");
    USART1_SendString("---- FreeRTOS on STM32F103 (5 tasks, no timer) ----\r\n");
    USART1_SendString("Baud 115200 8-N-1. DHT11 every 2s, traffic 5s/5s/2s.\r\n");
    USART1_SendString("1: RED  2: ALL OFF  0: AUTO  b: BEEP SOS\r\n");
    USART1_SendString("KEY1: next LED color   KEY2: BEEP SOS on/off\r\n");

    /* 4. 创建任务 */
    xTaskCreate(Led_Task,    "LED",   LED_TASK_STACK,   NULL, LED_TASK_PRIO,   NULL);
    xTaskCreate(Key_Task,    "KEY",   KEY_TASK_STACK,   NULL, KEY_TASK_PRIO,   NULL);
    xTaskCreate(Beep_Task,   "BEEP",  BEEP_TASK_STACK,  NULL, BEEP_TASK_PRIO,  NULL);
    xTaskCreate(DHT11_Task,  "DHT11", DHT11_TASK_STACK, NULL, DHT11_TASK_PRIO, NULL);
    xTaskCreate(USART1_Task, "USART", USART_TASK_STACK, NULL, USART_TASK_PRIO, NULL);

    /* 5. 启动调度器，正常情况下不会返回 */
    vTaskStartScheduler();

    /* 走到这里说明堆不够用（configTOTAL_HEAP_SIZE 偏小） */
    while (1)
    {
    }
}

/**
  * @brief  栈溢出钩子（configCHECK_FOR_STACK_OVERFLOW = 2 时必须实现）
  * @note   停在这里方便用调试器看是哪个任务栈不够，加大对应的 xxx_TASK_STACK
  */
void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    (void)pcTaskName;

    taskDISABLE_INTERRUPTS();

    while (1)
    {
    }
}

/**
  * @brief  堆分配失败钩子（configUSE_MALLOC_FAILED_HOOK = 1 时必须实现）
  */
void vApplicationMallocFailedHook(void)
{
    taskDISABLE_INTERRUPTS();

    while (1)
    {
    }
}