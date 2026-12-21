/*==============================================================================
 * lcd.c —— 野火指南者 3.2 寸液晶（ILI9341）+ 电阻触摸（XPT2046）
 *
 * 液晶：8080 16 位并口，用 FSMC Bank1/NE1 模拟时序
 *       CS  = PD7   (FSMC_NE1)
 *       RS  = PD11  (FSMC_A16，高电平为数据)
 *       WR  = PD5   (FSMC_NWE)
 *       RD  = PD4   (FSMC_NOE)
 *       RST = PE1   (普通 IO)
 *       BK  = PD12  (普通 IO，低电平点亮背光)
 *       D0~D15 = PD14 PD15 PD0 PD1 PE7~PE15 PD8 PD9 PD10
 *
 * 触摸：XPT2046，GPIO 软件模拟 SPI
 *       CLK = PE0   MOSI = PE2   MISO = PE3   CS = PD13   PENIRQ = PE4
 *
 * 扫描方向用模式 6（竖屏 240x320，与下面触摸校准系数配套）
 *============================================================================*/
#include "lcd.h"
#include "FreeRTOS.h"
#include "task.h"

/*============================== 一、FSMC 地址 ==============================*/

/* A16 当 RS 用：A16=0 是命令地址，A16=1 是数据地址
 * 16 位总线时 A16 对应 HADDR 的 bit17，所以偏移 0x20000 */
#define LCD_REG          (*((volatile uint16_t *)0x60000000UL))
#define LCD_RAM          (*((volatile uint16_t *)0x60020000UL))

/* 扫屏模式：0~7，6 = 竖屏、从左到右、从上到下 */
#define LCD_SCAN_MODE    6U

/*============================== 二、引脚 ==================================*/

typedef struct
{
    GPIO_TypeDef *port;
    uint16_t      pin;
} LcdPin;

/* 16 根数据线，顺序是 D0 ~ D15 */
static const LcdPin s_lcd_data[16] =
{
    { GPIOD, GPIO_Pin_14 },   /* D0  */
    { GPIOD, GPIO_Pin_15 },   /* D1  */
    { GPIOD, GPIO_Pin_0  },   /* D2  */
    { GPIOD, GPIO_Pin_1  },   /* D3  */
    { GPIOE, GPIO_Pin_7  },   /* D4  */
    { GPIOE, GPIO_Pin_8  },   /* D5  */
    { GPIOE, GPIO_Pin_9  },   /* D6  */
    { GPIOE, GPIO_Pin_10 },   /* D7  */
    { GPIOE, GPIO_Pin_11 },   /* D8  */
    { GPIOE, GPIO_Pin_12 },   /* D9  */
    { GPIOE, GPIO_Pin_13 },   /* D10 */
    { GPIOE, GPIO_Pin_14 },   /* D11 */
    { GPIOE, GPIO_Pin_15 },   /* D12 */
    { GPIOD, GPIO_Pin_8  },   /* D13 */
    { GPIOD, GPIO_Pin_9  },   /* D14 */
    { GPIOD, GPIO_Pin_10 },   /* D15 */
};

/* 控制线 */
#define LCD_CS_PORT      GPIOD
#define LCD_CS_PIN       GPIO_Pin_7
#define LCD_RS_PORT      GPIOD
#define LCD_RS_PIN       GPIO_Pin_11
#define LCD_WR_PORT      GPIOD
#define LCD_WR_PIN       GPIO_Pin_5
#define LCD_RD_PORT      GPIOD
#define LCD_RD_PIN       GPIO_Pin_4
#define LCD_RST_PORT     GPIOE
#define LCD_RST_PIN      GPIO_Pin_1
#define LCD_BK_PORT      GPIOD
#define LCD_BK_PIN       GPIO_Pin_12

#define LCD_RST_LOW()    GPIO_ResetBits(LCD_RST_PORT, LCD_RST_PIN)
#define LCD_RST_HIGH()   GPIO_SetBits(LCD_RST_PORT, LCD_RST_PIN)
#define LCD_BK_ON()      GPIO_ResetBits(LCD_BK_PORT, LCD_BK_PIN)   /* 低电平点亮 */
#define LCD_BK_OFF()     GPIO_SetBits(LCD_BK_PORT, LCD_BK_PIN)

/* 触摸引脚 */
#define TP_CS_PORT       GPIOD
#define TP_CS_PIN        GPIO_Pin_13
#define TP_CLK_PORT      GPIOE
#define TP_CLK_PIN       GPIO_Pin_0
#define TP_MOSI_PORT     GPIOE
#define TP_MOSI_PIN      GPIO_Pin_2
#define TP_MISO_PORT     GPIOE
#define TP_MISO_PIN      GPIO_Pin_3
#define TP_IRQ_PORT      GPIOE
#define TP_IRQ_PIN       GPIO_Pin_4

#define TP_CS_LOW()      GPIO_ResetBits(TP_CS_PORT, TP_CS_PIN)
#define TP_CS_HIGH()     GPIO_SetBits(TP_CS_PORT, TP_CS_PIN)
#define TP_CLK_LOW()     GPIO_ResetBits(TP_CLK_PORT, TP_CLK_PIN)
#define TP_CLK_HIGH()    GPIO_SetBits(TP_CLK_PORT, TP_CLK_PIN)
#define TP_MOSI_LOW()    GPIO_ResetBits(TP_MOSI_PORT, TP_MOSI_PIN)
#define TP_MOSI_HIGH()   GPIO_SetBits(TP_MOSI_PORT, TP_MOSI_PIN)
#define TP_MISO()        GPIO_ReadInputDataBit(TP_MISO_PORT, TP_MISO_PIN)
#define TP_IRQ()         GPIO_ReadInputDataBit(TP_IRQ_PORT, TP_IRQ_PIN)   /* 0 = 有触摸 */

