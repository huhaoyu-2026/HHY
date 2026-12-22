/*==============================================================================
 * mpu.c —— MPU6050（GY-521 模块）读加速度 + 计步
 *
 * 通信：PB6/PB7 软件模拟 I2C（开漏输出，靠板载 4.7k 上拉和模块上拉）
 *       这两个脚上还挂着板载 EEPROM AT24C02（地址 0x50），MPU6050 是 0x68，
 *       地址不同，共用一条总线没有冲突。
 *
 * 计步思路（纯整数运算，不用浮点）：
 *   1. 每次读 X/Y/Z 三个加速度，取 |x|+|y|+|z| 当作“加速度大小”（单位 LSB，1g≈16384）
 *   2. 再算一条很慢的基线（静止时≈1g），走动时加速度会明显高于基线
 *   3. 高于基线 +0.30g 记一步，回落到 +0.10g 才允许记下一步，250ms 内不重复计
 *   4. 每记一步就把新数字刷到液晶屏的“步数”位置
 *============================================================================*/
#include "mpu.h"
#include "dwt.h"
#include "lcd.h"
#include "FreeRTOS.h"
#include "task.h"

/*============================== 一、软件 I2C ===============================*/

#define SCL_HIGH()       GPIO_SetBits(GPIOB, GPIO_Pin_6)
#define SCL_LOW()        GPIO_ResetBits(GPIOB, GPIO_Pin_6)
#define SDA_HIGH()       GPIO_SetBits(GPIOB, GPIO_Pin_7)
#define SDA_LOW()        GPIO_ResetBits(GPIOB, GPIO_Pin_7)
#define SDA_READ()       GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_7)

#define MPU_ADDR_W       0xD0U      /* 0x68 << 1，写 */
#define MPU_ADDR_R       0xD1U      /* 0x68 << 1，读 */

/* 微秒忙等，和 main 里的 DWT 延时同一个思路 */
static void Mpu_DelayUs(uint32_t us)
{
    uint32_t start  = DWT->CYCCNT;
    uint32_t cycles = us * (SystemCoreClock / 1000000U);

    while ((DWT->CYCCNT - start) < cycles)
    {
    }
}

static void I2C_Start(void)
{
    SDA_HIGH();
    SCL_HIGH();
    Mpu_DelayUs(2);
    SDA_LOW();
    Mpu_DelayUs(2);
    SCL_LOW();
    Mpu_DelayUs(2);
}

static void I2C_Stop(void)
{
    SDA_LOW();
    Mpu_DelayUs(2);
    SCL_LOW();
    Mpu_DelayUs(2);
    SCL_HIGH();
    Mpu_DelayUs(2);
    SDA_HIGH();
    Mpu_DelayUs(2);
}

/* 发一个字节并读应答：返回 0 表示从机应答了 */
static uint8_t I2C_SendByte(uint8_t byte)
{
    uint8_t i;
    uint8_t ack;

    for (i = 0U; i < 8U; i++)
    {
        if ((byte & 0x80U) != 0U)
        {
            SDA_HIGH();
        }
        else
        {
            SDA_LOW();
        }
        byte <<= 1U;

        Mpu_DelayUs(1);
        SCL_HIGH();
        Mpu_DelayUs(2);
        SCL_LOW();
        Mpu_DelayUs(1);
    }

    SDA_HIGH();                 /* 释放 SDA，让从机拉低表示应答 */
    Mpu_DelayUs(1);
    SCL_HIGH();
    Mpu_DelayUs(1);
    ack = (SDA_READ() == Bit_RESET) ? 0U : 1U;
    Mpu_DelayUs(1);
    SCL_LOW();
    Mpu_DelayUs(1);

    return ack;
}

/* 读一个字节，ack=0 主机回 ACK，ack=1 主机回 NACK */
static uint8_t I2C_ReadByte(uint8_t ack)
{
    uint8_t i;
    uint8_t value = 0U;

    SDA_HIGH();

    for (i = 0U; i < 8U; i++)
    {
        value <<= 1U;
        SCL_HIGH();
        Mpu_DelayUs(2);
        if (SDA_READ() != Bit_RESET)
        {
            value |= 0x01U;
        }
        SCL_LOW();
        Mpu_DelayUs(2);
    }

    if (ack == 0U)
    {
        SDA_LOW();
    }
    else
    {
        SDA_HIGH();
    }
    Mpu_DelayUs(1);
    SCL_HIGH();
    Mpu_DelayUs(2);
    SCL_LOW();
    Mpu_DelayUs(1);
    SDA_HIGH();

    return value;
}

static uint8_t MPU_WriteReg(uint8_t reg, uint8_t value)
{
    I2C_Start();
    if (I2C_SendByte(MPU_ADDR_W) != 0U)
    {
        I2C_Stop();
        return 1U;
    }
    if (I2C_SendByte(reg) != 0U)
    {
        I2C_Stop();
        return 1U;
    }
    if (I2C_SendByte(value) != 0U)
    {
        I2C_Stop();
        return 1U;
    }
    I2C_Stop();
    return 0U;
}

