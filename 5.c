/* ============================================================================
 * Task07: FreeRTOS main + peripheral tasks (Wildfire ZhinanZhe, STM32F103VET6)
 *
 * main() only initializes hardware, creates queues/tasks and starts the
 * scheduler. Every peripheral runs in its own task ("sub-program"):
 *   Task_KEY    : scan KEY1/KEY2 (PA0/PC13, active HIGH), 10 ms period
 *   Task_LED    : 7-step RGB sequence (PB0/PB1/PB5, common anode), 1 ms tick
 *   Task_BEEP   : buzzer PA8, active HIGH, follows g_beep_on
 *   Task_USART  : USART1 115200 8-N-1, echo received chars + print sensor data
 *   Task_SENSOR : DHT11 temperature/humidity on PE6, sample every 2 s
 *
 * Kept behaviour (from 4.c):
 *   KEY1 : press once to start the 7-step sequence, press again all LEDs off
 *   KEY2 : press once to turn the buzzer on continuously, press again off
 *   Serial tool: type a character, MCU echoes it back; temperature/humidity
 *                is printed every 2 s.
 *
 * Verified against 野火_指南者原理图_2020-05-06:
 *   LED_R/G/B : PB0/PB1/PB5, common anode -> LOW lights the channel
 *   BEEP      : PA8, active HIGH (Q4 driver)
 *   KEY1/KEY2 : PA0/PC13, active HIGH (4K7 pull-down, switch to 3V3)
 *   DHT11/DS18B20 interface : PE6 (single wire)
 *   USART1    : PA9(TX) / PA10(RX), APB2
 *
 * Notes:
 *   - Use NVIC_PriorityGroup_4 with FreeRTOS (call before any task/queue).
 *   - Set USART1 IRQ preemption priority to 5 ( >= configLIBRARY_MAX_SYSCALL_
 *     INTERRUPT_PRIORITY ) so xQueueSendFromISR() is legal in the ISR.
 *   - DHT11 bit-banging is protected by taskENTER_CRITICAL() and uses the
 *     DWT cycle counter for microsecond delays (SysTick belongs to FreeRTOS).
 * ==========================================================================*/

#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include <stdio.h>

/* ------------------------- pin definitions ------------------------------- */
#define BEEP_PIN        GPIO_Pin_8
#define BEEP_PORT       GPIOA
#define R_PIN           GPIO_Pin_0
#define G_PIN           GPIO_Pin_1
#define B_PIN           GPIO_Pin_5
#define RGB_PORT        GPIOB
#define K1_PIN          GPIO_Pin_0
#define K1_PORT         GPIOA
#define K2_PIN          GPIO_Pin_13
#define K2_PORT         GPIOC
#define DHT11_PIN       GPIO_Pin_6
#define DHT11_PORT      GPIOE

#define USART1_TX_PIN   GPIO_Pin_9
#define USART1_RX_PIN   GPIO_Pin_10
#define USART1_PORT     GPIOA
#define BAUDRATE        115200

/* ------------------------- shared state ---------------------------------- */
typedef struct
{
    uint8_t led_on;    /* KEY1 state: sequence running or not */
    uint8_t beep_on;   /* KEY2 state: buzzer on continuously  */
} SysState_t;

typedef struct
{
    uint8_t hum_int;
    uint8_t hum_dec;
    uint8_t temp_int;
    uint8_t temp_dec;
} DHT11_Data_t;

static SysState_t g_state = {0, 0};   /* protected by临界区 / critical section */

static QueueHandle_t qUartRx;         /* ISR -> Task_USART : received chars  */
static QueueHandle_t qSensor;         /* Task_SENSOR -> Task_USART          */

/* Red, Green, Blue, Yellow, Cyan, Magenta, White */
static const uint8_t ColorTable[7][3] =
{
    {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 1, 0},
    {0, 1, 1}, {1, 0, 1}, {1, 1, 1}
};

static uint8_t g_step  = 0;
static uint8_t g_phase = 0;   /* 0=on 200ms, 1=off 150ms, 2=white hold 1000ms */
static uint16_t g_ms   = 0;

typedef struct
{
    GPIO_TypeDef *port;
    uint16_t pin;
    uint8_t last_raw;
    uint8_t stable;
    uint8_t cnt;
} Key_TypeDef;

