#include "key.h"
#include "led.h"
#include "beep.h"
#include "FreeRTOS.h"
#include "task.h"

/* 每个按键的消抖状态 */
typedef struct
{
    uint8_t stable;     /* 稳定电平：1 = 松开，0 = 按下 */
    uint8_t count;      /* 与稳定电平不同的连续次数 */
} KeyState_t;

static KeyState_t s_key1 = {1U, 0U};
static KeyState_t s_key2 = {1U, 0U};

/**
  * @brief  初始化按键：PA0 / PC13 上拉输入
  */
void Key_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(KEY_GPIO_CLK, ENABLE);

    GPIO_InitStructure.GPIO_Pin  = KEY1_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(KEY1_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin  = KEY2_PIN;
    GPIO_Init(KEY2_PORT, &GPIO_InitStructure);
}

/**
  * @brief  消抖：返回 1 表示电平刚发生一次稳定变化
  * @param  raw：本次采样电平（1 = 松开，0 = 按下）
  */
static uint8_t Key_Filter(KeyState_t *ks, uint8_t raw)
{
    if (raw == ks->stable)
    {
        ks->count = 0U;
        return 0U;
    }

    ks->count++;

    if (ks->count >= KEY_DEBOUNCE_N)
    {
        ks->stable = raw;
        ks->count  = 0U;
        return 1U;
    }

    return 0U;
}

/**
  * @brief  按键任务
  * @note   1. 每 20ms 轮询一次，不占用中断；
  *         2. K1 切换 LED 颜色，K2 开关蜂鸣器 SOS；
  *         3. 只负责“通知”，真正点灯/鸣叫由 LED / BEEP 任务执行。
  */
void Key_Task(void *argument)
{
    uint8_t raw1;
    uint8_t raw2;

    (void)argument;

    for (;;)
    {
        raw1 = (GPIO_ReadInputDataBit(KEY1_PORT, KEY1_PIN) != Bit_SET) ? 0U : 1U;
        raw2 = (GPIO_ReadInputDataBit(KEY2_PORT, KEY2_PIN) != Bit_SET) ? 0U : 1U;

        if (Key_Filter(&s_key1, raw1) != 0U)
        {
            if (s_key1.stable == 0U)        /* 按下沿：换一种颜色 */
            {
                Led_NextColor();
            }
        }

        if (Key_Filter(&s_key2, raw2) != 0U)
        {
            if (s_key2.stable == 0U)        /* 按下沿：开关 SOS */
            {
                Beep_SosToggle();
            }
        }

        vTaskDelay(pdMS_TO_TICKS(KEY_SCAN_MS));
    }
}
