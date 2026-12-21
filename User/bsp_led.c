/**
  ******************************************************************************
  * @file    bsp_led.c
  * @brief   RGB LED 板级支持包：PB5 红、PB0 绿、PB1 蓝，共阳极、低电平点亮
  ******************************************************************************
  */

#include "bsp_led.h"

/**
  * @brief  配置 PB5/PB0/PB1 为推挽输出，默认全灭
  */
void LED_GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(macLED_GPIO_CLK, ENABLE);          /* 1. 开 GPIOB 时钟 */

    GPIO_InitStructure.GPIO_Pin   = macLED_ALL_PIN;           /* 2. 填初始化结构体 */
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(macLED_GPIO_PORT, &GPIO_InitStructure);         /* 3. 写 CRL/CRH */

    GPIO_SetBits(macLED_GPIO_PORT, macLED_ALL_PIN);           /* 4. 共阳极，高电平为灭 */
}

void LED_R_On(void)   { GPIO_ResetBits(macLED_GPIO_PORT, macLED_R_PIN); }
void LED_R_Off(void)  { GPIO_SetBits(macLED_GPIO_PORT, macLED_R_PIN); }

void LED_G_On(void)   { GPIO_ResetBits(macLED_GPIO_PORT, macLED_G_PIN); }
void LED_G_Off(void)  { GPIO_SetBits(macLED_GPIO_PORT, macLED_G_PIN); }

void LED_B_On(void)   { GPIO_ResetBits(macLED_GPIO_PORT, macLED_B_PIN); }
void LED_B_Off(void)  { GPIO_SetBits(macLED_GPIO_PORT, macLED_B_PIN); }

void LED_All_Off(void) { GPIO_SetBits(macLED_GPIO_PORT, macLED_ALL_PIN); }
