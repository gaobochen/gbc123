/**
  ******************************************************************************
  * @file    bsp_systick.c
  * @brief   SysTick 1 ms 时间基准
  ******************************************************************************
  */

#include "bsp_systick.h"

/* 中断里累加，volatile 不能省 */
static volatile uint32_t g_systick_ms = 0U;

/**
  * @brief  初始化 SysTick：SystemCoreClock / 1000 -> 1 ms 一次
  */
void SysTick_Init(void)
{
    if (SysTick_Config(SystemCoreClock / 1000U) != 0U)
    {
        while (1)               /* 重装值超过 24 位会失败，正常不会发生 */
        {
        }
    }
}

/**
  * @brief  读取毫秒计数
  */
uint32_t SysTick_GetTick(void)
{
    return g_systick_ms;
}

/**
  * @brief  SysTick 中断服务函数
  */
void SysTick_Handler(void)
{
    g_systick_ms++;
}
