#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

/* FreeRTOS V10.4.6 + STM32F103VET6（72MHz）+ Keil MDK（RVDS/ARM_CM3 移植层）
 * 时基：SysTick 1ms，SysTick_Handler / PendSV_Handler / SVC_Handler
 * 由 port.c 接管（文件末尾用宏把函数名映射到启动文件里的向量名）。
 */

#define configUSE_PREEMPTION                    1
#define configUSE_IDLE_HOOK                     0
#define configUSE_TICK_HOOK                     0
#define configCPU_CLOCK_HZ                      ((unsigned long)72000000)
#define configTICK_RATE_HZ                      ((TickType_t)1000)
#define configMAX_PRIORITIES                    (7)
#define configMINIMAL_STACK_SIZE                ((unsigned short)128)
#define configTOTAL_HEAP_SIZE                   ((size_t)(12 * 1024))
#define configMAX_TASK_NAME_LEN                 (16)
#define configUSE_16_BIT_TICKS                  0
#define configIDLE_SHOULD_YIELD                 1

/* 互斥量、计数信号量、队列 */
#define configUSE_MUTEXES                       1
#define configUSE_RECURSIVE_MUTEXES             0
#define configUSE_COUNTING_SEMAPHORES           1
#define configQUEUE_REGISTRY_SIZE               0
#define configUSE_QUEUE_SETS                    0

/* 调度策略 */
#define configUSE_TIME_SLICING                  1
#define configUSE_NEWLIB_REENTRANT              0
#define configENABLE_BACKWARD_COMPATIBILITY     0

/* 调试辅助：栈溢出检查会让工程多占用几十字节，保留便于排查 */
#define configCHECK_FOR_STACK_OVERFLOW          2
#define configUSE_TRACE_FACILITY                0
#define configUSE_STATS_FORMATTING_FUNCTIONS    0
#define configUSE_MALLOC_FAILED_HOOK            1

/* 软件定时器（本工程不用，但保留配置） */
#define configUSE_TIMERS                        1
#define configTIMER_TASK_PRIORITY               (2)
#define configTIMER_QUEUE_LENGTH                (4)
#define configTIMER_TASK_STACK_DEPTH            (128)

/* ---------- 中断优先级 ----------
 * STM32F103 只有 4 位优先级，main() 里必须先
 * NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4) 全部当抢占优先级用。
 * 凡是调用 FreeRTOS 的 xxxFromISR 的中断，抢占优先级数值必须 >= 5。
 */
#define configPRIO_BITS                         4
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY 15
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5
#define configKERNEL_INTERRUPT_PRIORITY \
        (configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY \
        (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))

/* ---------- API 裁剪 ---------- */
#define INCLUDE_vTaskPrioritySet                1
#define INCLUDE_uxTaskPriorityGet               1
#define INCLUDE_vTaskDelete                     1
#define INCLUDE_vTaskSuspend                    1
#define INCLUDE_xTaskDelayUntil                 1
#define INCLUDE_vTaskDelay                      1
#define INCLUDE_xTaskGetSchedulerState          1
#define INCLUDE_xTaskGetCurrentTaskHandle       1
#define INCLUDE_uxTaskGetStackHighWaterMark     1

/* 断言：出错就死在原地，方便调试器看调用栈 */
#define configASSERT(x)                          \
    if ((x) == 0)                                \
    {                                            \
        taskDISABLE_INTERRUPTS();                \
        for (;;)                                 \
        {                                        \
        }                                        \
    }

/* ---------- 中断向量交给 FreeRTOS 移植层 ---------- */
#define vPortSVCHandler                         SVC_Handler
#define xPortPendSVHandler                      PendSV_Handler
#define xPortSysTickHandler                     SysTick_Handler

#endif /* FREERTOS_CONFIG_H */
