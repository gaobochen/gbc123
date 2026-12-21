#ifndef __BSP_SYSTICK_H
#define __BSP_SYSTICK_H

#include "stm32f10x.h"

/* 初始化 SysTick，每 1 ms 中断一次 */
void SysTick_Init(void);

/* 读取上电以来的毫秒数 */
uint32_t SysTick_GetTick(void);

#endif /* __BSP_SYSTICK_H */
