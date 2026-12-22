/*==============================================================================
 * 野火指南者 STM32F103VET6 —— FreeRTOS 版综合例程（单文件版）
 *
 * 一个文件装下全部功能，任务划分：
 *   KEY   ：20ms 扫描按键，K1 换 LED 颜色，K2 开关蜂鸣器 SOS
 *   USART ：等信号量收命令，1 红灯 / 2 全灭 / 0 自动红绿灯 / b 蜂鸣器
 *   LED   ：红绿灯自动循环 红5s -> 绿5s -> 黄2s，手动颜色也在本任务点灯
 *   DHT11 ：每 2s 读一次温湿度，串口打印 Temp:29C Humi:16%
 *   BEEP  ：SOS 打拍子，1 拍 150ms，一轮约 5.1s
 *   LCD   ：3.2 寸 ILI9341 显示姓名学号，触摸画板 + 坐标
 *   MPU   ：读 MPU6050 加速度，计步数并刷到屏幕上
 *
 * 全程不使用任何定时器外设：
 *   等待   -> vTaskDelay()
 *   微秒   -> DWT 周期计数器
 *   唤醒   -> 任务通知 / 二值信号量
 *============================================================================*/

#include "stm32f10x.h"
#include "dwt.h"
#include <stdio.h>
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "lcd.h"
#include "mpu.h"

/*============================== 一、引脚与参数 ==============================*/

/* 三色 LED：低电平点亮 */
#define LED_PORT            GPIOB
#define LED_CLK             RCC_APB2Periph_GPIOB
#define LED_R_PIN           GPIO_Pin_5
#define LED_G_PIN           GPIO_Pin_0
#define LED_B_PIN           GPIO_Pin_1

#define LED_NONE            0x00U
#define LED_RED             0x01U
#define LED_GREEN           0x02U
#define LED_BLUE            0x04U
#define LED_YELLOW          (LED_RED | LED_GREEN)

/* 红绿灯各相位时长 */
#define TRAFFIC_RED_MS      5000U
#define TRAFFIC_GREEN_MS    5000U
#define TRAFFIC_YELLOW_MS   2000U

/* 蜂鸣器：PA8，高电平鸣响 */
#define BEEP_PORT           GPIOA
#define BEEP_PIN            GPIO_Pin_8
#define BEEP_ON()           GPIO_SetBits(BEEP_PORT, BEEP_PIN)
#define BEEP_OFF()          GPIO_ResetBits(BEEP_PORT, BEEP_PIN)
#define BEEP_SOS_UNIT_MS    150U

/* 按键：上拉输入，按下为低 */
#define KEY_CLK             (RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOC)
#define KEY1_PORT           GPIOA
#define KEY1_PIN            GPIO_Pin_0
#define KEY2_PORT           GPIOC
#define KEY2_PIN            GPIO_Pin_13
#define KEY_SCAN_MS         20U
#define KEY_DEBOUNCE_N      3U

/* 串口：USART1，PA9 TX / PA10 RX */
#define USART_PORT          USART1
#define USART_CLK           RCC_APB2Periph_USART1
#define USART_GPIO_CLK      RCC_APB2Periph_GPIOA
#define USART_TX_PIN        GPIO_Pin_9
#define USART_RX_PIN        GPIO_Pin_10
#define USART_BAUD_RATE     115200U
#define USART_RX_BUF_SIZE   256U

/* DHT11：DATA 接 PB8（按接线照片推断，改这三行即可换引脚）
 * 需要 4.7k~10k 上拉到 VCC */
#define DHT_PORT            GPIOB
#define DHT_PIN             GPIO_Pin_8
#define DHT_CLK             RCC_APB2Periph_GPIOB
#define DHT_POWERUP_MS      1000U
#define DHT_SAMPLE_MS       2000U

/* 任务优先级与栈（栈单位 word = 4 字节） */
#define PRIO_KEY            4U
#define PRIO_USART          3U
#define PRIO_LED            3U
#define PRIO_DHT            2U
#define PRIO_BEEP           2U
#define PRIO_LCD            1U
#define PRIO_MPU            2U

