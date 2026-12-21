/**
  ******************************************************************************
  * @file    bsp_usart.c
  * @brief   USART1 驱动：115200 8-N-1，按"串"接收，只保留最后一个有效字符
  * @note    用 RXNE + IDLE 中断判断一串结束：
  *            - RXNE：每收到一个字节，覆盖记录最后一个非换行字符
  *            - IDLE：线路空闲至少一帧，说明这一串发完了，置结束标志
  *          串口助手勾了"发送新行"时，收到 \r/\n 也立即置结束标志
  ******************************************************************************
  */

#include "bsp_usart.h"

static volatile uint8_t g_last_char = 0U;   /* 这一串里最后一个非换行字符 */
static volatile uint8_t g_has_data  = 0U;   /* 1：这一串已经有字符 */
static volatile uint8_t g_str_end   = 0U;   /* 1：一串结束，等待主循环取走 */

/**
  * @brief  USART1 初始化：PA9 TX、PA10 RX，开 RXNE 和 IDLE 中断
  */
void USART1_Config(void)
{
    GPIO_InitTypeDef  GPIO_InitStructure;
    USART_InitTypeDef USART_InitStructure;
    NVIC_InitTypeDef  NVIC_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_USART1, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_9;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_10;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    USART_InitStructure.USART_BaudRate            = 115200;
    USART_InitStructure.USART_WordLength          = USART_WordLength_8b;
    USART_InitStructure.USART_StopBits            = USART_StopBits_1;
    USART_InitStructure.USART_Parity              = USART_Parity_No;
    USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_InitStructure.USART_Mode                = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(USART1, &USART_InitStructure);

    USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);
    USART_ITConfig(USART1, USART_IT_IDLE, ENABLE);   /* 一串结束时触发 */
    USART_Cmd(USART1, ENABLE);

    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);

    NVIC_InitStructure.NVIC_IRQChannel                   = USART1_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 2;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority        = 0;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&NVIC_InitStructure);
}

void USART1_SendChar(char ch)
{
    while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET)
    {
    }
    USART_SendData(USART1, (uint16_t)ch);
}

void USART1_SendString(const char *str)
{
    while (*str != '\0')
    {
        USART1_SendChar(*str++);
    }
}

/**
  * @brief  USART1 中断：收字节 + 判串尾
  */
void USART1_IRQHandler(void)
{
    uint8_t ch;

    if (USART_GetITStatus(USART1, USART_IT_RXNE) != RESET)
    {
        ch = (uint8_t)USART_ReceiveData(USART1);

        if (ch == '\r' || ch == '\n')
        {
            if (g_has_data)         /* 换行 = 串结束，回显最后一个有效字符 */
            {
                g_str_end  = 1U;
                g_has_data = 0U;
            }
        }
        else
        {
            g_last_char = ch;       /* 覆盖式记录，只留最后一个 */
            g_has_data  = 1U;
        }
    }

    if (USART_GetITStatus(USART1, USART_IT_IDLE) != RESET)
    {
        /* 清 IDLE 必须"先读 SR、再读 DR" */
        (void)USART1->SR;
        (void)USART1->DR;

        if (g_has_data)             /* 没勾换行时，靠空闲中断判串结束 */
        {
            g_str_end  = 1U;
            g_has_data = 0U;
        }
    }
}

/**
  * @brief  取走这一串的最后一个字符；没有新的一串返回 0
  */
uint8_t USART1_GetLastCmd(void)
{
    uint8_t cmd = 0U;

    if (g_str_end)
    {
        cmd = g_last_char;
        g_last_char = 0U;
        g_str_end   = 0U;
    }

    return cmd;
}
