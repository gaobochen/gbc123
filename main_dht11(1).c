/**
  ******************************************************************************
  * @file    main_dht11.c
  * @brief   DHT11 读取温湿度并从 USART1 输出，2 s 一次
  * @note    野火指南者，DHT11 DATA 接 PE6，USART1 115200 8-N-1
  ******************************************************************************
  */

#include "stm32f10x.h"
#include "bsp_dht11.h"
#include "bsp_usart.h"

static void Delay_ms(uint32_t ms)
{
    SysTick->CTRL = 0;
    SysTick->LOAD = (SystemCoreClock / 1000U) - 1U;
    SysTick->VAL  = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;

    while (ms--)
    {
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0U)
        {
        }
    }

    SysTick->CTRL = 0;
}

static void SendUInt(uint8_t v)
{
    if (v >= 100U)
    {
        USART1_SendChar((char)('0' + v / 100U));
    }

    if (v >= 10U)
    {
        USART1_SendChar((char)('0' + ((v / 10U) % 10U)));
    }

    USART1_SendChar((char)('0' + (v % 10U)));
}

int main(void)
{
    DHT11_Data data;
    uint8_t    ret;

    USART1_Config();
    DHT11_Init();

    USART1_SendString("\r\nDHT11 Demo, data on PE6\r\n");
    Delay_ms(2000U);                /* 说明书要求上电后至少等 2 s */

    while (1)
    {
        ret = DHT11_Read(&data);

        if (ret == 0U)
        {
            USART1_SendString("Temp = ");
            if (data.temp_neg)
            {
                USART1_SendChar('-');
            }
            SendUInt(data.temp_int);
            USART1_SendChar('.');
            SendUInt(data.temp_dec);
            USART1_SendString(" C,  Humi = ");
            SendUInt(data.humi_int);
            USART1_SendChar('.');
            SendUInt(data.humi_dec);
            USART1_SendString(" %RH\r\n");
        }
        else if (ret == 1U)
        {
            USART1_SendString("DHT11 no response\r\n");
        }
        else
        {
            USART1_SendString("DHT11 checksum error\r\n");
        }

        Delay_ms(2000U);            /* DHT11 采样周期至少 1 s */
    }
}