/*============================== 三、延时与调试串口 ========================*/

static void Lcd_DelayUs(uint32_t us)
{
    uint32_t start  = DWT->CYCCNT;
    uint32_t cycles = us * (SystemCoreClock / 1000000U);

    while ((DWT->CYCCNT - start) < cycles)
    {
    }
}

static void Lcd_DelayMs(uint32_t ms)
{
    while (ms--)
    {
        Lcd_DelayUs(1000U);
    }
}

/* 往 USART1 打日志（USART1 已在 main 里初始化过） */
static void Lcd_Log(const char *s)
{
    while (*s != '\0')
    {
        while ((USART1->SR & USART_FLAG_TXE) == 0U)
        {
        }
        USART1->DR = (uint8_t)(*s++);
    }
}

static void Lcd_LogId(uint16_t id)
{
    char buf[7];
    uint8_t i;

    buf[0] = '0';
    buf[1] = 'x';
    for (i = 0U; i < 4U; i++)
    {
        uint8_t nib = (uint8_t)((id >> (12U - 4U * i)) & 0x0FU);
        buf[2U + i] = (char)((nib < 10U) ? ('0' + nib) : ('A' + nib - 10U));
    }
    buf[6] = '\0';

    Lcd_Log("LCD ID = ");
    Lcd_Log(buf);
    Lcd_Log("\r\n");
}

/*============================== 四、液晶初始化 ============================*/

static void Lcd_WriteCmd(uint8_t cmd)
{
    LCD_REG = cmd;
}

static void Lcd_WriteData(uint16_t dat)
{
    LCD_RAM = dat;
}

static uint16_t Lcd_ReadData(void)
{
    return LCD_RAM;
}

/* 所有 FSMC 信号线配成复用推挽 */
static void Lcd_GpioConfig(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    uint8_t i;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOD | RCC_APB2Periph_GPIOE, ENABLE);

    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_AF_PP;

    for (i = 0U; i < 16U; i++)
    {
        GPIO_InitStructure.GPIO_Pin = s_lcd_data[i].pin;
        GPIO_Init(s_lcd_data[i].port, &GPIO_InitStructure);
    }

    GPIO_InitStructure.GPIO_Pin = LCD_CS_PIN | LCD_RS_PIN | LCD_WR_PIN | LCD_RD_PIN;
    GPIO_Init(GPIOD, &GPIO_InitStructure);

    /* 复位和背光用普通推挽输出 */
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;

    GPIO_InitStructure.GPIO_Pin = LCD_RST_PIN;
    GPIO_Init(LCD_RST_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin = LCD_BK_PIN;
    GPIO_Init(LCD_BK_PORT, &GPIO_InitStructure);

    LCD_RST_HIGH();
    LCD_BK_OFF();
}

/* FSMC 配成异步 NOR/SRAM 模式 B（时序同 8080 写） */
static void Lcd_FsmcConfig(void)
{
    FSMC_NORSRAMInitTypeDef  init;
    FSMC_NORSRAMTimingInitTypeDef  write_timing;
    FSMC_NORSRAMTimingInitTypeDef  read_timing;

    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_FSMC, ENABLE);

    /* 写时序：地址建立 1 拍，数据保持 5 拍（约 80ns） */
    write_timing.FSMC_AddressSetupTime      = 1;
    write_timing.FSMC_AddressHoldTime       = 0;
    write_timing.FSMC_DataSetupTime         = 6;
    write_timing.FSMC_BusTurnAroundDuration = 0;
    write_timing.FSMC_CLKDivision           = 0;
    write_timing.FSMC_DataLatency           = 0;
    write_timing.FSMC_AccessMode            = FSMC_AccessMode_B;

    /* 读时序放宽一些，ILI9341 的读周期比较慢 */
    read_timing.FSMC_AddressSetupTime      = 15;
    read_timing.FSMC_AddressHoldTime       = 0;
    read_timing.FSMC_DataSetupTime         = 60;
    read_timing.FSMC_BusTurnAroundDuration = 0;
    read_timing.FSMC_CLKDivision           = 0;
    read_timing.FSMC_DataLatency           = 0;
    read_timing.FSMC_AccessMode            = FSMC_AccessMode_B;

    init.FSMC_Bank                  = FSMC_Bank1_NORSRAM1;
    init.FSMC_DataAddressMux        = FSMC_DataAddressMux_Disable;
    init.FSMC_MemoryType            = FSMC_MemoryType_SRAM;
    init.FSMC_MemoryDataWidth        = FSMC_MemoryDataWidth_16b;
    init.FSMC_BurstAccessMode       = FSMC_BurstAccessMode_Disable;
    init.FSMC_WaitSignalPolarity    = FSMC_WaitSignalPolarity_Low;
    init.FSMC_WrapMode              = FSMC_WrapMode_Disable;
    init.FSMC_WaitSignalActive      = FSMC_WaitSignalActive_BeforeWaitState;
    init.FSMC_WriteOperation        = FSMC_WriteOperation_Enable;
    init.FSMC_WaitSignal            = FSMC_WaitSignal_Disable;
    init.FSMC_ExtendedMode          = FSMC_ExtendedMode_Enable;
    init.FSMC_WriteBurst            = FSMC_WriteBurst_Disable;
    init.FSMC_ReadWriteTimingStruct = &read_timing;
    init.FSMC_WriteTimingStruct     = &write_timing;

    FSMC_NORSRAMInit(&init);
    FSMC_NORSRAMCmd(FSMC_Bank1_NORSRAM1, ENABLE);
}

