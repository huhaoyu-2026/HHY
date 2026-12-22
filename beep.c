#include "beep.h"
#include "delay.h"
#include "FreeRTOS.h"
#include "task.h"

/* ================= 基础操作 ================= */

/* 初始化蜂鸣器引脚：PA8 推挽输出，高电平鸣响 */
void Beep_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = BEEP_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(BEEP_PORT, &GPIO_InitStructure);

    BEEP_OFF;
}

void Beep_On(void)
{
    BEEP_ON;
}

void Beep_Off(void)
{
    BEEP_OFF;
}

/* ================= 阻塞式点 / 划（调试用） ================= */

void Beep_Dot(uint16_t unit_ms)
{
    Beep_On();
    Delay_a(unit_ms);
    Beep_Off();
    Delay_a(unit_ms);
}

void Beep_Dash(uint16_t unit_ms)
{
    Beep_On();
    Delay_a((uint32_t)unit_ms * 3U);
    Beep_Off();
    Delay_a(unit_ms);
}

/* ================= FreeRTOS 任务化 SOS =================
 * SOS 拆成 9 个“响 + 停”元素，每个元素按单位计时：
 *   . 响1u 停1u | . 响1u 停1u | . 响1u 停3u   <- S，末尾补成字母间隔
 *   - 响3u 停1u | - 响3u 停1u | - 响3u 停3u   <- O
 *   . 响1u 停1u | . 响1u 停1u | . 响1u 停7u   <- S，末尾为组间隔
 * 一轮 34 单位（150ms 节拍约 5.1s），播完自动循环。
 * 播放用 vTaskDelay：延时期间 CPU 让给别的任务，不用定时器。
 * ======================================================== */
typedef struct
{
    uint8_t on_u;
    uint8_t off_u;
} SosElem_t;

static const SosElem_t s_sos_table[] =
{
    {1U, 1U}, {1U, 1U}, {1U, 3U},
    {3U, 1U}, {3U, 1U}, {3U, 3U},
    {1U, 1U}, {1U, 1U}, {1U, 7U}
};

#define SOS_ELEM_COUNT   (sizeof(s_sos_table) / sizeof(s_sos_table[0]))

/* 任务句柄与开关标志（多任务访问，必须 volatile） */
static TaskHandle_t       s_beep_task = NULL;
static volatile uint8_t   s_sos_on    = 0U;

/**
  * @brief  蜂鸣器任务：SOS 开启时循环播放，关闭时挂起等待通知
  * @note   全程不阻塞别人：vTaskDelay 期间 CPU 归其它任务
  */
void Beep_Task(void *argument)
{
    uint8_t i;

    (void)argument;

    s_beep_task = xTaskGetCurrentTaskHandle();

    for (;;)
    {
        if (s_sos_on == 0U)
        {
            Beep_Off();
            (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);   /* 等 K2 / 串口打开 */
            continue;
        }

        /* 播一轮 SOS；每个元素之间检查一次开关，最坏 450ms 响应 */
        for (i = 0U; i < SOS_ELEM_COUNT; i++)
        {
            if (s_sos_on == 0U)
            {
                break;
            }

            Beep_On();
            vTaskDelay(pdMS_TO_TICKS((uint32_t)s_sos_table[i].on_u * BEEP_SOS_UNIT_MS));

            Beep_Off();
            vTaskDelay(pdMS_TO_TICKS((uint32_t)s_sos_table[i].off_u * BEEP_SOS_UNIT_MS));
        }
    }
}

/**
  * @brief  设置 SOS 开关并唤醒任务
  */
void Beep_SosSet(uint8_t on)
{
    s_sos_on = (on != 0U) ? 1U : 0U;

    if (s_sos_on == 0U)
    {
        Beep_Off();
    }

    if (s_beep_task != NULL)
    {
        (void)xTaskNotifyGive(s_beep_task);
    }
}

/**
  * @brief  翻转 SOS（K2 使用）
  */
void Beep_SosToggle(void)
{
    Beep_SosSet((s_sos_on == 0U) ? 1U : 0U);
}

/**
  * @brief  查询 SOS 是否开启
  */
uint8_t Beep_SosIsOn(void)
{
    return s_sos_on;
}
