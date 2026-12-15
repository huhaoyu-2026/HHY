#include "usart.h"

/* ============ 接收环形缓冲区 ============
 * 中断里只做“写入 + 移动 head”，主循环从 tail 取数据，
 * 两边各自只改一个下标，不会互相踩内存。
 * ====================================== */
static volatile uint8_t  s_rx_buf[USART1_RX_BUF_SIZE];
static volatile uint16_t s_rx_head = 0U;    /* 中断写位置 */
static volatile uint16_t s_rx_tail = 0U;    /* 主循环读位置 */

/**
  * @brief  初始化 USART1：PA9 复用推挽输出，PA10 浮空输入，115200 8N1
  * @param  baud：波特率，如 115200
  * @retval 无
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

    /* 6. NVIC 配置：USART1 中断，优先级低于 SysTick 之外的常用值 */
    NVIC_InitStructure.NVIC_IRQChannel                   = USART1_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1U;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority        = 1U;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

    /* 7. 使能串口 */
    USART_Cmd(USART1, ENABLE);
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
        return 0U;      /* 空 */
    }

    *byte = s_rx_buf[s_rx_tail];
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

/**
  * @brief  USART1 中断服务函数：只负责收数据入缓冲区
  * @note   定义在本文件即可，不要再在 stm32f10x_it.c 里重复定义
  */
void USART1_IRQHandler(void)
{
    uint8_t  data;
    uint16_t next;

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
    }
}

/**
  * @brief  printf 重定向到 USART1（Keil MDK 下生效）
  * @note   需要 C/C++ 里勾选 Use MicroLIB，或使用标准库并实现 _sys_write
  */
int fputc(int ch, FILE *f)
{
    (void)f;
    USART1_SendByte((uint8_t)ch);
    return ch;
}