static Key_TypeDef K1 = {GPIOA, GPIO_Pin_0,  0, 0, 0};
static Key_TypeDef K2 = {GPIOC, GPIO_Pin_13, 0, 0, 0};

/* -------------------- microsecond delay (DWT) ---------------------------- */
static void Delay_Us(uint32_t us)
{
    uint32_t start = DWT->CYCCNT;
    uint32_t ticks = us * (SystemCoreClock / 1000000UL);
    while ((DWT->CYCCNT - start) < ticks);
}

static void DWT_Init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

/* =========================== LED========================================== */
/* Common-anode RGB: LOW lights a channel, HIGH turns it off */
static void LED_SetColor(uint8_t r, uint8_t g, uint8_t b)
{
    if (r) GPIO_ResetBits(RGB_PORT, R_PIN); else GPIO_SetBits(RGB_PORT, R_PIN);
    if (g) GPIO_ResetBits(RGB_PORT, G_PIN); else GPIO_SetBits(RGB_PORT, G_PIN);
    if (b) GPIO_ResetBits(RGB_PORT, B_PIN); else GPIO_SetBits(RGB_PORT, B_PIN);
}

static void LED_ShowStep(uint8_t on)
{
    if (on)
        LED_SetColor(ColorTable[g_step][0],
                     ColorTable[g_step][1],
                     ColorTable[g_step][2]);
    else
        LED_SetColor(0, 0, 0);
}

/* One 1 ms tick of the non-blocking 7-step sequence */
static void LED_SequenceTick(void)
{
    switch (g_phase)
    {
    case 0:                       /* LED on for 200 ms */
        if (++g_ms >= 200)
        {
            if (g_step == 6)
            {
                g_phase = 2;      /* keep white LED on */
            }
            else
            {
                LED_ShowStep(0);
                g_phase = 1;
            }
            g_ms = 0;
        }
        break;

    case 1:                       /* off for 150 ms, then next color */
        if (++g_ms >= 150)
        {
            if (++g_step > 6) g_step = 0;
            LED_ShowStep(1);
            g_phase = 0;
            g_ms = 0;
        }
        break;

    case 2:                       /* white LED stays on for 1000 ms */
        if (++g_ms >= 1000)
        {
            LED_ShowStep(0);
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

/* =========================== KEY========================================== */
/* Debounced scan, returns 1 only on a new press (active HIGH) */
static uint8_t KEY_Update(Key_TypeDef *k)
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

/* ========================== USART1======================================== */
static void USART1_Init(uint32_t baud)
{
    GPIO_InitTypeDef GPIO_InitStruct;
    USART_InitTypeDef USART_InitStruct;
    NVIC_InitTypeDef NVIC_InitStruct;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_USART1, ENABLE);

    GPIO_InitStruct.GPIO_Pin = USART1_TX_PIN;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(USART1_PORT, &GPIO_InitStruct);

    GPIO_InitStruct.GPIO_Pin = USART1_RX_PIN;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(USART1_PORT, &GPIO_InitStruct);

    USART_InitStruct.USART_BaudRate = baud;
    USART_InitStruct.USART_WordLength = USART_WordLength_8b;
    USART_InitStruct.USART_StopBits = USART_StopBits_1;
    USART_InitStruct.USART_Parity = USART_Parity_No;
    USART_InitStruct.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_InitStruct.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(USART1, &USART_InitStruct);

    USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);

    /* Priority 5: safely above the FreeRTOS syscall priority threshold */
    NVIC_InitStruct.NVIC_IRQChannel = USART1_IRQn;
    NVIC_InitStruct.NVIC_IRQChannelPreemptionPriority = 5;
    NVIC_InitStruct.NVIC_IRQChannelSubPriority = 0;
    NVIC_InitStruct.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStruct);

    USART_ClearFlag(USART1, USART_FLAG_TC);   /* avoid losing the first byte */
    USART_Cmd(USART1, ENABLE);
}

static void USART1_SendChar(uint8_t ch)
{
    while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);
    USART_SendData(USART1, ch);
}

static void USART1_SendString(const char *s)
{
    while (*s) USART1_SendChar((uint8_t)(*s++));
}