/* ILI9341 上电配置 */
static void Lcd_RegConfig(void)
{
    Lcd_WriteCmd(0xCF);      /* 电源控制 B */
    Lcd_WriteData(0x00);
    Lcd_WriteData(0xC1);
    Lcd_WriteData(0x30);

    Lcd_WriteCmd(0xED);      /* 上电时序 */
    Lcd_WriteData(0x64);
    Lcd_WriteData(0x03);
    Lcd_WriteData(0x12);
    Lcd_WriteData(0x81);

    Lcd_WriteCmd(0xE8);      /* 驱动时序 A */
    Lcd_WriteData(0x85);
    Lcd_WriteData(0x10);
    Lcd_WriteData(0x7A);

    Lcd_WriteCmd(0xCB);      /* 电源控制 A */
    Lcd_WriteData(0x39);
    Lcd_WriteData(0x2C);
    Lcd_WriteData(0x00);
    Lcd_WriteData(0x34);
    Lcd_WriteData(0x02);

    Lcd_WriteCmd(0xF7);      /* 泵比例 */
    Lcd_WriteData(0x20);

    Lcd_WriteCmd(0xEA);      /* 驱动时序 B */
    Lcd_WriteData(0x00);
    Lcd_WriteData(0x00);

    Lcd_WriteCmd(0xC0);      /* 电源控制 1 */
    Lcd_WriteData(0x1B);

    Lcd_WriteCmd(0xC1);      /* 电源控制 2 */
    Lcd_WriteData(0x12);

    Lcd_WriteCmd(0xC5);      /* VCOM */
    Lcd_WriteData(0x30);
    Lcd_WriteData(0x30);

    Lcd_WriteCmd(0xC7);      /* VCOM 偏移 */
    Lcd_WriteData(0x39);

    Lcd_WriteCmd(0xB1);      /* 帧率 */
    Lcd_WriteData(0x00);
    Lcd_WriteData(0x18);

    Lcd_WriteCmd(0xB6);      /* 显示功能控制 */
    Lcd_WriteData(0x0A);
    Lcd_WriteData(0xA2);

    Lcd_WriteCmd(0xF2);      /* 关 3 gamma */
    Lcd_WriteData(0x00);

    Lcd_WriteCmd(0x26);      /* gamma 曲线 1 */
    Lcd_WriteData(0x01);

    Lcd_WriteCmd(0xE0);      /* 正 gamma */
    Lcd_WriteData(0x0F);
    Lcd_WriteData(0x31);
    Lcd_WriteData(0x2B);
    Lcd_WriteData(0x0C);
    Lcd_WriteData(0x0E);
    Lcd_WriteData(0x08);
    Lcd_WriteData(0x4E);
    Lcd_WriteData(0xF1);
    Lcd_WriteData(0x37);
    Lcd_WriteData(0x07);
    Lcd_WriteData(0x10);
    Lcd_WriteData(0x03);
    Lcd_WriteData(0x0E);
    Lcd_WriteData(0x09);
    Lcd_WriteData(0x00);

    Lcd_WriteCmd(0xE1);      /* 负 gamma */
    Lcd_WriteData(0x00);
    Lcd_WriteData(0x0E);
    Lcd_WriteData(0x14);
    Lcd_WriteData(0x03);
    Lcd_WriteData(0x11);
    Lcd_WriteData(0x07);
    Lcd_WriteData(0x31);
    Lcd_WriteData(0xC1);
    Lcd_WriteData(0x48);
    Lcd_WriteData(0x08);
    Lcd_WriteData(0x0F);
    Lcd_WriteData(0x0C);
    Lcd_WriteData(0x31);
    Lcd_WriteData(0x36);
    Lcd_WriteData(0x0F);

    Lcd_WriteCmd(0x3A);      /* 像素格式：16 位 RGB565 */
    Lcd_WriteData(0x55);

    Lcd_WriteCmd(0x36);      /* 扫描方向 */
    Lcd_WriteData((uint16_t)(0x08U | (LCD_SCAN_MODE << 5)));

    Lcd_WriteCmd(0x11);      /* 退出睡眠 */
    Lcd_DelayMs(120);

    Lcd_WriteCmd(0x29);      /* 开显示 */
}

uint16_t Lcd_ReadId(void)
{
    uint16_t d1, d2, d3;

    Lcd_WriteCmd(0x04);      /* Read Display Identification Information */
    d1 = Lcd_ReadData();     /* 第一个字节常常无效 */
    d2 = Lcd_ReadData();
    d3 = Lcd_ReadData();

    (void)d1;
    return (uint16_t)(((d2 & 0x00FFU) << 8) | (d3 & 0x00FFU));
}

void Lcd_Init(void)
{
    Lcd_GpioConfig();
    Lcd_FsmcConfig();

    /* 硬复位 */
    LCD_RST_LOW();
    Lcd_DelayMs(10);
    LCD_RST_HIGH();
    Lcd_DelayMs(120);

    Lcd_RegConfig();

    LCD_BK_ON();             /* 点背光 */
    Lcd_Clear(C_BG);

    Lcd_LogId(Lcd_ReadId());
}

/*============================== 五、绘图 ==================================*/

