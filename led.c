#include "led.h"
#include "FreeRTOS.h"
#include "task.h"

/* K1 循环的 7 种颜色，顺序与之前的作业一致 */
static const uint8_t s_color_table[] =
{
    LED_COL_RED,
    LED_COL_GREEN,
    LED_COL_BLUE,
    LED_COL_RG,
    LED_COL_RB,
    LED_COL_GB,
    LED_COL_RGB
};

#define LED_COLOR_COUNT   (sizeof(s_color_table) / sizeof(s_color_table[0]))

/* 任务间共享状态：单字节读写天然原子，加 volatile 防止被优化掉 */
static TaskHandle_t       s_led_task = NULL;
static volatile uint8_t   s_mode     = (uint8_t)LED_MODE_AUTO;
static volatile uint8_t   s_color    = (uint8_t)LED_COL_RED;
static volatile uint8_t   s_color_idx = 0U;

/**
  * @brief  按颜色掩码输出三路电平（低电平点亮）
  */
static void Led_Output(uint8_t mask)
{
    if ((mask & 0x01U) != 0U)
    {
        GPIO_ResetBits(LED_GPIO_PORT, LED_R_PIN);
    }
    else
    {
        GPIO_SetBits(LED_GPIO_PORT, LED_R_PIN);
    }

    if ((mask & 0x02U) != 0U)
    {
        GPIO_ResetBits(LED_GPIO_PORT, LED_G_PIN);
    }
    else
    {
        GPIO_SetBits(LED_GPIO_PORT, LED_G_PIN);
    }

    if ((mask & 0x04U) != 0U)
    {
        GPIO_ResetBits(LED_GPIO_PORT, LED_B_PIN);
    }
    else
    {
        GPIO_SetBits(LED_GPIO_PORT, LED_B_PIN);
    }
}

/**
  * @brief  初始化三色 LED：推挽输出，初始全灭
  */
void Led_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(LED_GPIO_CLK, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = LED_R_PIN | LED_G_PIN | LED_B_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(LED_GPIO_PORT, &GPIO_InitStructure);

    /* 高电平 = 熄灭 */
    GPIO_SetBits(LED_GPIO_PORT, LED_R_PIN | LED_G_PIN | LED_B_PIN);
}

/**
  * @brief  等待通知，返回 1 表示收到通知（模式可能已变），0 表示超时
  * @param  ms：超时毫秒；传 0xFFFFFFFF 表示一直等
  */
static uint8_t Led_WaitNotify(uint32_t ms)
{
    TickType_t ticks;

    ticks = (ms == 0xFFFFFFFFUL) ? portMAX_DELAY : pdMS_TO_TICKS(ms);

    return (xTaskNotifyWait(0U, 0xFFFFFFFFUL, NULL, ticks) == pdTRUE) ? 1U : 0U;
}

/**
  * @brief  LED 任务
  * @note   1. AUTO：红 5s -> 绿 5s -> 黄 2s，用 vTaskDelay 等超时推进；
  *         2. 任何时刻收到通知（串口命令 / K1）立即打断，重新判断模式；
  *         3. 点 GPIO 只在本任务里做，不需要互斥量。
  */
void Led_Task(void *argument)
{
    (void)argument;

    s_led_task = xTaskGetCurrentTaskHandle();

    for (;;)
    {
        switch ((Led_Mode_t)s_mode)
        {
            case LED_MODE_AUTO:
                Led_Output(LED_COL_RED);
                if (Led_WaitNotify(LED_RED_MS) != 0U)
                {
                    break;
                }

                Led_Output(LED_COL_GREEN);
                if (Led_WaitNotify(LED_GREEN_MS) != 0U)
                {
                    break;
                }

                Led_Output(LED_COL_YELLOW);
                if (Led_WaitNotify(LED_YELLOW_MS) != 0U)
                {
                    break;
                }
                break;

            case LED_MODE_MANUAL:
                Led_Output(s_color);
                (void)Led_WaitNotify(0xFFFFFFFFUL);
                break;

            case LED_MODE_OFF:
            default:
                Led_Output(LED_COL_NONE);
                (void)Led_WaitNotify(0xFFFFFFFFUL);
                break;
        }
    }
}

/**
  * @brief  切换模式并唤醒 LED 任务
  */
void Led_SetMode(Led_Mode_t mode)
{
    s_mode = (uint8_t)mode;

    if (s_led_task != NULL)
    {
        (void)xTaskNotifyGive(s_led_task);
    }
}

/**
  * @brief  手动指定颜色（串口 '1' 用红色）
  */
void Led_SetManual(uint8_t color_mask)
{
    s_color = color_mask;
    s_mode  = (uint8_t)LED_MODE_MANUAL;

    if (s_led_task != NULL)
    {
        (void)xTaskNotifyGive(s_led_task);
    }
}

/**
  * @brief  K1：切换到下一种颜色
  */
void Led_NextColor(void)
{
    uint8_t idx;

    idx = (uint8_t)((s_color_idx + 1U) % LED_COLOR_COUNT);

    s_color_idx = idx;
    s_color     = s_color_table[idx];
    s_mode      = (uint8_t)LED_MODE_MANUAL;

    if (s_led_task != NULL)
    {
        (void)xTaskNotifyGive(s_led_task);
    }
}

/**
  * @brief  读取当前模式
  */
Led_Mode_t Led_GetMode(void)
{
    return (Led_Mode_t)s_mode;
}