#define STACK_KEY           128U
#define STACK_USART         256U
#define STACK_LED           192U
#define STACK_DHT           256U
#define STACK_BEEP          128U
#define STACK_LCD           384U
#define STACK_MPU           256U

/*============================== 二、任务声明 ==============================*/

static void Task_Key(void *argument);
static void Task_Usart(void *argument);
static void Task_Led(void *argument);
static void Task_Dht11(void *argument);
static void Task_Beep(void *argument);

/*============================== 三、延时（DWT） ============================*/

/* 打开 DWT 周期计数器：Cortex-M3 内核自带，不占用定时器 */
static void Delay_Init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

/* 微秒级忙等：72MHz 下 1us = 72 个周期 */
static void Delay_us(uint32_t us)
{
    uint32_t start  = DWT->CYCCNT;
    uint32_t cycles = us * (SystemCoreClock / 1000000U);

    while ((DWT->CYCCNT - start) < cycles)
    {
    }
}

/* 毫秒延时：调度器起来后就是 vTaskDelay（睡），没起来就忙等 */
static void Delay_Ms(uint32_t ms)
{
    uint32_t chunk;
    uint32_t start;
    uint32_t cycles;

    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        vTaskDelay(pdMS_TO_TICKS(ms));
        return;
    }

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

/*============================== 四、LED ==================================*/

static TaskHandle_t     s_led_task   = NULL;
static volatile uint8_t s_led_mode   = 0U;      /* 0 自动 1 手动 2 全灭 */
static volatile uint8_t s_led_color  = LED_RED;
static volatile uint8_t s_led_index  = 0U;

/* K1 循环的 7 种颜色 */
static const uint8_t s_led_table[] =
{
    LED_RED, LED_GREEN, LED_BLUE,
    (uint8_t)(LED_RED | LED_GREEN),
    (uint8_t)(LED_RED | LED_BLUE),
    (uint8_t)(LED_GREEN | LED_BLUE),
    (uint8_t)(LED_RED | LED_GREEN | LED_BLUE)
};

#define LED_TABLE_COUNT   (sizeof(s_led_table) / sizeof(s_led_table[0]))

static void Led_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(LED_CLK, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = LED_R_PIN | LED_G_PIN | LED_B_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(LED_PORT, &GPIO_InitStructure);

    GPIO_SetBits(LED_PORT, LED_R_PIN | LED_G_PIN | LED_B_PIN);   /* 全灭 */
}

static void Led_Output(uint8_t mask)
{
    if ((mask & LED_RED) != 0U)
    {
        GPIO_ResetBits(LED_PORT, LED_R_PIN);
    }
    else
    {
        GPIO_SetBits(LED_PORT, LED_R_PIN);
    }

    if ((mask & LED_GREEN) != 0U)
    {
        GPIO_ResetBits(LED_PORT, LED_G_PIN);
    }
    else
    {
        GPIO_SetBits(LED_PORT, LED_G_PIN);
    }

    if ((mask & LED_BLUE) != 0U)
    {
        GPIO_ResetBits(LED_PORT, LED_B_PIN);
    }
    else
    {
        GPIO_SetBits(LED_PORT, LED_B_PIN);
    }
}

/* 等通知：返回 1 表示被打断（模式可能变了），0 表示等够时间 */
static uint8_t Led_WaitNotify(uint32_t ms)
{
    TickType_t ticks = (ms == 0xFFFFFFFFUL) ? portMAX_DELAY : pdMS_TO_TICKS(ms);

    return (xTaskNotifyWait(0U, 0xFFFFFFFFUL, NULL, ticks) == pdTRUE) ? 1U : 0U;
}

static void Led_SetMode(uint8_t mode)
{
    s_led_mode = mode;

    if (s_led_task != NULL)
    {
        (void)xTaskNotifyGive(s_led_task);
    }
}

/* 串口 '1'：红灯常亮 */
static void Led_SetManual(uint8_t color)
{
    s_led_color = color;
    Led_SetMode(1U);
}

