#ifndef __BSP_LED_H
#define __BSP_LED_H

#include "stm32f10x.h"

/*----------------------------------------------------------------------------
 * 硬件依据：野火指南者 RGBLED_5MM（原理图第 2 页 LED 部分）
 *   三个 LED 阳极共同接 3V3，阴极经限流电阻接 GPIO：
 *     PB5 - R26 470R - 红
 *     PB0 - R24 330R - 绿
 *     PB1 - R14 100R - 蓝
 *   共阳极接法 -> 低电平点亮，高电平熄灭（active low）
 *   换板时只改下面四个宏
 *--------------------------------------------------------------------------*/
#define macLED_GPIO_PORT     GPIOB
#define macLED_GPIO_CLK      RCC_APB2Periph_GPIOB

#define macLED_R_PIN         GPIO_Pin_5     /* 红 */
#define macLED_G_PIN         GPIO_Pin_0     /* 绿 */
#define macLED_B_PIN         GPIO_Pin_1     /* 蓝 */

#define macLED_ALL_PIN       (macLED_R_PIN | macLED_G_PIN | macLED_B_PIN)

void LED_GPIO_Config(void);

void LED_R_On(void);
void LED_R_Off(void);
void LED_G_On(void);
void LED_G_Off(void);
void LED_B_On(void);
void LED_B_Off(void);

void LED_All_Off(void);

#endif /* __BSP_LED_H */
