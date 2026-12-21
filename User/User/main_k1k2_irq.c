/**
  ******************************************************************************
  * @file    main_k1k2_irq.c
  * @brief   用外部中断控制：K1 停/启 LED 七色循环，K2 停/启蜂鸣器提示音
  * @note    硬件：野火指南者
  *            RGB：PB5 红、PB0 绿、PB1 蓝（共阳极，低电平亮）
  *            蜂鸣器：PA8（高电平响）
  *            K1：PA0  -> EXTI0      -> 中断号 6
  *            K2：PC13 -> EXTI13     -> EXTI15_10 中断，中断号 40
  *          按键电路为 4.7K 下拉 + 按下接 3V3，故用上升沿触发
  ******************************************************************************
  */

#include "stm32f10x.h"
#include "bsp_led.h"
#include "bsp_beep.h"

#define DELAY_LOOPS_PER_MS   6000U      /* 72 MHz、Keil -O0 下 1 ms 约 6000 次空循环 */
#define LED_STEP_MS          500U
#define KEY_TRIGGER_RISING   1          /* 1：按下接 3V3，上升沿；0：按下接 GND，下降沿 */

#if (KEY_TRIGGER_RISING == 1)
#define KEY1_DOWN()   (GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_0)  != 0)
#define KEY2_DOWN()   (GPIO_ReadInputDataBit(GPIOC, GPIO_Pin_13) != 0)
#else
#define KEY1_DOWN()   (GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_0)  == 0)
#define KEY2_DOWN()   (GPIO_ReadInputDataBit(GPIOC, GPIO_Pin_13) == 0)
#endif

/* 中断里只置标志，具体动作放在主循环，ISR 越短越好 */
volatile uint8_t g_k1_flag = 0U;
volatile uint8_t g_k2_flag = 0U;

static uint8_t g_led_run  = 1U;         /* 上电先运行，按键可停 */
static uint8_t g_beep_run = 1U;

typedef struct { uint8_t r, g, b; } LED_Step;

static const LED_Step s_steps[] =
{
    {1, 0, 0},   /* 红 */
    {0, 1, 0},   /* 绿 */
    {0, 0, 1},   /* 蓝 */
    {1, 1, 0},   /* 红绿 */
    {1, 0, 1},   /* 红蓝 */
    {0, 1, 1},   /* 蓝绿 */
    {1, 1, 1},   /* 红绿蓝 = 白光 */
};

#define LED_STEP_NUM    (sizeof(s_steps) / sizeof(s_steps[0]))

typedef struct { uint16_t on_ms, off_ms; } BeepStep;

static const BeepStep s_beep[] =
{
    {100, 150},   /* 短 */
    {100, 150},   /* 短 */
    {300, 1500},  /* 长，之后停 1.5 s 再循环 */
};

#define BEEP_STEP_NUM   (sizeof(s_beep) / sizeof(s_beep[0]))

static void Delay_ms(__IO uint32_t ms)
{
    __IO uint32_t nCount = ms * DELAY_LOOPS_PER_MS;

    for (; nCount != 0; nCount--)
    {
    }
}

static void LED_Show(const LED_Step *step)
{
    if (step->r) { LED_R_On(); } else { LED_R_Off(); }
    if (step->g) { LED_G_On(); } else { LED_G_Off(); }
    if (step->b) { LED_B_On(); } else { LED_B_Off(); }
}

/**
  * @brief  配置 PA0、PC13 为外部中断输入并使能 NVIC
  */
static void KEY_EXTI_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    EXTI_InitTypeDef EXTI_InitStructure;
    NVIC_InitTypeDef NVIC_InitStructure;

    /* AFIO 时钟必须开，否则 GPIO_EXTILineConfig 不起作用 */
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOC |
                           RCC_APB2Periph_AFIO, ENABLE);

#if (KEY_TRIGGER_RISING == 1)
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPD;   /* 外部下拉，按下变高 */
#else
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
#endif
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;

    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_0;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_13;
    GPIO_Init(GPIOC, &GPIO_InitStructure);

    /* EXTI 线映射到端口 */
    GPIO_EXTILineConfig(GPIO_PortSourceGPIOA, GPIO_PinSource0);
    GPIO_EXTILineConfig(GPIO_PortSourceGPIOC, GPIO_PinSource13);

    EXTI_InitStructure.EXTI_Mode    = EXTI_Mode_Interrupt;
    EXTI_InitStructure.EXTI_LineCmd = ENABLE;