static void Lcd_SetWindow(uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
    Lcd_WriteCmd(0x2A);
    Lcd_WriteData(x);
    Lcd_WriteData((uint16_t)(x + w - 1U));

    Lcd_WriteCmd(0x2B);
    Lcd_WriteData(y);
    Lcd_WriteData((uint16_t)(y + h - 1U));

    Lcd_WriteCmd(0x2C);
}

void Lcd_Clear(uint16_t color)
{
    uint32_t n;

    Lcd_SetWindow(0, 0, LCD_W, LCD_H);
    for (n = 0UL; n < (uint32_t)LCD_W * LCD_H; n++)
    {
        LCD_RAM = color;
    }
}

void Lcd_FillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    uint32_t n;

    if ((x >= LCD_W) || (y >= LCD_H) || (w == 0U) || (h == 0U))
    {
        return;
    }
    if ((x + w) > LCD_W)
    {
        w = (uint16_t)(LCD_W - x);
    }
    if ((y + h) > LCD_H)
    {
        h = (uint16_t)(LCD_H - y);
    }

    Lcd_SetWindow(x, y, w, h);
    for (n = 0UL; n < (uint32_t)w * h; n++)
    {
        LCD_RAM = color;
    }
}

void Lcd_DrawPixel(uint16_t x, uint16_t y, uint16_t color)
{
    if ((x >= LCD_W) || (y >= LCD_H))
    {
        return;
    }
    Lcd_SetWindow(x, y, 1, 1);
    LCD_RAM = color;
}

void Lcd_DrawRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    Lcd_FillRect(x, y, w, 1, color);
    Lcd_FillRect(x, (uint16_t)(y + h - 1U), w, 1, color);
    Lcd_FillRect(x, y, 1, h, color);
    Lcd_FillRect((uint16_t)(x + w - 1U), y, 1, h, color);
}

/*============================== 六、字模 ==================================*/
/* 0~9：16x24 点阵，每行 2 字节，共 48 字节 */
static const unsigned char s_digit[10][48] =
{
    /* 0 */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0xE0,0x07,0xF0,0x0E,0x38,0x0E,0x38,0x1C,0x18,0x1C,0x1C,0x1C,0x1C,0x1C,0x1C,0x1C,0x1C,0x1C,0x1C,0x1C,0x1C,0x1C,0x18,0x0C,0x18,0x0E,0x38,0x0F,0x78,0x07,0xF0,0x01,0xE0,0x00,0x00,0x00,0x00,0x00,0x00},
    /* 1 */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x40,0x00,0xE0,0x01,0xE0,0x03,0xE0,0x07,0xE0,0x04,0xE0,0x00,0xE0,0x00,0xE0,0x00,0xE0,0x00,0xE0,0x00,0xE0,0x00,0xE0,0x00,0xE0,0x00,0xE0,0x00,0xE0,0x00,0xE0,0x00,0xE0,0x00,0x00,0x00,0x00,0x00,0x00},
    /* 2 */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0xE0,0x07,0xF0,0x0E,0x38,0x1C,0x18,0x18,0x18,0x00,0x18,0x00,0x38,0x00,0x30,0x00,0x70,0x00,0xE0,0x01,0xC0,0x01,0x80,0x03,0x80,0x07,0x00,0x0E,0x00,0x1F,0xFC,0x1F,0xF8,0x00,0x00,0x00,0x00,0x00,0x00},
    /* 3 */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0xE0,0x07,0xF0,0x0E,0x38,0x1C,0x38,0x08,0x38,0x00,0x38,0x00,0x70,0x01,0xE0,0x01,0xF0,0x00,0x78,0x00,0x38,0x00,0x18,0x18,0x18,0x1C,0x38,0x0E,0x78,0x0F,0xF0,0x03,0xC0,0x00,0x00,0x00,0x00,0x00,0x00},
    /* 4 */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x20,0x00,0x70,0x00,0xF0,0x00,0xF0,0x01,0xF0,0x03,0xF0,0x03,0x70,0x06,0x70,0x0E,0x70,0x0C,0x70,0x18,0x70,0x38,0x70,0x3F,0xFC,0x3F,0xFC,0x00,0x70,0x00,0x70,0x00,0x70,0x00,0x00,0x00,0x00,0x00,0x00},
    /* 5 */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0F,0xF8,0x0F,0xF0,0x0C,0x00,0x1C,0x00,0x1C,0x00,0x1F,0xC0,0x1F,0xF0,0x1C,0x70,0x10,0x38,0x00,0x38,0x00,0x38,0x00,0x38,0x38,0x38,0x38,0x78,0x1F,0xF0,0x0F,0xE0,0x03,0x80,0x00,0x00,0x00,0x00},
    /* 6 */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0xC0,0x01,0x80,0x03,0x80,0x07,0x00,0x06,0x00,0x0E,0x00,0x0F,0xC0,0x1F,0xF0,0x3C,0x70,0x38,0x38,0x38,0x38,0x38,0x38,0x38,0x38,0x38,0x38,0x1C,0x70,0x1F,0xE0,0x07,0xC0,0x00,0x00,0x00,0x00,0x00,0x00},
    /* 7 */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x3F,0xF8,0x3F,0xFC,0x3F,0xF8,0x00,0x38,0x00,0x70,0x00,0x70,0x00,0xE0,0x00,0xE0,0x01,0xC0,0x01,0xC0,0x01,0x80,0x03,0x80,0x03,0x80,0x03,0x00,0x07,0x00,0x07,0x00,0x07,0x00,0x06,0x00,0x00,0x00,0x00,0x00},
    /* 8 */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0xE0,0x07,0xF0,0x0E,0x38,0x1C,0x18,0x1C,0x18,0x0C,0x38,0x0E,0x38,0x07,0xF0,0x0F,0xF0,0x1E,0x38,0x1C,0x18,0x1C,0x1C,0x1C,0x1C,0x1C,0x18,0x1E,0x78,0x0F,0xF0,0x03,0xE0,0x00,0x00,0x00,0x00,0x00,0x00},
    /* 9 */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0xE0,0x07,0xF0,0x0E,0x38,0x1C,0x1C,0x1C,0x1C,0x1C,0x1C,0x1C,0x1C,0x1C,0x38,0x0E,0x78,0x0F,0xF0,0x03,0xF0,0x00,0xE0,0x00,0xE0,0x01,0xC0,0x01,0xC0,0x03,0x80,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
};