/* K1：红 -> 绿 -> 蓝 -> 红绿 -> 红蓝 -> 绿蓝 -> 红绿蓝 */
static void Led_NextColor(void)
{
    s_led_index = (uint8_t)((s_led_index + 1U) % LED_TABLE_COUNT);
    Led_SetManual(s_led_table[s_led_index]);
}

/*============================== 五、蜂鸣器 ==============================*/

typedef struct
{
    uint8_t on_u;
    uint8_t off_u;
} SosElem_t;

/* SOS：三短三长三短，末尾补字母间隔/组间隔 */
static const SosElem_t s_sos[] =
{
    {1U, 1U}, {1U, 1U}, {1U, 3U},
    {3U, 1U}, {3U, 1U}, {3U, 3U},
    {1U, 1U}, {1U, 1U}, {1U, 7U}
};

#define SOS_COUNT   (sizeof(s_sos) / sizeof(s_sos[0]))

static TaskHandle_t     s_beep_task = NULL;
static volatile uint8_t s_sos_on    = 0U;

static void Beep_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = BEEP_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(BEEP_PORT, &GPIO_InitStructure);

    BEEP_OFF();
}

static void Beep_SosSet(uint8_t on)
{
    s_sos_on = (on != 0U) ? 1U : 0U;

    if (s_sos_on == 0U)
    {
        BEEP_OFF();
    }

    if (s_beep_task != NULL)
    {
        (void)xTaskNotifyGive(s_beep_task);
    }
}

static void Beep_SosToggle(void)
{
    Beep_SosSet((s_sos_on == 0U) ? 1U : 0U);
}

static uint8_t Beep_SosIsOn(void)
{
    return s_sos_on;
}

/*============================== 六、串口 ================================*/

static volatile uint8_t  s_rx_buf[USART_RX_BUF_SIZE];
static volatile uint16_t s_rx_head = 0U;
static volatile uint16_t s_rx_tail = 0U;
static SemaphoreHandle_t s_rx_sem  = NULL;

static void Usart_Init(uint32_t baud)
{
    GPIO_InitTypeDef  GPIO_InitStructure;
    USART_InitTypeDef USART_InitStructure;
    NVIC_InitTypeDef  NVIC_InitStructure;

    RCC_APB2PeriphClockCmd(USART_GPIO_CLK | USART_CLK, ENABLE);

    /* PA9 复用推挽输出 */
    GPIO_InitStructure.GPIO_Pin   = USART_TX_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_AF_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    /* PA10 浮空输入 */
    GPIO_InitStructure.GPIO_Pin  = USART_RX_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    USART_InitStructure.USART_BaudRate            = baud;
    USART_InitStructure.USART_WordLength          = USART_WordLength_8b;
    USART_InitStructure.USART_StopBits            = USART_StopBits_1;
    USART_InitStructure.USART_Parity              = USART_Parity_No;
    USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_InitStructure.USART_Mode                = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(USART_PORT, &USART_InitStructure);

    USART_ITConfig(USART_PORT, USART_IT_RXNE, ENABLE);

    /* 抢占优先级 6：必须低于 configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY(=5)，
     * 否则中断里调 FromISR 系列 API 会触发 FreeRTOS 断言 */
    NVIC_InitStructure.NVIC_IRQChannel                   = USART1_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 6U;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority        = 0U;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

    USART_Cmd(USART_PORT, ENABLE);

    if (s_rx_sem == NULL)
    {
        s_rx_sem = xSemaphoreCreateBinary();
    }
}

static void Usart_SendByte(uint8_t byte)
{
    while (USART_GetFlagStatus(USART_PORT, USART_FLAG_TXE) == RESET)
    {
    }

    USART_SendData(USART_PORT, (uint16_t)byte);
}

static void Usart_SendString(const char *str)
{
    if (str == 0)
    {
        return;
    }

    while (*str != '\0')
    {
        Usart_SendByte((uint8_t)(*str));
        str++;
    }
}

