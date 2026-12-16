/**
  ******************************************************************************
  * @file    bsp_dht11.c
  * @brief   DHT11 单总线驱动：DATA 接 PE6
  * @note    时序用 SysTick 做微秒延时，不依赖 DWT，兼容老版本 CMSIS
  ******************************************************************************
  */

#include "bsp_dht11.h"

#define DHT11_READ()   GPIO_ReadInputDataBit(macDHT11_GPIO_PORT, macDHT11_GPIO_PIN)

/**
  * @brief  微秒延时（SysTick 单次倒数，不依赖 DWT）
  */
static void Delay_us(uint32_t us)
{
    SysTick->CTRL = 0;
    SysTick->LOAD = (SystemCoreClock / 1000000U) * us - 1U;
    SysTick->VAL  = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;

    while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0U)
    {
    }

    SysTick->CTRL = 0;
}

static void Delay_ms(uint32_t ms)
{
    while (ms--)
    {
        Delay_us(1000U);
    }
}

static void DHT11_SetOutput(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.GPIO_Pin   = macDHT11_GPIO_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(macDHT11_GPIO_PORT, &GPIO_InitStructure);
}

static void DHT11_SetInput(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.GPIO_Pin   = macDHT11_GPIO_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_IPU;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(macDHT11_GPIO_PORT, &GPIO_InitStructure);
}

void DHT11_Init(void)
{
    RCC_APB2PeriphClockCmd(macDHT11_GPIO_CLK, ENABLE);

    DHT11_SetOutput();
    GPIO_SetBits(macDHT11_GPIO_PORT, macDHT11_GPIO_PIN);   /* 空闲拉高 */
}

/**
  * @brief  读一个字节（高位在前）
  */
static uint8_t DHT11_ReadByte(uint8_t *ok)
{
    uint8_t i, value = 0U, timeout;

    for (i = 0U; i < 8U; i++)
    {
        /* 等待 50 us 低电平结束（数据线变高） */
        timeout = 0U;
        while (DHT11_READ() == 0U)
        {
            Delay_us(1U);
            if (++timeout > 100U)
            {
                *ok = 0U;
                return 0U;
            }
        }

        /* 高电平持续 26~28 us 为 0，70 us 为 1：40 us 后采样 */
        Delay_us(40U);
        if (DHT11_READ() == 1U)
        {
            value |= (uint8_t)(1U << (7U - i));
        }

        /* 等待这一位的高电平结束（变低） */
        timeout = 0U;
        while (DHT11_READ() == 1U)
        {
            Delay_us(1U);
            if (++timeout > 100U)
            {
                *ok = 0U;
                return 0U;
            }
        }
    }

    return value;
}

uint8_t DHT11_Read(DHT11_Data *data)
{
    uint8_t  buf[5] = {0, 0, 0, 0, 0};
    uint8_t  i, ok = 1U, timeout;

    /* 1. 主机起始信号：拉低至少 18 ms，再拉高释放 */
    DHT11_SetOutput();
    GPIO_ResetBits(macDHT11_GPIO_PORT, macDHT11_GPIO_PIN);
    Delay_ms(20U);
    GPIO_SetBits(macDHT11_GPIO_PORT, macDHT11_GPIO_PIN);
    Delay_us(30U);

    /* 2. 切换为输入，等待 DHT11 应答 */
    DHT11_SetInput();

    timeout = 0U;
    while (DHT11_READ() == 1U)              /* 等 DHT11 拉低 */
    {
        Delay_us(1U);
        if (++timeout > 100U)
        {
            return 1U;
        }
    }

    timeout = 0U;
    while (DHT11_READ() == 0U)              /* 应答低电平 80 us */
    {
        Delay_us(1U);
        if (++timeout > 120U)
        {
            return 1U;
        }
    }

    timeout = 0U;
    while (DHT11_READ() == 1U)              /* 应答高电平 80 us */
    {
        Delay_us(1U);
        if (++timeout > 120U)
        {
            return 1U;
        }
    }

    /* 3. 读 5 个字节：湿度整数、湿度小数、温度整数、温度小数、校验 */
    for (i = 0U; i < 5U; i++)
    {
        buf[i] = DHT11_ReadByte(&ok);
        if (!ok)
        {
            return 1U;
        }
    }

    /* 4. 校验 */
    if ((uint8_t)(buf[0] + buf[1] + buf[2] + buf[3]) != buf[4])
    {
        return 2U;
    }

    data->humi_int = buf[0];
    data->humi_dec = buf[1];
    data->temp_int = buf[2];

    /* 温度低字节 bit7 是符号位，为 1 表示负温度，低 7 位为小数 */
    if (buf[3] & 0x80U)
    {
        data->temp_neg = 1U;
        data->temp_dec = (uint8_t)(buf[3] & 0x7FU);
    }
    else
    {
        data->temp_neg = 0U;
        data->temp_dec = buf[3];
    }

    return 0U;
}