/* 24x24 汉字点阵，每行 3 字节，共 72 字节 */
typedef struct
{
    uint16_t      code;
    unsigned char bits[72];
} CjkGlyph;

static const CjkGlyph s_cjk[11] =
{
    { 0x80E1, {0x00,0x00,0x00,0x00,0x00,0x00,0x06,0x00,0x00,0x06,0x07,0xF0,0x06,0x0F,0xF8,0x06,0x0C,0x18,0x7F,0xEC,0x18,0x7F,0xEC,0x18,0x06,0x0F,0xF8,0x06,0x0F,0xF8,0x06,0x0C,0x18,0x06,0x0C,0x18,0x3F,0xCC,0x18,0x30,0xCF,0xF8,0x30,0xCF,0xF8,0x30,0xCC,0x18,0x30,0xCC,0x18,0x3F,0xCC,0x18,0x3F,0xD8,0x18,0x30,0xD8,0x18,0x30,0x30,0x38,0x00,0x60,0xF0,0x00,0x60,0x40,0x00,0x00,0x00} },
    { 0x660A, {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0F,0xFF,0xE0,0x0C,0x00,0x60,0x0C,0x00,0x60,0x0F,0xFF,0xE0,0x0C,0x00,0x60,0x0C,0x00,0x60,0x0F,0xFF,0xE0,0x0F,0xFF,0xE0,0x00,0x00,0x00,0x1F,0xFF,0xF0,0x1F,0xFF,0xF0,0x00,0x30,0x00,0x00,0x30,0x00,0x7F,0xFF,0xFC,0x7F,0xFF,0xFC,0x00,0x6C,0x00,0x00,0xCE,0x00,0x03,0x87,0x80,0x1F,0x01,0xFC,0x3C,0x00,0x7C,0x00,0x00,0x00} },
    { 0x5B87, {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x30,0x00,0x00,0x30,0x00,0x00,0x38,0x00,0x3F,0xFF,0xF8,0x3F,0xFF,0xF8,0x30,0x00,0x18,0x30,0x00,0x18,0x0F,0xFF,0xE0,0x07,0xFF,0xC0,0x00,0x38,0x00,0x00,0x38,0x00,0x00,0x38,0x00,0x7F,0xFF,0xFC,0x3F,0xFF,0xF8,0x00,0x38,0x00,0x00,0x38,0x00,0x00,0x38,0x00,0x00,0x38,0x00,0x00,0x38,0x00,0x00,0xF0,0x00,0x00,0xF0,0x00,0x00,0x00,0x00} },
    { 0x89E6, {0x00,0x00,0x00,0x00,0x00,0x00,0x04,0x00,0x80,0x0C,0x00,0x80,0x0F,0xC0,0x80,0x1F,0xC0,0x80,0x31,0x87,0xF8,0x71,0x8F,0xF8,0x7F,0xEC,0x98,0x1F,0xEC,0x98,0x1B,0x6C,0x98,0x1B,0x6C,0x98,0x1F,0xEC,0x98,0x1B,0x6F,0xF8,0x13,0x6F,0xF8,0x1F,0xEC,0x88,0x1F,0xEC,0x80,0x33,0x60,0x98,0x33,0x60,0x88,0x33,0x60,0x9C,0x33,0x6F,0xFC,0x60,0xEF,0x0C,0x20,0xC0,0x04,0x00,0x00,0x00} },
    { 0x6478, {0x00,0x00,0x00,0x00,0x00,0x00,0x0C,0x0C,0x40,0x0C,0x0C,0xC0,0x0C,0x7F,0xF8,0x0C,0xFF,0xFC,0x0C,0x0C,0xC0,0x7F,0x0C,0xC0,0x7F,0x7F,0xF8,0x0C,0x60,0x18,0x0C,0x60,0x18,0x0D,0x7F,0xF8,0x0F,0x60,0x18,0x1E,0x7F,0xF8,0x7C,0x3F,0xF8,0x6C,0x03,0x00,0x0C,0xFF,0xFC,0x0C,0xFF,0xFC,0x0C,0x07,0x80,0x0C,0x0C,0xC0,0x0C,0x1C,0x70,0x3C,0xF0,0x3C,0x38,0xE0,0x0C,0x00,0x00,0x00} },
    { 0x8FD9, {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x08,0x00,0x10,0x0C,0x00,0x18,0x06,0x00,0x1C,0x02,0x00,0x0C,0xFF,0xF0,0x04,0xFF,0xF8,0x00,0x00,0xC0,0x00,0x20,0xC0,0x3C,0x70,0xC0,0x3E,0x1D,0x80,0x06,0x0F,0x80,0x06,0x07,0x00,0x06,0x07,0x80,0x06,0x0F,0xC0,0x06,0x1C,0xE0,0x06,0x78,0x70,0x06,0xE0,0x30,0x0E,0x40,0x00,0x3F,0x80,0x00,0x70,0xFF,0xF8,0x20,0x3F,0xF8,0x00,0x00,0x00} },
    { 0x91CC, {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0F,0xFF,0xF8,0x0F,0xFF,0xF8,0x0E,0x1C,0x18,0x0E,0x1C,0x18,0x0E,0x1C,0x18,0x0F,0xFF,0xF8,0x0F,0xFF,0xF8,0x0E,0x1C,0x18,0x0E,0x1C,0x18,0x0E,0x1C,0x18,0x0F,0xFF,0xF8,0x07,0xFF,0xF8,0x00,0x1C,0x00,0x00,0x1C,0x00,0x0F,0xFF,0xFC,0x0F,0xFF,0xFC,0x00,0x1C,0x00,0x00,0x1C,0x00,0x00,0x1C,0x00,0x3F,0xFF,0xFF,0x3F,0xFF,0xFF} },
    { 0x5750, {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x18,0x00,0x00,0x18,0x00,0x00,0x18,0x00,0x07,0x18,0x70,0x06,0x18,0x60,0x06,0x18,0x60,0x0E,0x18,0xE0,0x0F,0x18,0xF0,0x1F,0x99,0xF8,0x19,0xD9,0x9C,0x38,0xDB,0x8E,0x30,0x1B,0x04,0x00,0x18,0x00,0x00,0x18,0x00,0x0F,0xFF,0xF8,0x0F,0xFF,0xF8,0x00,0x18,0x00,0x00,0x18,0x00,0x00,0x18,0x00,0x00,0x18,0x00,0x7F,0xFF,0xFE,0x30,0x00,0x04} },
    { 0x6807, {0x00,0x00,0x00,0x00,0x00,0x00,0x04,0x00,0x00,0x0C,0x3F,0xF0,0x0C,0x3F,0xF8,0x0C,0x00,0x00,0x0C,0x00,0x00,0x7F,0x80,0x00,0x7F,0x80,0x00,0x0C,0x7F,0xFC,0x0C,0x7F,0xFC,0x0F,0x03,0x80,0x1F,0x83,0x80,0x1D,0x83,0x80,0x3D,0x9B,0xB0,0x3C,0x1B,0xB0,0x6C,0x33,0x98,0x4C,0x33,0x9C,0x0C,0x63,0x8C,0x0C,0x63,0x8C,0x0C,0x43,0x00,0x0C,0x0F,0x00,0x0C,0x0E,0x00,0x00,0x00,0x00} },
    { 0x6E05, {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x06,0x00,0x10,0x06,0x00,0x18,0xFF,0xF8,0x0E,0xFF,0xF8,0x04,0x06,0x00,0x00,0xFF,0xF8,0x00,0x7F,0xF0,0x70,0x06,0x00,0x3D,0xFF,0xFC,0x08,0x00,0x00,0x00,0x7F,0xE0,0x00,0x7F,0xF0,0x00,0x60,0x30,0x06,0x7F,0xF0,0x0C,0x7F,0xF0,0x0C,0x60,0x30,0x18,0x7F,0xF0,0x18,0x7F,0xF0,0x30,0x60,0x30,0x30,0x60,0x70,0x00,0x60,0x60,0x00,0x00,0x00} },
    { 0x9664, {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x06,0x00,0x3F,0x86,0x00,0x3F,0x0F,0x00,0x33,0x0D,0x80,0x33,0x18,0xC0,0x32,0x30,0xE0,0x36,0x70,0x78,0x36,0xFF,0xD8,0x36,0x42,0x00,0x32,0x02,0x00,0x33,0x02,0x00,0x31,0x7F,0xF0,0x31,0x62,0x10,0x33,0x02,0x00,0x3F,0x32,0x40,0x36,0x32,0x60,0x30,0x62,0x30,0x30,0xC2,0x18,0x30,0x8E,0x10,0x30,0x0E,0x00,0x20,0x08,0x00,0x00,0x00,0x00} },
};
/*============================== 七、文字显示 ==============================*/

