#include "stm32f10x.h"

/* RGB LED + buzzer with two keys (STM32F103VET6, Wildfire ZhinanZhe)
 *
 * KEY1 (PA0) : press once to start the 7-step flashing sequence,
 *              press again to turn all LEDs off and stop the sequence.
 * KEY2 (PC13): press once to enable the buzzer, press again to mute it.
 *
 * Flashing order (unchanged):
 *   R, G, B -> R+G, G+B, B+R -> R+G+B (white)
 * Each step: on 200 ms, off 150 ms; white step stays on 1000 ms.
 *
 * Verified against 野火_指南者原理图_2020-05-06:
 *   Buzzer : PA8, active HIGH (NPN Q4, BEEP1)
 *   LED_R  : PB0, active LOW  (common-anode RGB LED, common pin to 3V3)
 *   LED_G  : PB1, active LOW
 *   LED_B  : PB5, active LOW
 *   KEY1   : PA0, active HIGH (4.7K pull-down, switch to 3V3)
 *   KEY2   : PC13, active HIGH (4.7K pull-down, switch to 3V3)
 */

#define BEEP_PIN  GPIO_Pin_8
#define BEEP_PORT GPIOA
#define R_PIN     GPIO_Pin_0
#define R_PORT    GPIOB
#define G_PIN     GPIO_Pin_1
#define G_PORT    GPIOB
#define B_PIN     GPIO_Pin_5
#define B_PORT    GPIOB

#define K1_PIN    GPIO_Pin_0
#define K1_PORT   GPIOA
#define K2_PIN    GPIO_Pin_13
#define K2_PORT   GPIOC

typedef struct
{
    GPIO_TypeDef *port;
    uint16_t pin;
    uint8_t last_raw;
    uint8_t stable;
    uint8_t cnt;
} Key_TypeDef;

/* Keys are active HIGH: idle = 0, pressed = 1 */
static Key_TypeDef K1 = {GPIOA, GPIO_Pin_0,  0, 0, 0};
static Key_TypeDef K2 = {GPIOC, GPIO_Pin_13, 0, 0, 0};

/* Red, Green, Blue, Yellow, Cyan, Magenta, White */
static const uint8_t ColorTable[7][3] =
{
    {1, 0, 0},
    {0, 1, 0},
    {0, 0, 1},
    {1, 1, 0},
    {0, 1, 1},
    {1, 0, 1},
    {1, 1, 1}
};

static uint8_t g_led_on   = 0;   /* KEY1 state: sequence running or not */
static uint8_t g_beep_on  = 0;   /* KEY2 state: buzzer enabled or not  */
static uint8_t g_output_on = 0;  /* LED/buzzer currently driven on   */
static uint8_t g_step     = 0;
static uint8_t g_phase    = 0;   /* 0=on 200ms, 1=off 150ms, 2=white hold 1000ms */
static uint16_t g_ms      = 0;

void Delay_ms(uint32_t ms)
{
    uint32_t i, j;
    for (i = ms; i > 0; i--)
        for (j = 7200; j > 0; j--);
}

/* Common-anode RGB LED: LOW lights the channel, HIGH turns it off */
void LED_SetColor(uint8_t r, uint8_t g, uint8_t b)
{
    if (r) GPIO_ResetBits(R_PORT, R_PIN); else GPIO_SetBits(R_PORT, R_PIN);
    if (g) GPIO_ResetBits(G_PORT, G_PIN); else GPIO_SetBits(G_PORT, G_PIN);
    if (b) GPIO_ResetBits(B_PORT, B_PIN); else GPIO_SetBits(B_PORT, B_PIN);
}

/* Turn the current LED color and (optionally) the buzzer on/off */
void Set_Output(uint8_t on)
{
    if (on)
    {
        LED_SetColor(ColorTable[g_step][0], ColorTable[g_step][1], ColorTable[g_step][2]);
        if (g_beep_on) GPIO_SetBits(BEEP_PORT, BEEP_PIN);
        else GPIO_ResetBits(BEEP_PORT, BEEP_PIN);
        g_output_on = 1;
    }
    else
    {
        LED_SetColor(0, 0, 0);  /* all channels HIGH = all LEDs off */
        GPIO_ResetBits(BEEP_PORT, BEEP_PIN);
        g_output_on = 0;
    }
}

