#ifndef __BSP_USART_H
#define __BSP_USART_H

#include "stm32f10x.h"

/* 野火指南者：USART1 PA9 TX / PA10 RX，115200 8-N-1 */
void USART1_Config(void);

void USART1_SendChar(char ch);
void USART1_SendString(const char *str);

/* 一串发送结束后，只取这串的最后一个有效字符（忽略 \r \n）；没有新的一串返回 0 */
uint8_t USART1_GetLastCmd(void);

#endif /* __BSP_USART_H */