static const unsigned char *Lcd_CjkBits(uint16_t code)
{
    uint8_t i;

    for (i = 0U; i < (uint8_t)(sizeof(s_cjk) / sizeof(s_cjk[0])); i++)
    {
        if (s_cjk[i].code == code)
        {
            return s_cjk[i].bits;
        }
    }
    return 0;
}

void Lcd_ShowCjk(const uint16_t *codes, uint8_t n, uint16_t x, uint16_t y,
                 uint16_t fg, uint16_t bg)
{
    uint8_t  k, r, c;
    uint16_t bit;
    const unsigned char *p;

    for (k = 0U; k < n; k++)
    {
        p = Lcd_CjkBits(codes[k]);
        if (p == 0)
        {
            Lcd_FillRect((uint16_t)(x + k * 24U), y, 24, 24, bg);
            continue;
        }

        Lcd_SetWindow((uint16_t)(x + k * 24U), y, 24, 24);
        for (r = 0U; r < 24U; r++)
        {
            for (c = 0U; c < 24U; c++)
            {
                bit = (uint16_t)((p[r * 3U + (c >> 3)] >> (7U - (c & 7U))) & 0x01U);
                LCD_RAM = (bit != 0U) ? fg : bg;
            }
        }
    }
}

void Lcd_ShowDigits(const char *s, uint16_t x, uint16_t y, uint16_t fg, uint16_t bg)
{
    uint8_t  k, r, c;
    uint16_t bit;
    const unsigned char *p;

    for (k = 0U; s[k] != '\0'; k++)
    {
        if ((s[k] < '0') || (s[k] > '9'))
        {
            continue;
        }
        p = s_digit[s[k] - '0'];

        Lcd_SetWindow((uint16_t)(x + k * 16U), y, 16, 24);
        for (r = 0U; r < 24U; r++)
        {
            for (c = 0U; c < 16U; c++)
            {
                bit = (uint16_t)((p[r * 2U + (c >> 3)] >> (7U - (c & 7U))) & 0x01U);
                LCD_RAM = (bit != 0U) ? fg : bg;
            }
        }
    }
}

