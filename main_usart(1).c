/**
  ******************************************************************************
  * @file    main_usart_last.c
  * @brief   收到一串字符后，只回显最后一个字符
  * @note    野火指南者 STM32F103VET6，USART1 PA9 TX / PA10 RX，115200 8-N-1
  *          判断"一串结束"有两种方式，满足其一即回显：
  *            1) 收到回车或换行（\r / \n）
  *            2) 连续 20 ms 没有新字符（超时）
  *          所以无论串口助手勾不勾"发送新行"，发 abc 都只回 c
  ******************************************************************************
  */

#include "stm32f10x.h"

#define RX_END_MS        20U      /* 超过 20 ms 没新字符，认为这串结束 */

static volatile uint8_t g_rx_byte  = 0U;   /* 最近收到的字节 */
static volatile uint8_t g_rx_event = 0U;   /* 1：有新字节待处理 */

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

static void USART1_SendChar(char ch)
{
    while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET)
    {
    }
    USART_SendData(USART1, (uint16_t)ch);
}

static void USART1_SendString(const char *str)
{
    while (*str != '\0')
    {
        USART1_SendChar(*str++);
    }
}

static void USART1_Config(void)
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
    USART_Cmd(USART1, ENABLE);

    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);

    NVIC_InitStructure.NVIC_IRQChannel                   = USART1_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 2;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority        = 0;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&NVIC_InitStructure);
}

/**
  * @brief  USART1 中断：只记录最新字节，不在这里发送
  */
void USART1_IRQHandler(void)
{
    if (USART_GetITStatus(USART1, USART_IT_RXNE) != RESET)
    {
        g_rx_byte  = (uint8_t)USART_ReceiveData(USART1);
        g_rx_event = 1U;
    }
}

int main(void)
{
    uint8_t  last_char = 0U;     /* 最近一个非换行字符 */
    uint8_t  pending   = 0U;     /* 有字符等待回显 */
    uint16_t idle_ms   = 0U;

    USART1_Config();
    Delay_ms(300);

    USART1_SendString("\r\nTask06 USART1 last-char echo\r\n");
    USART1_SendString("115200 8-N-1. Send abc, MCU echoes only c.\r\n");

    while (1)
    {
        if (g_rx_event)
        {
            uint8_t ch = g_rx_byte;      /* 先取值，再清标志 */
            g_rx_event = 0U;

            if (ch == '\r' || ch == '\n')
            {
                /* 回车/换行视为一串结束：回显最后一个有效字符 */
                if (pending)
                {
                    USART1_SendChar((char)last_char);
                    pending  = 0U;
                    idle_ms  = 0U;
                }
            }
            else
            {
                last_char = ch;          /* 覆盖式记录，只保留最后一个 */
                pending   = 1U;
                idle_ms   = 0U;          /* 有新字符，重新计时 */
            }
        }

        if (pending)
        {
            idle_ms++;

            if (idle_ms >= RX_END_MS)
            {
                USART1_SendChar((char)last_char);   /* 超时，回显最后一个 */
                pending = 0U;
                idle_ms = 0U;
            }
        }

        Delay_ms(1);
    }
}
