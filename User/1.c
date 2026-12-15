#include "stm32f10x.h"

//????
#define BEEP_PIN    GPIO_Pin_8
#define BEEP_PORT   GPIOA
#define KEY_PIN     GPIO_Pin_13
#define KEY_PORT    GPIOC

void Delay_ms(uint32_t ms)
{
    uint32_t i,j;
    for(i = ms; i > 0; i--)
        for(j = 7200; j > 0; j--);
}

//????? 200ms
void Beep_Short(void)
{
    GPIO_SetBits(BEEP_PORT,BEEP_PIN);
    Delay_ms(200);
    GPIO_ResetBits(BEEP_PORT,BEEP_PIN);
}

//????? 600ms
void Beep_Long(void)
{
    GPIO_SetBits(BEEP_PORT,BEEP_PIN);
    Delay_ms(600);
    GPIO_ResetBits(BEEP_PORT,BEEP_PIN);
}

//GPIO???
void HW_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct;
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOC,ENABLE);

    //PA8 ???????
    GPIO_InitStruct.GPIO_Pin = BEEP_PIN;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(BEEP_PORT,&GPIO_InitStruct);
    GPIO_ResetBits(BEEP_PORT,BEEP_PIN); //??????

    //PC13 ??????
    GPIO_InitStruct.GPIO_Pin = KEY_PIN;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(KEY_PORT,&GPIO_InitStruct);
}

//????:?????????
void Key_Scan(void)
{
    if(GPIO_ReadInputDataBit(KEY_PORT,KEY_PIN) == 0)
    {
        Delay_ms(20); //??
        if(GPIO_ReadInputDataBit(KEY_PORT,KEY_PIN) == 0)
        {
            Beep_Short();
            Delay_ms(150);
            Beep_Short();
            Delay_ms(150);
            Beep_Long();

            while(GPIO_ReadInputDataBit(KEY_PORT,KEY_PIN)==0); //??????
        }
    }
}

int main(void)
{
    HW_Init();
    while(1)
    {
        Key_Scan();
    }
}