/*============================== 八、触摸（XPT2046） ========================*/

#define TP_CH_X          0x90U      /* 测 X 方向电压 */
#define TP_CH_Y          0xD0U      /* 测 Y 方向电压 */
#define TP_SAMPLE        10U        /* 每次采 10 次，去掉最大最小再平均 */

/* 扫描模式 6 的校准系数（野火默认值，不准就微调这 6 个数） */
#define TP_KX_X          (-0.001848f)
#define TP_KX_Y          ( 0.066984f)
#define TP_KX_C          (-12.807136f)
#define TP_KY_X          (-0.084858f)
#define TP_KY_Y          (-0.000805f)
#define TP_KY_C          ( 333.395386f)

void Touch_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOE | RCC_APB2Periph_GPIOD, ENABLE);

    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;

    GPIO_InitStructure.GPIO_Pin = TP_CLK_PIN | TP_MOSI_PIN;
    GPIO_Init(GPIOE, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin = TP_CS_PIN;
    GPIO_Init(GPIOD, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_InitStructure.GPIO_Pin  = TP_MISO_PIN | TP_IRQ_PIN;
    GPIO_Init(GPIOE, &GPIO_InitStructure);

    TP_CS_HIGH();
    TP_CLK_LOW();
    TP_MOSI_LOW();
}

/* 发 8 位命令（下降沿输出，上升沿被芯片锁存） */
static void TP_WriteCmd(uint8_t cmd)
{
    uint8_t i;

    for (i = 0U; i < 8U; i++)
    {
        if (((cmd >> (7U - i)) & 0x01U) != 0U)
        {
            TP_MOSI_HIGH();
        }
        else
        {
            TP_MOSI_LOW();
        }
        Lcd_DelayUs(1);
        TP_CLK_HIGH();
        Lcd_DelayUs(1);
        TP_CLK_LOW();
        Lcd_DelayUs(1);
    }
}

/* 读 12 位 ADC 值 */
static uint16_t TP_ReadAdc(uint8_t cmd)
{
    uint16_t value = 0U;
    uint8_t  i;

    TP_CS_LOW();
    Lcd_DelayUs(2);

    TP_WriteCmd(cmd);

    /* 命令后再补一个高电平，随后 12 位数据在下降沿读取 */
    TP_CLK_HIGH();
    Lcd_DelayUs(1);

    for (i = 0U; i < 12U; i++)
    {
        TP_CLK_LOW();
        Lcd_DelayUs(1);
        value <<= 1;
        if (TP_MISO() != Bit_RESET)
        {
            value |= 0x0001U;
        }
        TP_CLK_HIGH();
        Lcd_DelayUs(1);
    }

    TP_CS_HIGH();
    Lcd_DelayUs(2);
    return (uint16_t)(value & 0x0FFFU);
}

/* 采 10 次，排序后去掉最大最小，中间 8 个求平均 */
static uint16_t TP_Filter(uint8_t channel)
{
    uint16_t v[TP_SAMPLE];
    uint8_t  i, j;
    uint16_t tmp;
    uint32_t sum = 0UL;

    for (i = 0U; i < TP_SAMPLE; i++)
    {
        v[i] = TP_ReadAdc(channel);
    }

    for (i = 0U; i < (TP_SAMPLE - 1U); i++)
    {
        for (j = 0U; j < (TP_SAMPLE - 1U - i); j++)
        {
            if (v[j] > v[j + 1U])
            {
                tmp      = v[j];
                v[j]     = v[j + 1U];
                v[j + 1U] = tmp;
            }
        }
    }

    for (i = 1U; i < (TP_SAMPLE - 1U); i++)
    {
        sum += v[i];
    }
    return (uint16_t)(sum / (TP_SAMPLE - 2U));
}

uint8_t Touch_Detect(void)
{
    static uint8_t state = 0U;      /* 0 释放 1 等待 2 按下 */
    static uint8_t count = 0U;

    uint8_t pressed = (TP_IRQ() == Bit_RESET) ? 1U : 0U;

    switch (state)
    {
        case 0U:
            if (pressed != 0U)
            {
                state = 1U;
                count = 0U;
            }
            break;

        case 1U:
            if (pressed != 0U)
            {
                count++;
                if (count >= 2U)
                {
                    state = 2U;
                }
            }
            else
            {
                state = 0U;
            }
            break;

        default:
            if (pressed == 0U)
            {
                state = 0U;
            }
            break;
    }

    return (uint8_t)((state == 2U) ? 1U : 0U);
}

uint8_t Touch_GetPoint(uint16_t *x, uint16_t *y)
{
    int16_t  raw_x, raw_y;
    float    fx, fy;

    raw_x = (int16_t)TP_Filter(TP_CH_X);
    raw_y = (int16_t)TP_Filter(TP_CH_Y);

    /* 原始值明显不合理就丢掉 */
    if ((raw_x < 100) || (raw_x > 4000) || (raw_y < 100) || (raw_y > 4000))
    {
        return 0U;
    }

    fx = TP_KX_X * (float)raw_x + TP_KX_Y * (float)raw_y + TP_KX_C;
    fy = TP_KY_X * (float)raw_x + TP_KY_Y * (float)raw_y + TP_KY_C;

    if (fx < 0.0f)
    {
        fx = 0.0f;
    }
    if (fx > (float)(LCD_W - 1))
    {
        fx = (float)(LCD_W - 1);
    }
    if (fy < 0.0f)
    {
        fy = 0.0f;
    }
    if (fy > (float)(LCD_H - 1))
    {
        fy = (float)(LCD_H - 1);
    }

    *x = (uint16_t)fx;
    *y = (uint16_t)fy;
    return 1U;
}

/*============================== 九、界面 ==================================*/

#define NAME_Y           36U
#define NUM_Y            78U
#define HINT_Y           116U
#define CANVAS_X         8U
#define CANVAS_Y         152U
#define CANVAS_W         224U
#define CANVAS_H         96U
#define COORD_Y          258U
#define BTN_X            60U
#define BTN_Y            286U
#define BTN_W            120U
#define BTN_H            28U

static void Ui_DrawCanvas(void)
{
    Lcd_FillRect(CANVAS_X, CANVAS_Y, CANVAS_W, CANVAS_H, C_PANEL);
    Lcd_DrawRect((uint16_t)(CANVAS_X - 2U), (uint16_t)(CANVAS_Y - 2U),
                 (uint16_t)(CANVAS_W + 4U), (uint16_t)(CANVAS_H + 4U), C_WHITE);
}

static void Ui_ShowCoord(uint16_t px, uint16_t py)
{
    char buf[4];

    buf[0] = (char)('0' + (px / 100U));
    buf[1] = (char)('0' + ((px / 10U) % 10U));
    buf[2] = (char)('0' + (px % 10U));
    buf[3] = '\0';
    Lcd_ShowDigits(buf, 64, COORD_Y, C_GREEN, C_BG);

    buf[0] = (char)('0' + (py / 100U));
    buf[1] = (char)('0' + ((py / 10U) % 10U));
    buf[2] = (char)('0' + (py % 10U));
    buf[3] = '\0';
    Lcd_ShowDigits(buf, 124, COORD_Y, C_GREEN, C_BG);
}

static void Ui_DrawAll(void)
{
    static const uint16_t s_name[3]  = { 0x80E1, 0x660A, 0x5B87 };   /* 胡昊宇 */
    static const uint16_t s_hint[4]  = { 0x89E6, 0x6478, 0x8FD9, 0x91CC }; /* 触摸这里 */
    static const uint16_t s_label[2] = { 0x5750, 0x6807 };           /* 坐标 */
    static const uint16_t s_btn[2]   = { 0x6E05, 0x9664 };           /* 清除 */

    Lcd_Clear(C_BG);
    Lcd_FillRect(0, 0, LCD_W, 6, C_BLUE);

    Lcd_DrawRect(60, 32, 120, 32, C_GRAY);
    Lcd_ShowCjk(s_name, 3, 84, NAME_Y, C_WHITE, C_BG);

    Lcd_ShowDigits("249051191051", 24, NUM_Y, C_CYAN, C_BG);

    Lcd_ShowCjk(s_hint, 4, 72, HINT_Y, C_YELLOW, C_BG);

    Ui_DrawCanvas();

    Lcd_ShowCjk(s_label, 2, 8, COORD_Y, C_WHITE, C_BG);
    Ui_ShowCoord(0, 0);
    Lcd_FillRect(118, (uint16_t)(COORD_Y + 4U), 2, 16, C_GRAY);

    Lcd_FillRect(BTN_X, BTN_Y, BTN_W, BTN_H, C_BTN);
    Lcd_DrawRect(BTN_X, BTN_Y, BTN_W, BTN_H, C_WHITE);
    Lcd_ShowCjk(s_btn, 2, 96, (uint16_t)(BTN_Y + 2U), C_WHITE, C_BTN);
}

void Lcd_Task(void *argument)
{
    uint16_t px = 0U, py = 0U;
    uint16_t last_x = 0xFFFFU, last_y = 0xFFFFU;

    (void)argument;

    Ui_DrawAll();

    for (;;)
    {
        if (Touch_Detect() != 0U)
        {
            if (Touch_GetPoint(&px, &py) != 0U)
            {
                /* 按“清除”按钮：把画板擦干净 */
                if ((px >= BTN_X) && (px < (BTN_X + BTN_W)) &&
                    (py >= BTN_Y) && (py < (BTN_Y + BTN_H)))
                {
                    Ui_DrawCanvas();
                    last_x = 0xFFFFU;
                    last_y = 0xFFFFU;
                }
                /* 在画板里：画点 + 更新坐标 */
                else if ((px >= (CANVAS_X + 2U)) && (px < (CANVAS_X + CANVAS_W - 2U)) &&
                         (py >= (CANVAS_Y + 2U)) && (py < (CANVAS_Y + CANVAS_H - 2U)))
                {
                    Lcd_FillRect((uint16_t)(px - 2U), (uint16_t)(py - 2U), 5, 5, C_RED);

                    if ((px != last_x) || (py != last_y))
                    {
                        Ui_ShowCoord(px, py);
                        last_x = px;
                        last_y = py;
                    }
                }
            }
        }
        else
        {
            last_x = 0xFFFFU;
            last_y = 0xFFFFU;
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
