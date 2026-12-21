/**
  ******************************************************************************
  * @file    main_usart_led.c
  * @brief   串口发一串，只认最后一个字符：
  *            '1' LED 亮   '0' LED 灭   '2' 蜂鸣器响/停（每发一次切换）
  * @note    野火指南者，USART1 115200 8-N-1
  *          LED 用工程已有 bsp_led.c/.h，蜂鸣器用工程已有 bsp_beep.c/.h
  ******************************************************************************
  */

#include "stm32f10x.h"
#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_usart.h"

int main(void)
{
    uint8_t cmd;
    uint8_t beep_on = 0U;

    LED_GPIO_Config();              /* PB5/PB0/PB1 推挽输出，默认全灭 */
    LED_All_Off();

    BEEP_GPIO_Config();             /* PA8 推挽输出，默认静音 */
    BEEP_Off();

    USART1_Config();

    USART1_SendString("\r\nTask: send a string, only the last char is used.\r\n");
    USART1_SendString("'1' LED ON, '0' LED OFF, '2' BEEP ON/OFF\r\n");

    while (1)
    {
        cmd = USART1_GetLastCmd();

        if (cmd == '1')
        {
            LED_R_On();
            LED_G_On();
            LED_B_On();             /* 三色全亮 = 白光 */

            USART1_SendString("LED ON\r\n");
        }
        else if (cmd == '0')
        {
            LED_All_Off();

            USART1_SendString("LED OFF\r\n");
        }
        else if (cmd == '2')
        {
            beep_on = (uint8_t)(!beep_on);

            if (beep_on)
            {
                BEEP_On();
                USART1_SendString("BEEP ON\r\n");
            }
            else
            {
                BEEP_Off();
                USART1_SendString("BEEP OFF\r\n");
            }
        }
    }
}
