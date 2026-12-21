#ifndef __BSP_DHT11_H
#define __BSP_DHT11_H

#include "stm32f10x.h"

/* 野火指南者：DHT11/DS18B20 接口 DATA -> PE6，模块需外部接 DHT11 */
#define macDHT11_GPIO_PORT   GPIOE
#define macDHT11_GPIO_CLK    RCC_APB2Periph_GPIOE
#define macDHT11_GPIO_PIN    GPIO_Pin_6

typedef struct
{
    uint8_t humi_int;     /* 湿度整数部分 %RH */
    uint8_t humi_dec;     /* 湿度小数部分 */
    uint8_t temp_int;     /* 温度整数部分 ℃ */
    uint8_t temp_dec;     /* 温度小数部分 */
    uint8_t temp_neg;     /* 1：负温度（低字节 bit7 为符号位） */
} DHT11_Data;

/**
  * @brief  初始化 DHT11 数据线（PE6 输出高）
  */
void DHT11_Init(void);

/**
  * @brief  读取一次温湿度
  * @retval 0 成功；1 无响应；2 校验失败
  */
uint8_t DHT11_Read(DHT11_Data *data);

#endif /* __BSP_DHT11_H */
