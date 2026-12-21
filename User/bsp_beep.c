/**
  ******************************************************************************
  * @file    bsp_beep.c
  * @brief   蜂鸣器板级支持包：PA8 推挽输出，高电平响
  ******************************************************************************
  */

#include "bsp_beep.h"

/**
  * @brief  配置 PA8 为推挽输出，默认静音
  */
void BEEP_GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(macBEEP_GPIO_CLK, ENABLE);       /* 1. 开 GPIOA 时钟 */

    GPIO_InitStructure.GPIO_Pin   = macBEEP_GPIO_PIN;       /* 2. 填初始化结构体 */
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(macBEEP_GPIO_PORT, &GPIO_InitStructure);      /* 3. 库函数写 CRL/CRH */

    GPIO_ResetBits(macBEEP_GPIO_PORT, macBEEP_GPIO_PIN);    /* 4. 默认静音 */
}

/**
  * @brief  蜂鸣器响：PA8 输出高电平
  */
void BEEP_On(void)
{
    GPIO_SetBits(macBEEP_GPIO_PORT, macBEEP_GPIO_PIN);      /* BSRR 置位 */
}

/**
  * @brief  蜂鸣器停：PA8 输出低电平
  */
void BEEP_Off(void)
{
    GPIO_ResetBits(macBEEP_GPIO_PORT, macBEEP_GPIO_PIN);    /* BRR 清零 */
}