/* RXNE ISR: hand the byte to Task_USART through a queue (no blocking here) */
void USART1_IRQHandler(void)
{
    if (USART_GetITStatus(USART1, USART_IT_RXNE) != RESET)
    {
        uint8_t ch = (uint8_t)USART_ReceiveData(USART1);
        BaseType_t xHigherPriorityTaskWoken = pdFALSE;
        xQueueSendFromISR(qUartRx, &ch, &xHigherPriorityTaskWoken);
        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
}

/* ========================== DHT11========================================= */
static void DHT11_Mode(GPIOMode_TypeDef mode)
{
    GPIO_InitTypeDef GPIO_InitStruct;
    GPIO_InitStruct.GPIO_Pin = DHT11_PIN;
    GPIO_InitStruct.GPIO_Mode = mode;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(DHT11_PORT, &GPIO_InitStruct);
}

#define DHT11_H() GPIO_SetBits(DHT11_PORT, DHT11_PIN)
#define DHT11_L() GPIO_ResetBits(DHT11_PORT, DHT11_PIN)
#define DHT11_READ() (GPIO_ReadInputDataBit(DHT11_PORT, DHT11_PIN) ? 1 : 0)

/* Read one DHT11 frame. Call with interrupts disabled by caller's critical
 * section is not required here - the function enters it itself. */
static uint8_t DHT11_Read(DHT11_Data_t *out)
{
    uint8_t buf[5] = {0, 0, 0, 0, 0};
    uint8_t i, j;
    uint32_t t;

    taskENTER_CRITICAL();

    /* Start signal: master pulls LOW >=18 ms then HIGH 20~40 us */
    DHT11_Mode(GPIO_Mode_Out_PP);
    DHT11_L();
    Delay_Us(18000);
    DHT11_H();
    Delay_Us(30);
    DHT11_Mode(GPIO_Mode_IPU);

    /* Wait for the sensor response: LOW 80 us then HIGH 80 us */
    t = 200;
    while (DHT11_READ())
    {
        Delay_Us(1);
        if (--t == 0) { taskEXIT_CRITICAL(); return 0; }
    }
    t = 200;
    while (!DHT11_READ())
    {
        Delay_Us(1);
        if (--t == 0) { taskEXIT_CRITICAL(); return 0; }
    }

    /* Read 40 bits: 50 us low + 26~28 us(0) / 70 us(1) high */
    for (i = 0; i < 5; i++)
    {
        uint8_t val = 0;
        for (j = 0; j < 8; j++)
        {
            t = 100;
            while (!DHT11_READ())
            {
                Delay_Us(1);
                if (--t == 0) { taskEXIT_CRITICAL(); return 0; }
            }
            Delay_Us(40);                 /* sample in the middle of high */
            val <<= 1;
            if (DHT11_READ()) val |= 1;

            t = 100;                      /* wait for this bit's high to end */
            while (DHT11_READ())
            {
                Delay_Us(1);
                if (--t == 0) break;
            }
        }
        buf[i] = val;
    }

    taskEXIT_CRITICAL();

    if ((uint8_t)(buf[0] + buf[1] + buf[2] + buf[3]) != buf[4]) return 0;

    out->hum_int  = buf[0];
    out->hum_dec  = buf[1];
    out->temp_int = buf[2];
    out->temp_dec = buf[3];
    return 1;
}

/* ===================== hardware initialization============================ */
static void HW_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB |
                           RCC_APB2Periph_GPIOC | RCC_APB2Periph_GPIOE, ENABLE);

    /* PA8: buzzer, push-pull, initially OFF (LOW) */
    GPIO_InitStruct.GPIO_Pin = BEEP_PIN;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(BEEP_PORT, &GPIO_InitStruct);
    GPIO_ResetBits(BEEP_PORT, BEEP_PIN);

    /* PB0/PB1/PB5: RGB LED, initially all OFF (HIGH for common anode) */
    GPIO_InitStruct.GPIO_Pin = R_PIN | G_PIN | B_PIN;
    GPIO_Init(GPIOB, &GPIO_InitStruct);
    GPIO_SetBits(RGB_PORT, R_PIN | G_PIN | B_PIN);

    /* PA0 / PC13: keys, input pull-down, pressed = HIGH */
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IPD;
    GPIO_InitStruct.GPIO_Pin = K1_PIN;
    GPIO_Init(K1_PORT, &GPIO_InitStruct);
    GPIO_InitStruct.GPIO_Pin = K2_PIN;
    GPIO_Init(K2_PORT, &GPIO_InitStruct);

    /* PE6: DHT11 data, idle high (input pull-up); reconfigured per read */
    DHT11_Mode(GPIO_Mode_IPU);
    DHT11_H();
}

