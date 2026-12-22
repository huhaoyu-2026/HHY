#include "usart.h"
#include "led.h"
#include "beep.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

/* ============ 接收环形缓冲区 ============
 * 中断里只做“写入 + 移动 head + 给信号量”，
 * 任务里从 tail 取数据，两边各改各的下标，不会互相踩内存。
 * ====================================== */
static volatile uint8_t  s_rx_buf[USART1_RX_BUF_SIZE];
static volatile uint16_t s_rx_head = 0U;    /* 中断写位置 */
static volatile uint16_t s_rx_tail = 0U;    /* 任务读位置 */

/* 收到数据时 ISR 给的二值信号量，用来唤醒串口任务 */
static SemaphoreHandle_t s_rx_sem = NULL;

/**
  * @brief  初始化 USART1：PA9 复用推挽输出，PA10 浮空输入，115200 8N1
  */
void USART1_Init(uint32_t baud)
{
    GPIO_InitTypeDef  GPIO_InitStructure;
    USART_InitTypeDef USART_InitStructure;
    NVIC_InitTypeDef  NVIC_InitStructure;

    /* 1. 打开 GPIOA 和 USART1 时钟 */
    RCC_APB2PeriphClockCmd(USART1_GPIO_CLK | USART1_CLK, ENABLE);

    /* 2. PA9 = TX，复用推挽输出 */
    GPIO_InitStructure.GPIO_Pin   = USART1_TX_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_AF_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(USART1_GPIO_PORT, &GPIO_InitStructure);

    /* 3. PA10 = RX，浮空输入 */
    GPIO_InitStructure.GPIO_Pin  = USART1_RX_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(USART1_GPIO_PORT, &GPIO_InitStructure);

    /* 4. 串口参数：8 位数据、1 位停止、无校验、无流控、收发都开 */
    USART_InitStructure.USART_BaudRate            = baud;
    USART_InitStructure.USART_WordLength          = USART_WordLength_8b;
    USART_InitStructure.USART_StopBits            = USART_StopBits_1;
    USART_InitStructure.USART_Parity              = USART_Parity_No;
    USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_InitStructure.USART_Mode                = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(USART1, &USART_InitStructure);

    /* 5. 打开接收非空中断 RXNE */
    USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);

    /* 6. NVIC：抢占优先级 6，必须低于 configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY(=5)，
     *    否则在中断里调 FromISR 系列 API 会触发 FreeRTOS 断言 */
    NVIC_InitStructure.NVIC_IRQChannel                   = USART1_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 6U;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority        = 0U;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

    /* 7. 使能串口 */
    USART_Cmd(USART1, ENABLE);

    /* 8. 创建接收信号量（调度器启动前创建，放在这里最省事） */
    if (s_rx_sem == NULL)
    {
        s_rx_sem = xSemaphoreCreateBinary();
    }
}

/**
  * @brief  发送一个字节，等待 TXE 置位后再写 DR
  */
void USART1_SendByte(uint8_t byte)
{
    while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET)
    {
    }

    USART_SendData(USART1, (uint16_t)byte);
}

/**
  * @brief  发送字符串，遇到 '\0' 结束
  */
void USART1_SendString(const char *str)
{
    if (str == 0)
    {
        return;
    }

    while (*str != '\0')
    {
        USART1_SendByte((uint8_t)(*str));
        str++;
    }
}

/**
  * @brief  发送指定长度数据
  */
void USART1_SendBuffer(const uint8_t *buf, uint16_t len)
{
    uint16_t i;

    if (buf == 0)
    {
        return;
    }

    for (i = 0; i < len; i++)
    {
        USART1_SendByte(buf[i]);
    }
}

/**
  * @brief  非阻塞读一个字节
  * @retval 1 = 读到数据，0 = 缓冲区为空
  */
uint8_t USART1_ReadByte(uint8_t *byte)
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
    s_rx_tail = (uint16_t)((s_rx_tail + 1U) % USART1_RX_BUF_SIZE);

    return 1U;
}

/**
  * @brief  缓冲区中可读字节数
  */
uint16_t USART1_ReadAvailable(void)
{
    return (uint16_t)((s_rx_head + USART1_RX_BUF_SIZE - s_rx_tail) % USART1_RX_BUF_SIZE);
}

/**
  * @brief  清空接收缓冲区
  */
void USART1_ClearRxBuffer(void)
{
    s_rx_tail = s_rx_head;
}

#if 0  /* 与 main.c 重复定义（USART1_IRQHandler / fputc），此处屏蔽 */
/**
  * @brief  USART1 中断：收字节入环形缓冲，并唤醒串口任务
  * @note   只做最短的事情，命令解析放在任务里，中断里不打印、不延时。
  */
void USART1_IRQHandler(void)
{
    BaseType_t higher_priority_woken = pdFALSE;
    uint8_t    data;
    uint16_t   next;

    /* 溢出错误：读一次 DR 清标志，防止中断反复进入 */
    if (USART_GetFlagStatus(USART1, USART_FLAG_ORE) != RESET)
    {
        (void)USART_ReceiveData(USART1);
    }

    if (USART_GetITStatus(USART1, USART_IT_RXNE) != RESET)
    {
        data = (uint8_t)USART_ReceiveData(USART1);

        next = (uint16_t)((s_rx_head + 1U) % USART1_RX_BUF_SIZE);
        if (next != s_rx_tail)       /* 缓冲区未满才写入，满了丢弃新数据 */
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

/**
  * @brief  串口任务：等信号量 -> 解析命令
  * @note   '1' 红灯常亮、'2' 全灭、'0' 自动红绿灯、'b' 开关 SOS，其余回显。
  */
void USART1_Task(void *argument)
{
    uint8_t byte;

    (void)argument;

    for (;;)
    {
        /* 没数据就睡在这里，CPU 让给其它任务 */
        if (xSemaphoreTake(s_rx_sem, portMAX_DELAY) != pdTRUE)
        {
            continue;
        }

        while (USART1_ReadByte(&byte) != 0U)
        {
            switch (byte)
            {
                case '1':
                    Led_SetManual(LED_COL_RED);
                    USART1_SendString("OK: RED ON\r\n");
                    break;

                case '2':
                    Led_SetMode(LED_MODE_OFF);
                    USART1_SendString("OK: ALL OFF\r\n");
                    break;

                case '0':
                    Led_SetMode(LED_MODE_AUTO);
                    USART1_SendString("OK: AUTO CYCLE\r\n");
                    break;

                case 'b':
                case 'B':
                    Beep_SosToggle();
                    USART1_SendString((Beep_SosIsOn() != 0U) ? "OK: BEEP SOS ON\r\n"
                                                             : "OK: BEEP OFF\r\n");
                    break;

                case '\r':
                case '\n':
                    break;

                default:
                    USART1_SendString("RX: ");
                    USART1_SendByte(byte);
                    USART1_SendString("\r\n");
                    break;
            }
        }
    }
}

/**
  * @brief  printf 重定向到 USART1（Keil MDK 下生效）
  */
int fputc(int ch, FILE *f)
{
    (void)f;
    USART1_SendByte((uint8_t)ch);
    return ch;
}

#endif

