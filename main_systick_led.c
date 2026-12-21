/**
  ******************************************************************************
  * @file    main_systick_led.c
  * @brief   SysTick 定时 500 ms，按 红-绿-蓝-红绿-红蓝-绿蓝-红绿蓝 循环，K1 控制启停
  * @note    硬件：野火指南者
  *            RGB：PB5 红、PB0 绿、PB1 蓝（共阳极，低电平点亮），使用工程已有 bsp_led.c/.h
  *            K1：PA0（4.7K 下拉，按下接 3V3），上电自动识别松开电平
  ******************************************************************************
  */

#include "stm32f10x.h"
#include "bsp_led.h"
#include "bsp_systick.h"

#define LED_STEP_MS      500U        /* 每种颜色保持 500 ms */

/* 颜色掩码：bit0 红、bit1 绿、bit2 蓝 */
#define COLOR_R          0x01U
#define COLOR_G          0x02U
#define COLOR_B          0x04U

static const uint8_t s_colors[] =
{
    COLOR_R,                 /* 红 */
    COLOR_G,                 /* 绿 */
    COLOR_B,                 /* 蓝 */
    COLOR_R | COLOR_G,       /* 红绿 */
    COLOR_R | COLOR_B,       /* 红蓝 */
    COLOR_G | COLOR_B,       /* 绿蓝 */
    COLOR_R | COLOR_G | COLOR_B,  /* 红绿蓝 */
};

#define COLOR_NUM   (sizeof(s_colors) / sizeof(s_colors[0]))

static uint8_t g_key_idle = 1U;      /* K1 上电时的松开电平 */
static uint8_t g_key_up   = 1U;      /* 1：已松开，允许下一次触发 */

static void LED_Show(uint8_t mask)
{
    if (mask & COLOR_R) { LED_R_On(); } else { LED_R_Off(); }
    if (mask & COLOR_G) { LED_G_On(); } else { LED_G_Off(); }
    if (mask & COLOR_B) { LED_B_On(); } else { LED_B_Off(); }
}

static void LED_All_Off_Show(void)
{
    LED_All_Off();
}

/**
  * @brief  K1 初始化为上拉输入，并记录松开电平
  */
static void KEY_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_0;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_IPU;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    /* 等 5 ms 电平稳定后再记录松开电平 */
    {
        uint32_t t0 = SysTick_GetTick();
        while ((SysTick_GetTick() - t0) < 5U)
        {
        }
    }
    g_key_idle = GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_0);
}

/**
  * @brief  扫描 K1，按下一次只返回一次 1（带 20 ms 消抖、等松手）
  */
static uint8_t KEY_Scan(void)
{
    uint8_t pressed = (GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_0) != g_key_idle) ? 1U : 0U;

    if (g_key_up && pressed)
    {
        uint32_t t0 = SysTick_GetTick();
        while ((SysTick_GetTick() - t0) < 20U)     /* 20 ms 消抖 */
        {
        }

        if (GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_0) != g_key_idle)
        {
            g_key_up = 0U;                         /* 等松手，避免连发 */
            return 1U;
        }
    }
    else if (!pressed)
    {
        g_key_up = 1U;
    }

    return 0U;
}

int main(void)
{
    uint8_t  running = 0U;          /* 0：停止（全灭）；1：循环 */
    uint8_t  idx = 0U;
    uint32_t next_ms;

    LED_GPIO_Config();              /* PB5/PB0/PB1 推挽输出，默认全灭 */
    SysTick_Init();                 /* 1 ms 时基 */
    KEY_Config();                   /* K1：PA0 */

    LED_All_Off();
    next_ms = SysTick_GetTick();

    while (1)
    {
        /* K1：启动 / 停止 */
        if (KEY_Scan())
        {
            running = (uint8_t)(!running);

            if (running)
            {
                idx = 0U;
                LED_Show(s_colors[idx]);           /* 从红色开始 */
                next_ms = SysTick_GetTick() + LED_STEP_MS;
            }
            else
            {
                LED_All_Off_Show();                /* 停止时全灭 */
            }
        }

        /* 每 500 ms 换一种颜色 */
        if (running && ((int32_t)(SysTick_GetTick() - next_ms) >= 0))
        {
            next_ms += LED_STEP_MS;

            idx++;
            if (idx >= COLOR_NUM)
            {
                idx = 0U;
            }
            LED_Show(s_colors[idx]);
        }
    }
}
