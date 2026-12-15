#ifndef __BSP_BEEP_H
#define __BSP_BEEP_H

#include "stm32f10x.h"

/*----------------------------------------------------------------------------
 * 硬件依据：板载有源蜂鸣器
 *   BEEP(J21) <-> PA8(J20)，跳帽出厂默认已接
 *   高电平响、低电平停
 *   换板时只需改下面三个宏
 *--------------------------------------------------------------------------*/
#define macBEEP_GPIO_PORT     GPIOA
#define macBEEP_GPIO_CLK      RCC_APB2Periph_GPIOA
#define macBEEP_GPIO_PIN      GPIO_Pin_8

#define ON   1
#define OFF  0

/* 参考例程原版带参宏（对照用）
 * 注意：没有 do{}while(0) 包裹，不能安全嵌在 if/else 分支里；
 *       本任务推荐直接用下面两个函数。
 */
#define macBEEP(a)   if (a) GPIO_SetBits(macBEEP_GPIO_PORT, macBEEP_GPIO_PIN); else GPIO_ResetBits(macBEEP_GPIO_PORT, macBEEP_GPIO_PIN)

/* 安全版：函数形式，任何控制流都能用。
 * GPIO_SetBits / GPIO_ResetBits 内部写 BSRR / BRR，原子操作，无读-改-写竞态。
 */
void BEEP_GPIO_Config(void);
void BEEP_On(void);
void BEEP_Off(void);

#endif /* __BSP_BEEP_H */