#if (KEY_TRIGGER_RISING == 1)
    EXTI_InitStructure.EXTI_Trigger = EXTI_Trigger_Rising;
#else
    EXTI_InitStructure.EXTI_Trigger = EXTI_Trigger_Falling;
#endif

    EXTI_InitStructure.EXTI_Line = EXTI_Line0;
    EXTI_Init(&EXTI_InitStructure);

    EXTI_InitStructure.EXTI_Line = EXTI_Line13;
    EXTI_Init(&EXTI_InitStructure);

    /* 2 位抢占 + 2 位子优先级 */
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);

    NVIC_InitStructure.NVIC_IRQChannel = EXTI0_IRQn;          /* 中断号 6 */
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
    NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

    NVIC_InitStructure.NVIC_IRQChannel = EXTI15_10_IRQn;      /* 中断号 40 */
    NVIC_InitStructure.NVIC_IRQChannelSubPriority = 1;
    NVIC_Init(&NVIC_InitStructure);
}

/**
  * @brief  EXTI0 中断：K1（PA0）
  */
void EXTI0_IRQHandler(void)
{
    if (EXTI_GetITStatus(EXTI_Line0) != RESET)
    {
        g_k1_flag = 1U;                        /* 只置标志 */
        EXTI_ClearITPendingBit(EXTI_Line0);    /* 必须清，否则反复进中断 */
    }
}

/**
  * @brief  EXTI15_10 中断：K2（PC13）
  */
void EXTI15_10_IRQHandler(void)
{
    if (EXTI_GetITStatus(EXTI_Line13) != RESET)
    {
        g_k2_flag = 1U;
        EXTI_ClearITPendingBit(EXTI_Line13);
    }
}

int main(void)
{
    uint8_t  led_idx = 0U, beep_idx = 0U, beep_phase_on = 0U;
    uint16_t led_timer = 0U, beep_timer = 0U;

    LED_GPIO_Config();
    BEEP_GPIO_Config();
    KEY_EXTI_Config();

    LED_All_Off();
    BEEP_Off();

    while (1)
    {
        /* ---- K1：停/启 LED 循环 ---- */
        if (g_k1_flag)
        {
            g_k1_flag = 0U;
            Delay_ms(20);                       /* 消抖 */

            g_led_run = (uint8_t)(!g_led_run);
            if (g_led_run)
            {
                led_idx = 0U;
                led_timer = 0U;
                LED_Show(&s_steps[0]);
            }
            else
            {
                LED_All_Off();                  /* 停止并全灭 */
            }

            while (KEY1_DOWN())                 /* 等松手，防止连跳 */
            {
                Delay_ms(10);
            }
        }

        /* ---- K2：停/启 提示音 ---- */
        if (g_k2_flag)
        {
            g_k2_flag = 0U;
            Delay_ms(20);

            g_beep_run = (uint8_t)(!g_beep_run);
            if (g_beep_run)
            {
                beep_idx = 0U;
                beep_phase_on = 1U;
                beep_timer = s_beep[0].on_ms;
                BEEP_On();
            }
            else
            {
                BEEP_Off();                     /* 停止鸣叫 */
            }

            while (KEY2_DOWN())
            {
                Delay_ms(10);
            }
        }

        /* ---- LED 换色 ---- */
        if (g_led_run)
        {
            led_timer += 10U;
            if (led_timer >= LED_STEP_MS)
            {
                led_timer = 0U;
                led_idx = (uint8_t)((led_idx + 1U) % LED_STEP_NUM);
                LED_Show(&s_steps[led_idx]);
            }
        }

        /* ---- 蜂鸣器节奏 ---- */
        if (g_beep_run)
        {
            if (beep_timer > 10U)
            {
                beep_timer -= 10U;
            }
            else
            {
                beep_timer = 0U;
                if (beep_phase_on)
                {
                    BEEP_Off();
                    beep_timer = s_beep[beep_idx].off_ms;
                    beep_phase_on = 0U;
                }
                else
                {
                    beep_idx = (uint8_t)((beep_idx + 1U) % BEEP_STEP_NUM);
                    BEEP_On();
                    beep_timer = s_beep[beep_idx].on_ms;
                    beep_phase_on = 1U;
                }
            }
        }

        Delay_ms(10);
    }
}
