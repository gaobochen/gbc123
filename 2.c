#include "stm32f10x.h"

/* RGB LED + buzzer: 7-step flashing demo
 * 1) R, G, B flash once each
 * 2) R+G, G+B, B+R flash once each
 * 3) R+G+B flash once (white)
 * Buzzers sounds together with every flash.
 *
 * Pin assignment (common-cathode RGB LED):
 *   Buzzer : PA8
 *   Red    : PB0
 *   Green  : PB1
 *   Blue   : PB5
 * For a common-anode RGB LED, invert the set/reset logic in LED_SetColor().
 */

#define BEEP_PIN  GPIO_Pin_8
#define BEEP_PORT GPIOA
#define R_PIN     GPIO_Pin_0
#define R_PORT    GPIOB
#define G_PIN     GPIO_Pin_1
#define G_PORT    GPIOB
#define B_PIN     GPIO_Pin_5
#define B_PORT    GPIOB

void Delay_ms(uint32_t ms)
{
    uint32_t i, j;
    for (i = ms; i > 0; i--)
        for (j = 7200; j > 0; j--);
}

void LED_SetColor(uint8_t r, uint8_t g, uint8_t b)
{
    if (r) GPIO_SetBits(R_PORT, R_PIN); else GPIO_ResetBits(R_PORT, R_PIN);
    if (g) GPIO_SetBits(G_PORT, G_PIN); else GPIO_ResetBits(G_PORT, G_PIN);
    if (b) GPIO_SetBits(B_PORT, B_PIN); else GPIO_ResetBits(B_PORT, B_PIN);
}

/* Flash once: LED and buzzer on for 200 ms, then off for 150 ms */
void Flash(uint8_t r, uint8_t g, uint8_t b)
{
    LED_SetColor(r, g, b);
    GPIO_SetBits(BEEP_PORT, BEEP_PIN);
    Delay_ms(200);
    LED_SetColor(0, 0, 0);
    GPIO_ResetBits(BEEP_PORT, BEEP_PIN);
    Delay_ms(150);
}

void HW_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB, ENABLE);

    /* PA8: buzzer, push-pull output, initially off */
    GPIO_InitStruct.GPIO_Pin = BEEP_PIN;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(BEEP_PORT, &GPIO_InitStruct);
    GPIO_ResetBits(BEEP_PORT, BEEP_PIN);

    /* PB0, PB1, PB5: RGB LED channels, initially off */
    GPIO_InitStruct.GPIO_Pin = R_PIN | G_PIN | B_PIN;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &GPIO_InitStruct);
    GPIO_ResetBits(R_PORT, R_PIN);
    GPIO_ResetBits(G_PORT, G_PIN);
    GPIO_ResetBits(B_PORT, B_PIN);
}

int main(void)
{
    HW_Init();

    while (1)
    {
        /* Single colors */
        Flash(1, 0, 0);  /* Red   */
        Flash(0, 1, 0);  /* Green */
        Flash(0, 0, 1);  /* Blue  */

        /* Two-color combinations */
        Flash(1, 1, 0);  /* Red + Green = Yellow  */
        Flash(0, 1, 1);  /* Green + Blue = Cyan   */
        Flash(1, 0, 1);  /* Blue + Red = Magenta  */

        /* All three colors = white */
        Flash(1, 1, 1);

        Delay_ms(1000);  /* Keep white light for 1 s, then repeat */
    }
}