static uint8_t Usart_ReadByte(uint8_t *byte)
{
    if (byte == 0)
    {
        return 0U;
    }

    if (s_rx_head == s_rx_tail)
    {
        return 0U;
    }

    *byte     = s_rx_buf[s_rx_tail];
    s_rx_tail = (uint16_t)((s_rx_tail + 1U) % USART_RX_BUF_SIZE);

    return 1U;
}

/* 串口中断：只收字节 + 给信号量，命令解析放到任务里 */
void USART1_IRQHandler(void)
{
    BaseType_t higher_priority_woken = pdFALSE;
    uint8_t    data;
    uint16_t   next;

    if (USART_GetFlagStatus(USART_PORT, USART_FLAG_ORE) != RESET)
    {
        (void)USART_ReceiveData(USART_PORT);
    }

    if (USART_GetITStatus(USART_PORT, USART_IT_RXNE) != RESET)
    {
        data = (uint8_t)USART_ReceiveData(USART_PORT);

        next = (uint16_t)((s_rx_head + 1U) % USART_RX_BUF_SIZE);
        if (next != s_rx_tail)
        {
            s_rx_buf[s_rx_head] = data;
            s_rx_head = next;
        }

        if (s_rx_sem != NULL)
        {
            (void)xSemaphoreGiveFromISR(s_rx_sem, &higher_priority_woken);
            portYIELD_FROM_ISR(higher_priority_woken);
        }
    }
}

/* printf 重定向 */
int fputc(int ch, FILE *f)
{
    (void)f;
    Usart_SendByte((uint8_t)ch);
    return ch;
}

/*============================== 七、DHT11 ===============================*/

#define DHT_START_LOW_MS    20U
#define DHT_RELEASE_US      30U
#define DHT_TIMEOUT_US      100U
#define DHT_SAMPLE_US       40U

static void Dht_SetOutput(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.GPIO_Pin   = DHT_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(DHT_PORT, &GPIO_InitStructure);
}

static void Dht_SetInput(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.GPIO_Pin  = DHT_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(DHT_PORT, &GPIO_InitStructure);
}

static uint8_t Dht_Level(void)
{
    return (uint8_t)GPIO_ReadInputDataBit(DHT_PORT, DHT_PIN);
}