static uint8_t MPU_ReadRegs(uint8_t reg, uint8_t *buf, uint8_t len)
{
    uint8_t i;

    I2C_Start();
    if (I2C_SendByte(MPU_ADDR_W) != 0U)
    {
        I2C_Stop();
        return 1U;
    }
    if (I2C_SendByte(reg) != 0U)
    {
        I2C_Stop();
        return 1U;
    }

    I2C_Start();
    if (I2C_SendByte(MPU_ADDR_R) != 0U)
    {
        I2C_Stop();
        return 1U;
    }

    for (i = 0U; i < len; i++)
    {
        buf[i] = I2C_ReadByte((uint8_t)((i == (uint8_t)(len - 1U)) ? 1U : 0U));
    }

    I2C_Stop();
    return 0U;
}

/* 往串口 1 打一行字（USART1 已在 main 里初始化） */
static void Mpu_Log(const char *s)
{
    while (*s != '\0')
    {
        while ((USART1->SR & USART_FLAG_TXE) == 0U)
        {
        }
        USART1->DR = (uint8_t)(*s++);
    }
}

/*============================== 二、初始化 ================================*/

uint8_t Mpu_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    uint8_t id = 0U;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

    /* PB6/PB7 开漏输出：写 1 时靠外部上拉变高，也能直接读回电平 */
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_OD;
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_6 | GPIO_Pin_7;
    GPIO_Init(GPIOB, &GPIO_InitStructure);

    SCL_HIGH();
    SDA_HIGH();
    Mpu_DelayUs(1000U);

    if (MPU_WriteReg(0x6B, 0x80U) != 0U)      /* 复位 */
    {
        return 1U;
    }
    Mpu_DelayUs(100000U);                     /* 等复位完成 */

    MPU_WriteReg(0x6B, 0x00U);                /* 唤醒 */
    MPU_WriteReg(0x19, 0x09U);                /* 采样率 100Hz */
    MPU_WriteReg(0x1A, 0x03U);                /* 低通滤波 44Hz */
    MPU_WriteReg(0x1C, 0x00U);                /* 量程 ±2g */
    MPU_WriteReg(0x1B, 0x00U);                /* 陀螺 ±250dps（计步用不到） */

    if (MPU_ReadRegs(0x75, &id, 1U) != 0U)    /* WHO_AM_I */
    {
        return 1U;
    }

    return (id == 0x68U) ? 0U : 2U;
}

/*============================== 三、计步任务 ==============================*/

#define STEP_SAMPLE_MS    20U         /* 20ms 采一次，1 秒 50 次 */
#define STEP_MIN_GAP_MS   250U        /* 两步之间至少隔 250ms */
#define STEP_HIGH_LSB     (16384L * 3L / 10L)   /* 高于基线 0.30g 算一步 */
#define STEP_LOW_LSB      (16384L * 1L / 10L)   /* 回落到 0.10g 才允许下一步 */

void Mpu_Task(void *argument)
{
    uint8_t  buf[6];
    int32_t  ax, ay, az, mag;
    int32_t  base;
    uint16_t steps = 0U;
    uint8_t  status;
    uint8_t  armed = 1U;
    uint32_t last_step;
    uint32_t now;

    (void)argument;

    status = Mpu_Init();

    if (status == 0U)
    {
        Mpu_Log("MPU6050 OK, counting steps\r\n");
        base = 16384L;
    }
    else
    {
        Mpu_Log((status == 1U) ? "MPU6050 not found (check PB6/PB7/3V3/GND)\r\n"
                               : "MPU6050 ID wrong (WHO_AM_I != 0x68)\r\n");
        base = 16384L;
    }

    if (status == 0U)
    {
        Lcd_UpdateSteps(0U);
    }

    last_step = xTaskGetTickCount();

    for (;;)
    {
        if (MPU_ReadRegs(0x3B, buf, 6U) == 0U)     /* 加速度 X/Y/Z 高 8 位在前 */
        {
            ax = (int32_t)(int16_t)(((uint16_t)buf[0] << 8) | buf[1]);
            ay = (int32_t)(int16_t)(((uint16_t)buf[2] << 8) | buf[3]);
            az = (int32_t)(int16_t)(((uint16_t)buf[4] << 8) | buf[5]);

            mag = ((ax < 0) ? -ax : ax) + ((ay < 0) ? -ay : ay) + ((az < 0) ? -az : az);

            /* 慢速基线，时间常数约 1 秒多；静止时 mag 约等于 1g */
            base = base - (base >> 6) + (mag >> 6);

            if ((armed != 0U) && ((mag - base) > STEP_HIGH_LSB))
            {
                now = xTaskGetTickCount();
                if ((now - last_step) >= pdMS_TO_TICKS(STEP_MIN_GAP_MS))
                {
                    steps++;
                    last_step = now;

                    if (status == 0U)
                    {
                        Lcd_UpdateSteps(steps);
                    }
                }
                armed = 0U;
            }
            else if (armed == 0U)
            {
                /* 回落了，或者已经过了 2 秒还没回落，都重新武装，避免卡死 */
                if (((mag - base) < STEP_LOW_LSB) ||
                    ((xTaskGetTickCount() - last_step) >= pdMS_TO_TICKS(2000U)))
                {
                    armed = 1U;
                }
            }
        }

        vTaskDelay(pdMS_TO_TICKS(STEP_SAMPLE_MS));
    }
}
