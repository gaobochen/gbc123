#include "bsp_xpt2046.h"

/* XPT2046 通道命令字 */
#define XPT2046_CHANNEL_X 0x90U   /* 读 X 方向 */
#define XPT2046_CHANNEL_Y 0xD0U   /* 读 Y 方向 */

/* 多次采样次数 */
#define XPT2046_SAMPLE_TIMES 8U

/* 触摸检测状态 */
typedef enum
{
    TP_STATE_RELEASE = 0U,
    TP_STATE_WAITING,
    TP_STATE_PRESSED
} tp_state_t;

/* 屏幕扫描方向为横屏 320x240 (0x36=0x48)，对应野火扫描模式 6 的校准系数。
 * 若实际触摸有偏差，可按“触摸校准”重新测定这 6 个系数。 */
typedef struct
{
    float dx_x;
    float dx_y;
    float dx;
    float dy_x;
    float dy_y;
    float dy;
} tp_cal_t;

static const tp_cal_t s_tp_cal = { -0.001848f, 0.066984f, -12.807136f,
                                   -0.084858f, -0.000805f, 333.395386f };

static void XPT2046_DelayUS(volatile uint32_t cnt)
{
    while (cnt--)
    {
        volatile uint8_t i = 12U;
        while (i--)
        {
        }
    }
}

static void XPT2046_WriteByte(uint8_t cmd)
{
    uint8_t i;
    XPT2046_MOSI_LOW();
    XPT2046_CLK_LOW();
    for (i = 0U; i < 8U; i++)
    {
        if (((cmd >> (7U - i)) & 0x01U) != 0U)
        {
            XPT2046_MOSI_HIGH();
        }
        else
        {
            XPT2046_MOSI_LOW();
        }
        XPT2046_DelayUS(2U);
        XPT2046_CLK_HIGH();
        XPT2046_DelayUS(2U);
        XPT2046_CLK_LOW();
    }
}

static uint16_t XPT2046_ReadByte(void)
{
    uint8_t i;
    uint16_t value = 0U;

    XPT2046_MOSI_LOW();
    XPT2046_CLK_HIGH();
    for (i = 0U; i < 12U; i++)
    {
        XPT2046_CLK_LOW();
        XPT2046_DelayUS(2U);
        if (XPT2046_MISO_READ() != 0U)
        {
            value |= (uint16_t)(1U << (11U - i));
        }
        XPT2046_CLK_HIGH();
        XPT2046_DelayUS(2U);
    }
    return value;
}

static uint16_t XPT2046_ReadChannel(uint8_t channel)
{
    uint16_t adc;
    XPT2046_CS_LOW();
    XPT2046_WriteByte(channel);
    adc = XPT2046_ReadByte();
    XPT2046_CS_HIGH();
    return adc;
}

void XPT2046_Init(void)
{
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOD | RCC_APB2Periph_GPIOE, ENABLE);

    /* CLK / MOSI / CS 推挽输出 */
    gpio.GPIO_Pin = XPT2046_CLK_PIN | XPT2046_MOSI_PIN;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(XPT2046_CLK_PORT, &gpio);

    gpio.GPIO_Pin = XPT2046_CS_PIN;
    GPIO_Init(XPT2046_CS_PORT, &gpio);

    /* MISO / PENIRQ 上拉输入 */
    gpio.GPIO_Pin = XPT2046_MISO_PIN | XPT2046_IRQ_PIN;
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(XPT2046_MISO_PORT, &gpio);

    XPT2046_CS_HIGH();
    XPT2046_CLK_LOW();
}

uint8_t XPT2046_TouchDetect(void)
{
    static tp_state_t state = TP_STATE_RELEASE;
    static uint8_t cnt = 0U;
    uint8_t result = TOUCH_NOT_PRESSED;

    switch (state)
    {
        case TP_STATE_RELEASE:
            if (XPT2046_PEN_DOWN())
            {
                state = TP_STATE_WAITING;
                cnt = 0U;
            }
            break;

        case TP_STATE_WAITING:
            if (XPT2046_PEN_DOWN())
            {
                cnt++;
                if (cnt >= 3U)
                {
                    cnt = 0U;
                    state = TP_STATE_PRESSED;
                    result = TOUCH_PRESSED;
                }
            }
            else
            {
                cnt = 0U;
                state = TP_STATE_RELEASE;
            }
            break;

        case TP_STATE_PRESSED:
            if (XPT2046_PEN_DOWN())
            {
                result = TOUCH_PRESSED;
            }
            else
            {
                state = TP_STATE_RELEASE;
                cnt = 0U;
            }
            break;

        default:
            state = TP_STATE_RELEASE;
            break;
    }

    return result;
}

uint8_t XPT2046_GetXY(uint16_t *px, uint16_t *py)
{
    uint16_t xs[XPT2046_SAMPLE_TIMES];
    uint16_t ys[XPT2046_SAMPLE_TIMES];
    uint32_t sum_x = 0U;
    uint32_t sum_y = 0U;
    uint8_t i;
    float adc_x;
    float adc_y;
    int32_t x;
    int32_t y;

    if (!XPT2046_PEN_DOWN())
    {
        return 0U;
    }

    for (i = 0U; i < XPT2046_SAMPLE_TIMES; i++)
    {
        xs[i] = XPT2046_ReadChannel(XPT2046_CHANNEL_X);
        ys[i] = XPT2046_ReadChannel(XPT2046_CHANNEL_Y);
        sum_x += xs[i];
        sum_y += ys[i];
        XPT2046_DelayUS(20U);
    }

    adc_x = (float)sum_x / (float)XPT2046_SAMPLE_TIMES;
    adc_y = (float)sum_y / (float)XPT2046_SAMPLE_TIMES;

    x = (int32_t)(s_tp_cal.dx_x * adc_x + s_tp_cal.dx_y * adc_y + s_tp_cal.dx);
    y = (int32_t)(s_tp_cal.dy_x * adc_x + s_tp_cal.dy_y * adc_y + s_tp_cal.dy);

    if (x < 0) { x = 0; }
    if (y < 0) { y = 0; }
    if (x > 319) { x = 319; }
    if (y > 239) { y = 239; }

    *px = (uint16_t)x;
    *py = (uint16_t)y;
    return 1U;
}