static uint8_t Dht_WaitLevel(uint8_t level, uint16_t timeout_us)
{
    while (Dht_Level() != level)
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

static void Dht_Init(void)
{
    RCC_APB2PeriphClockCmd(DHT_CLK, ENABLE);
    Dht_SetInput();
    Delay_Ms(DHT_POWERUP_MS);       /* 上电至少 1s 才能读 */
}

/* 读应答 + 40bit（必须在临界区内调用） */
static uint8_t Dht_ReadFrame(uint8_t *buf)
{
    uint8_t i;
    uint8_t j;

    if (Dht_WaitLevel(0U, DHT_TIMEOUT_US) == 0U)    /* 应答低 80us */
    {
        return 1U;
    }

    if (Dht_WaitLevel(1U, DHT_TIMEOUT_US) == 0U)    /* 应答高 80us */
    {
        return 1U;
    }

    if (Dht_WaitLevel(0U, DHT_TIMEOUT_US) == 0U)    /* 第 1 位前的 50us 低 */
    {
        return 1U;
    }

    for (i = 0U; i < 5U; i++)
    {
        for (j = 0U; j < 8U; j++)
        {
            if (Dht_WaitLevel(1U, DHT_TIMEOUT_US) == 0U)
            {
                return 2U;
            }

            Delay_us(DHT_SAMPLE_US);               /* 40us 时高仍为高就是 1 */

            buf[i] <<= 1;
            if (Dht_Level() != 0U)
            {
                buf[i] |= 1U;
            }

            if (Dht_WaitLevel(0U, DHT_TIMEOUT_US) == 0U)
            {
                return 2U;
            }
        }
    }

    return 0U;
}

/*============================== 八、任务实现 =============================*/

/* ---- 按键：20ms 扫一次，连续 3 次一致才认 ---- */
typedef struct
{
    uint8_t stable;
    uint8_t count;
} KeyState_t;

static KeyState_t s_key1 = {1U, 0U};
static KeyState_t s_key2 = {1U, 0U};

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

static void Key_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(KEY_CLK, ENABLE);

    GPIO_InitStructure.GPIO_Pin  = KEY1_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(KEY1_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin  = KEY2_PIN;
    GPIO_Init(KEY2_PORT, &GPIO_InitStructure);
}

static void Task_Key(void *argument)
{
    uint8_t raw1;
    uint8_t raw2;

    (void)argument;

    for (;;)
    {
        raw1 = (GPIO_ReadInputDataBit(KEY1_PORT, KEY1_PIN) != Bit_SET) ? 0U : 1U;
        raw2 = (GPIO_ReadInputDataBit(KEY2_PORT, KEY2_PIN) != Bit_SET) ? 0U : 1U;

        if ((Key_Filter(&s_key1, raw1) != 0U) && (s_key1.stable == 0U))
        {
            Led_NextColor();
        }

        if ((Key_Filter(&s_key2, raw2) != 0U) && (s_key2.stable == 0U))
        {
            Beep_SosToggle();
        }

        vTaskDelay(pdMS_TO_TICKS(KEY_SCAN_MS));
    }
}

/* ---- 串口命令 ---- */
static void Task_Usart(void *argument)
{
    uint8_t byte;

    (void)argument;

    for (;;)
    {
        if (xSemaphoreTake(s_rx_sem, portMAX_DELAY) != pdTRUE)
        {
            continue;
        }

        while (Usart_ReadByte(&byte) != 0U)
        {
            switch (byte)
            {
                case '1':
                    Led_SetManual(LED_RED);
                    Usart_SendString("OK: RED ON\r\n");
                    break;

                case '2':
                    Led_SetMode(2U);
                    Usart_SendString("OK: ALL OFF\r\n");
                    break;

                case '0':
                    Led_SetMode(0U);
                    Usart_SendString("OK: AUTO CYCLE\r\n");
                    break;

                case 'b':
                case 'B':
                    Beep_SosToggle();
                    Usart_SendString((Beep_SosIsOn() != 0U) ? "OK: BEEP SOS ON\r\n"
                                                           : "OK: BEEP OFF\r\n");
                    break;

                case '\r':
                case '\n':
                    break;

                default:
                    Usart_SendString("RX: ");
                    Usart_SendByte(byte);
                    Usart_SendString("\r\n");
                    break;
            }
        }
    }
}

/* ---- LED / 红绿灯 ---- */
static void Task_Led(void *argument)
{
    (void)argument;

    s_led_task = xTaskGetCurrentTaskHandle();

    for (;;)
    {
        if (s_led_mode == 0U)           /* 自动红绿灯 */
        {
            Led_Output(LED_RED);
            if (Led_WaitNotify(TRAFFIC_RED_MS) != 0U)
            {
                continue;
            }

            Led_Output(LED_GREEN);
            if (Led_WaitNotify(TRAFFIC_GREEN_MS) != 0U)
            {
                continue;
            }

            Led_Output(LED_YELLOW);
            if (Led_WaitNotify(TRAFFIC_YELLOW_MS) != 0U)
            {
                continue;
            }
        }
        else if (s_led_mode == 1U)      /* 手动颜色 */
        {
            Led_Output(s_led_color);
            (void)Led_WaitNotify(0xFFFFFFFFUL);
        }
        else                            /* 全灭 */
        {
            Led_Output(LED_NONE);
            (void)Led_WaitNotify(0xFFFFFFFFUL);
        }
    }
}

/* ---- DHT11 温湿度 ---- */
static void Task_Dht11(void *argument)
{
    uint8_t  buf[5];
    uint8_t  status;
    char     line[64];

    (void)argument;

    for (;;)
    {
        /* 起始信号：拉低 20ms（用 vTaskDelay，让出 CPU） */
        Dht_SetOutput();
        GPIO_ResetBits(DHT_PORT, DHT_PIN);
        Delay_Ms(DHT_START_LOW_MS);

        Dht_SetInput();
        Delay_us(DHT_RELEASE_US);

        /* 4~5ms 的位时序放在临界区，屏蔽 SysTick 抢占 */
        taskENTER_CRITICAL();
        status = Dht_ReadFrame(buf);
        taskEXIT_CRITICAL();

        if (status != 0U)
        {
            sprintf(line, (status == 1U) ? "DHT11 read fail: no response\r\n"
                                         : "DHT11 read fail: timeout\r\n");
        }
        else if ((uint8_t)(buf[0] + buf[1] + buf[2] + buf[3]) != buf[4])
        {
            sprintf(line, "DHT11 read fail: checksum error\r\n");
        }
        else if ((buf[1] == 0U) && (buf[3] == 0U))
        {
            sprintf(line, "Temp:%dC Humi:%d%%\r\n", (int)buf[2], (int)buf[0]);
        }
        else
        {
            sprintf(line, "Temp:%d.%dC Humi:%d.%d%%\r\n",
                    (int)buf[2], (int)buf[3], (int)buf[0], (int)buf[1]);
        }

        Usart_SendString(line);

        vTaskDelay(pdMS_TO_TICKS(DHT_SAMPLE_MS));
    }
}

/* ---- 蜂鸣器 SOS ---- */
static void Task_Beep(void *argument)
{
    uint8_t i;

    (void)argument;

    s_beep_task = xTaskGetCurrentTaskHandle();

    for (;;)
    {
        if (s_sos_on == 0U)
        {
            BEEP_OFF();
            (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            continue;
        }

        for (i = 0U; i < SOS_COUNT; i++)
        {
            if (s_sos_on == 0U)
            {
                break;
            }

            BEEP_ON();
            vTaskDelay(pdMS_TO_TICKS((uint32_t)s_sos[i].on_u * BEEP_SOS_UNIT_MS));

            BEEP_OFF();
            vTaskDelay(pdMS_TO_TICKS((uint32_t)s_sos[i].off_u * BEEP_SOS_UNIT_MS));
        }
    }
}

/*============================== 九、main ================================*/

int main(void)
{
    /* 4 位全作抢占优先级，FreeRTOS 临界区才能正确工作 */
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);

    Delay_Init();
    Usart_Init(USART_BAUD_RATE);
    Led_Init();
    Key_Init();
    Beep_Init();
    Dht_Init();
    Lcd_Init();
    Touch_Init();

    Usart_SendString("\r\nreset\r\n");
    Usart_SendString("---- FreeRTOS on STM32F103 (7 tasks, no timer) ----\r\n");
    Usart_SendString("Baud 115200 8-N-1. DHT11 every 2s, traffic 5s/5s/2s.\r\n");
    Usart_SendString("1: RED  2: ALL OFF  0: AUTO  b: BEEP SOS\r\n");
    Usart_SendString("KEY1: next LED color   KEY2: BEEP SOS on/off\r\n");

    xTaskCreate(Task_Key,   "KEY",   STACK_KEY,   NULL, PRIO_KEY,   NULL);
    xTaskCreate(Task_Usart, "USART", STACK_USART, NULL, PRIO_USART, NULL);
    xTaskCreate(Task_Led,   "LED",   STACK_LED,   NULL, PRIO_LED,   NULL);
    xTaskCreate(Task_Dht11, "DHT11", STACK_DHT,   NULL, PRIO_DHT,   NULL);
    xTaskCreate(Task_Beep,  "BEEP",  STACK_BEEP,  NULL, PRIO_BEEP,  NULL);
    xTaskCreate(Lcd_Task,   "LCD",   STACK_LCD,   NULL, PRIO_LCD,   NULL);
    xTaskCreate(Mpu_Task,   "MPU",   STACK_MPU,   NULL, PRIO_MPU,   NULL);

    vTaskStartScheduler();

    /* 堆不够才会走到这里 */
    while (1)
    {
    }
}

/* 栈溢出钩子 */
void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    (void)pcTaskName;

    taskDISABLE_INTERRUPTS();

    while (1)
    {
    }
}

/* 堆分配失败钩子 */
void vApplicationMallocFailedHook(void)
{
    taskDISABLE_INTERRUPTS();

    while (1)
    {
    }
}
