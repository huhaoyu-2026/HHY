#include "beep.h"
#include "delay.h"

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

    BEEP_OFF;   /* 默认关闭蜂鸣器 */

    /* SOS 节拍处理挂到 SysTick 的 1ms 回调上；
     * delay 模块不再直接调用 beep，未用蜂鸣器时可不编译本文件 */
    (void)Delay_AddTickCallback(Beep_SosTick);
}

/* 打开蜂鸣器 */
void Beep_On(void)
{
    BEEP_ON;
}

/* 关闭蜂鸣器 */
void Beep_Off(void)
{
    BEEP_OFF;
}

/* ================= 阻塞式点 / 划（调试用） ================= */

/* 点信号 “.”：响 1 单位，停 1 单位 */
void Beep_Dot(uint16_t unit_ms)
{
    Beep_On();
    Delay_a(unit_ms);
    Beep_Off();
    Delay_a(unit_ms);      /* 元素之间的 1 单位间隔 */
}

/* 划信号 “-”：响 3 单位，停 1 单位 */
void Beep_Dash(uint16_t unit_ms)
{
    Beep_On();
    Delay_a((uint32_t)unit_ms * 3U);
    Beep_Off();
    Delay_a(unit_ms);      /* 元素之间的 1 单位间隔 */
}

/* ================= 中断驱动的 SOS 状态机 =================
 * 把一组 SOS 拆成 9 个“响 + 停”元素，每个元素按“单位”计时，
 * 1 单位 = unit_ms 毫秒。SysTick 每 1ms 进一次中断，
 * 中断里只做计数递减和 GPIO 翻转，不阻塞、不等待。
 *
 * 时序（u = 单位）：
 *   . 响1u 停1u | . 响1u 停1u | . 响1u 停3u   <- S，末尾补成字母间隔
 *   - 响3u 停1u | - 响3u 停1u | - 响3u 停3u   <- O
 *   . 响1u 停1u | . 响1u 停1u | . 响1u 停7u   <- S，末尾为组间隔
 *   一轮共 34u（150ms 节拍约 5.1s），结束后无缝重复
 * ======================================================== */
typedef struct
{
    uint8_t on_u;    /* 响的持续单位数 */
    uint8_t off_u;   /* 其后的静音单位数 */
} SosElem_t;

static const SosElem_t s_sos_table[] =
{
    {1U, 1U}, {1U, 1U}, {1U, 3U},      /* S：三短 */
    {3U, 1U}, {3U, 1U}, {3U, 3U},      /* O：三长 */
    {1U, 1U}, {1U, 1U}, {1U, 7U}       /* S：三短 + 组间隔 */
};

#define SOS_ELEM_COUNT   (sizeof(s_sos_table) / sizeof(s_sos_table[0]))

/* 中断与主循环共享的变量，必须 volatile */
static volatile uint8_t  s_sos_run     = 0U;
static volatile uint8_t  s_sos_phase   = 0U;    /* 0 = 响阶段，1 = 停阶段 */
static volatile uint8_t  s_sos_idx     = 0U;    /* 当前元素下标 */
static volatile uint16_t s_sos_unit_ms = BEEP_SOS_UNIT_MS;
static volatile uint16_t s_sos_cnt     = 0U;    /* 当前阶段剩余毫秒 */

/* 启动 SOS：立即返回，之后由中断推进 */
void Beep_SosStart(uint16_t unit_ms)
{
    if (unit_ms == 0U)
    {
        unit_ms = BEEP_SOS_UNIT_MS;
    }

    s_sos_unit_ms = unit_ms;
    s_sos_idx     = 0U;
    s_sos_phase   = 0U;

    /* 直接进入第一个元素的响阶段 */
    Beep_On();
    s_sos_cnt = (uint16_t)((uint16_t)s_sos_table[0].on_u * unit_ms);
    s_sos_run = 1U;
}

/* 停止 SOS 并关闭蜂鸣器 */
void Beep_SosStop(void)
{
    s_sos_run = 0U;
    Beep_Off();
}

/* 查询是否正在播放 */
uint8_t Beep_SosIsRunning(void)
{
    return s_sos_run;
}

/* 1ms 节拍处理：放在 SysTick_Handler 里调用 */
void Beep_SosTick(void)
{
    if (s_sos_run == 0U)
    {
        return;
    }

    /* 当前阶段未结束：只递减计数 */
    if (s_sos_cnt > 0U)
    {
        s_sos_cnt--;
        if (s_sos_cnt > 0U)
        {
            return;
        }
    }

    if (s_sos_phase == 0U)
    {
        /* 响阶段结束 -> 进入静音阶段 */
        Beep_Off();
        s_sos_cnt   = (uint16_t)((uint16_t)s_sos_table[s_sos_idx].off_u * s_sos_unit_ms);
        s_sos_phase = 1U;
    }
    else
    {
        /* 静音阶段结束 -> 下一个元素开始响 */
        s_sos_idx++;
        if (s_sos_idx >= SOS_ELEM_COUNT)
        {
            s_sos_idx = 0U;          /* 一轮结束，无缝重复 */
        }

        Beep_On();
        s_sos_cnt   = (uint16_t)((uint16_t)s_sos_table[s_sos_idx].on_u * s_sos_unit_ms);
        s_sos_phase = 0U;
    }
}