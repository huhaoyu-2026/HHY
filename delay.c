#include "delay.h"
#include "dwt.h"
#include "FreeRTOS.h"
#include "task.h"

/**
  * @brief  打开 DWT 周期计数器
  * @note   Cortex-M3 内核自带，不占用任何定时器；FreeRTOS 的 SysTick
  *         专用于任务调度，二者互不影响。
  */
void Delay_Init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

/**
  * @brief  微秒级忙等延时（DWT 硬件计数，不会被 1ms 节拍影响）
  */
void Delay_us(uint32_t us)
{
    uint32_t start  = DWT->CYCCNT;
    uint32_t cycles = us * (SystemCoreClock / 1000000U);

    while ((DWT->CYCCNT - start) < cycles)
    {
    }
}

/**
  * @brief  毫秒级延时
  * @note   有调度器就用 vTaskDelay（会让出 CPU，低优先级任务也能跑）；
  *         没有调度器（main 初始化阶段）就用 DWT 忙等。
  */
void Delay_a(uint32_t ms)
{
    uint32_t chunk;
    uint32_t start;
    uint32_t cycles;

    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        vTaskDelay(pdMS_TO_TICKS(ms));
        return;
    }

    /* 未启动调度器：分段忙等，避免 ms * 72000 溢出 32 位 */
    while (ms > 0U)
    {
        chunk  = (ms > 100U) ? 100U : ms;
        ms    -= chunk;

        start  = DWT->CYCCNT;
        cycles = chunk * (SystemCoreClock / 1000U);

        while ((DWT->CYCCNT - start) < cycles)
        {
        }
    }
}