/* ============================ TASKS======================================= */

/* KEY task: scan buttons and toggle shared state */
static void Task_KEY(void *arg)
{
    (void)arg;
    while (1)
    {
        if (KEY_Update(&K1))
        {
            taskENTER_CRITICAL();
            if (g_state.led_on)          /* stop: all LEDs off */
            {
                g_state.led_on = 0;
                LED_ShowStep(0);
            }
            else                         /* start from red again */
            {
                g_state.led_on = 1;
                g_step = 0;
                g_phase = 0;
                g_ms = 0;
                LED_ShowStep(1);
            }
            taskEXIT_CRITICAL();
        }

        if (KEY_Update(&K2))
        {
            taskENTER_CRITICAL();
            g_state.beep_on = !g_state.beep_on;
            if (g_state.beep_on) GPIO_SetBits(BEEP_PORT, BEEP_PIN);
            else GPIO_ResetBits(BEEP_PORT, BEEP_PIN);
            taskEXIT_CRITICAL();
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

/* LED task: drive the 7-step sequence every millisecond */
static void Task_LED(void *arg)
{
    (void)arg;
    while (1)
    {
        uint8_t run;
        taskENTER_CRITICAL();
        run = g_state.led_on;
        if (run) LED_SequenceTick();
        taskEXIT_CRITICAL();
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

/* BEEP task: keep the buzzer output in sync with the shared state */
static void Task_BEEP(void *arg)
{
    (void)arg;
    while (1)
    {
        if (g_state.beep_on) GPIO_SetBits(BEEP_PORT, BEEP_PIN);
        else GPIO_ResetBits(BEEP_PORT, BEEP_PIN);
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

/* SENSOR task: sample DHT11 every 2 s and queue the result */
static void Task_SENSOR(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(1000));        /* let the sensor settle */
    while (1)
    {
        DHT11_Data_t data;
        if (DHT11_Read(&data))
        {
            xQueueSend(qSensor, &data, 0);  /* drop newest if queue is full */
        }
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

/* USART task: echo typed characters and print DHT11 readings */
static void Task_USART(void *arg)
{
    uint8_t ch;
    DHT11_Data_t data;
    char line[48];

    (void)arg;
    USART1_SendString("\r\nTask07 FreeRTOS main + peripheral tasks\r\n");
    USART1_SendString("Baud 115200 8-N-1. Type a char, MCU echoes it back.\r\n");
    USART1_SendString("KEY1 toggles LED, KEY2 toggles BEEP.\r\n");
    USART1_SendString("DHT11(PE6) temperature/humidity printed every 2s.\r\n");

    while (1)
    {
        if (xQueueReceive(qUartRx, &ch, 0) == pdTRUE)
        {
            USART1_SendChar(ch);            /* echo */
        }

        if (xQueueReceive(qSensor, &data, 0) == pdTRUE)
        {
            int n = snprintf(line, sizeof(line),
                             "DHT11: Hum %u.%u %%RH, Temp %u.%u C\r\n",
                             data.hum_int, data.hum_dec,
                             data.temp_int, data.temp_dec);
            if (n > 0) USART1_SendString(line);
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

/* ============================== main====================================== */
int main(void)
{
    /* FreeRTOS requires priority group 4 before creating any kernel object */
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);

    DWT_Init();
    HW_Init();

    qUartRx  = xQueueCreate(16, sizeof(uint8_t));
    qSensor  = xQueueCreate(4,  sizeof(DHT11_Data_t));

    USART1_Init(BAUDRATE);

    xTaskCreate(Task_KEY,    "KEY",    128, NULL, 4, NULL);
    xTaskCreate(Task_LED,    "LED",    128, NULL, 3, NULL);
    xTaskCreate(Task_BEEP,   "BEEP",   128, NULL, 2, NULL);
    xTaskCreate(Task_USART,  "USART",  256, NULL, 2, NULL);
    xTaskCreate(Task_SENSOR, "SENSOR", 256, NULL, 2, NULL);

    vTaskStartScheduler();   /* never returns if there is enough heap */

    for (;;);                 /* scheduler failed: out of heap */
}