/* Debounced key scan; returns 1 only on a new press (active HIGH) */
uint8_t Key_Update(Key_TypeDef *k)
{
    uint8_t raw = GPIO_ReadInputDataBit(k->port, k->pin) ? 1 : 0;
    uint8_t event = 0;

    if (raw == k->last_raw)
    {
        if (k->cnt < 5) k->cnt++;
    }
    else
    {
        k->last_raw = raw;
        k->cnt = 0;
    }

    if (k->cnt == 5 && raw != k->stable)
    {
        k->stable = raw;
        if (raw == 1) event = 1;
    }
    return event;
}

/* KEY1: start/stop the flashing sequence */
void K1_Toggle(void)
{
    if (g_led_on)
    {
        g_led_on = 0;
        Set_Output(0);
    }
    else
    {
        g_led_on = 1;
        g_step = 0;
        g_phase = 0;
        g_ms = 0;
        Set_Output(1);
    }
}

/* KEY2: enable/mute the buzzer */
void K2_Toggle(void)
{
    g_beep_on = !g_beep_on;
    if (g_output_on)
    {
        if (g_beep_on) GPIO_SetBits(BEEP_PORT, BEEP_PIN);
        else GPIO_ResetBits(BEEP_PORT, BEEP_PIN);
    }
    else
    {
        GPIO_ResetBits(BEEP_PORT, BEEP_PIN);
    }
}

/* Called every 1 ms; non-blocking sequence driver */
void Sequence_Tick(void)
{
    if (!g_led_on) return;

    g_ms++;

    switch (g_phase)
    {
    case 0:  /* LED on for 200 ms */
        if (g_ms >= 200)
        {
            if (g_step == 6)
            {
                g_phase = 2;          /* keep white LED on */
            }
            else
            {
                Set_Output(0);
                g_phase = 1;
            }
            g_ms = 0;
        }
        break;

    case 1:  /* off for 150 ms, then next color */
        if (g_ms >= 150)
        {
            g_step++;
            if (g_step > 6) g_step = 0;
            Set_Output(1);
            g_phase = 0;
            g_ms = 0;
        }
        break;

    case 2:  /* white LED stays on for 1000 ms */
        if (g_ms >= 1000)
        {
            Set_Output(0);
            g_phase = 1;
            g_ms = 0;
        }
        break;

    default:
        g_phase = 0;
        g_ms = 0;
        break;
    }
}

void HW_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB |
                           RCC_APB2Periph_GPIOC, ENABLE);

    /* PA8: buzzer, push-pull output, initially off (LOW) */
    GPIO_InitStruct.GPIO_Pin = BEEP_PIN;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(BEEP_PORT, &GPIO_InitStruct);
    GPIO_ResetBits(BEEP_PORT, BEEP_PIN);

    /* PB0, PB1, PB5: RGB LED, initially all off (HIGH for common anode) */
    GPIO_InitStruct.GPIO_Pin = R_PIN | G_PIN | B_PIN;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &GPIO_InitStruct);
    GPIO_SetBits(R_PORT, R_PIN);
    GPIO_SetBits(G_PORT, G_PIN);
    GPIO_SetBits(B_PORT, B_PIN);

    /* PA0 (KEY1), PC13 (KEY2): inputs, pressed = HIGH */
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IPD;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_InitStruct.GPIO_Pin = K1_PIN;
    GPIO_Init(K1_PORT, &GPIO_InitStruct);
    GPIO_InitStruct.GPIO_Pin = K2_PIN;
    GPIO_Init(K2_PORT, &GPIO_InitStruct);
}

int main(void)
{
    HW_Init();

    while (1)
    {
        if (Key_Update(&K1)) K1_Toggle();
        if (Key_Update(&K2)) K2_Toggle();

        Sequence_Tick();
        Delay_ms(1);   /* about 1 ms tick at 72 MHz */
    }
}
