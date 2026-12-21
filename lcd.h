/*==============================================================================
 * lcd.h —— 野火指南者 3.2 寸液晶（ILI9341）+ 电阻触摸（XPT2046）
 *
 * 屏：ILI9341，240x320，RGB565，8080 并口，用 FSMC 的 NE1/A16 生成时序
 * 触摸：XPT2046，GPIO 软件模拟 SPI
 *============================================================================*/
#ifndef __LCD_H
#define __LCD_H

#include "stm32f10x.h"

/* 屏幕分辨率（竖屏） */
#define LCD_W               240
#define LCD_H               320

/* RGB565 常用颜色 */
#define C_BLACK             0x0000
#define C_WHITE             0xFFFF
#define C_RED               0xF800
#define C_GREEN             0x07E0
#define C_BLUE              0x001F
#define C_YELLOW            0xFFE0
#define C_CYAN              0x07FF
#define C_GRAY              0x8410
#define C_BG                0x0841      /* 背景：深蓝黑 */
#define C_PANEL             0x2124      /* 画板底色 */
#define C_BTN               0x3186      /* 按钮底色 */

/* ---- 液晶 ---- */
void     Lcd_Init(void);
uint16_t Lcd_ReadId(void);
void     Lcd_Clear(uint16_t color);
void     Lcd_FillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void     Lcd_DrawRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void     Lcd_DrawPixel(uint16_t x, uint16_t y, uint16_t color);

/* 显示 24x24 汉字：codes 是 Unicode 码点数组 */
void     Lcd_ShowCjk(const uint16_t *codes, uint8_t n, uint16_t x, uint16_t y,
                     uint16_t fg, uint16_t bg);
/* 显示 16x24 数字串，只认 '0'~'9' */
void     Lcd_ShowDigits(const char *s, uint16_t x, uint16_t y, uint16_t fg, uint16_t bg);

/* 刷新底部步数那一行（4 位数字） */
void     Lcd_UpdateSteps(uint16_t steps);

/* ---- 触摸 ---- */
void     Touch_Init(void);
uint8_t  Touch_Detect(void);                        /* 10ms 调一次，1=按下 */
uint8_t  Touch_GetPoint(uint16_t *x, uint16_t *y);  /* 1=取到坐标 */

/* ---- FreeRTOS 任务 ---- */
void     Lcd_Task(void *argument);

#endif
