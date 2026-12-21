#include "dashboard_spl.h"

#include "bsp_ili9341_lcd.h"
#include "bsp_dht11.h"
#include "bsp_xpt2046.h"
#include "bsp_mpu6050.h"
#include "dashboard_font.h"

#include <stdio.h>

#define STUDENT_ID_STR "249051191047"

static const uint16_t CN_TEMP[]     = { 0x6E29, 0x5EA6, 0x0000 };                 /* 温度 */
static const uint16_t CN_HUMI[]     = { 0x6E7F, 0x5EA6, 0x0000 };                 /* 湿度 */
static const uint16_t CN_NAME[]     = { 0x59D3, 0x540D, 0x0000 };                 /* 姓名 */
static const uint16_t CN_ID[]       = { 0x5B66, 0x53F7, 0x0000 };                 /* 学号 */
static const uint16_t CN_UPTIME[]   = { 0x5DE5, 0x4F5C, 0x65F6, 0x957F, 0x0000 }; /* 工作时长 */
static const uint16_t CN_STU_NAME[] = { 0x9AD8, 0x94C2, 0x5BB8, 0x0000 };         /* 高铂宸 */
static const uint16_t CN_NEXT[]     = { 0x4E0B, 0x4E00, 0x9875, 0x0000 };         /* 下一页 */
static const uint16_t CN_RETURN[]   = { 0x8FD4, 0x56DE, 0x0000 };                 /* 返回 */
static const uint16_t CN_STEPS[]    = { 0x6B65, 0x6570, 0x0000 };                 /* 步数 */

/* 页面枚举：左=返回（上一页），右=下一页 */
typedef enum
{
    PAGE_SENSOR = 0U,   /* 第 1 页：温度/湿度/学号/工作时长 */
    PAGE_INFO,          /* 第 2 页：学号/姓名 */
    PAGE_STEPS          /* 第 3 页：步数 */
} dash_page_t;

#define PAGE_COUNT 3U

/* 按钮区域：整屏底部的左右两个大按钮 */
#define BTN_Y0        188U
#define BTN_Y1        235U
#define BTN_LEFT_X0   0U
#define BTN_LEFT_X1   159U
#define BTN_RIGHT_X0  160U
#define BTN_RIGHT_X1  319U

#define DASH_DHT_INTERVAL 2000U
#define DASH_STEP_INTERVAL 300U

static dash_page_t s_page;
static uint32_t s_last_dht_ms;
static uint32_t s_last_step_ms;
static uint32_t s_uptime_sec;
static uint32_t s_last_second_ms;
static uint8_t s_temp;
static uint8_t s_humi;
static uint8_t s_sensor_ok;
static uint8_t s_touch_was_pressed;   /* 上一周期的触摸状态，用于边沿检测 */

static void Dashboard_UpdateStepsValue(void);

static const dashboard_cn_glyph_t *Dashboard_FindGlyph(uint16_t code)
{
    uint32_t i;
    for (i = 0U; i < DASHBOARD_CN_FONT_COUNT; i++)
    {
        if (g_dashboard_cn_font[i].code == code)
        {
            return &g_dashboard_cn_font[i];
        }
    }
    return (const dashboard_cn_glyph_t *)0;
}

static uint16_t Dashboard_CnWidth(const uint16_t *codes, uint8_t scale)
{
    uint16_t count = 0U;
    const uint16_t *p = codes;

    while ((*p != 0U) && (count < 16U))
    {
        count++;
        p++;
    }
    return (uint16_t)(count * 16U * scale);
}

static void Dashboard_DrawCnText(uint16_t x, uint16_t y,
                                 const uint16_t *codes,
                                 uint16_t fg, uint16_t bg, uint8_t scale)
{
    uint16_t width = Dashboard_CnWidth(codes, scale);
    const uint16_t *p = codes;
    uint16_t cursor_x = x;

    if (scale == 0U)
    {
        scale = 1U;
    }

    LCD_Fill(x, y, (uint16_t)(x + width - 1U),
             (uint16_t)(y + 16U * scale - 1U), bg);

    while (*p != 0U)
    {
        const dashboard_cn_glyph_t *glyph = Dashboard_FindGlyph(*p++);
        uint8_t row;

        if (glyph != (const dashboard_cn_glyph_t *)0)
        {
            for (row = 0U; row < 16U; row++)
            {
                uint8_t b0 = glyph->data[row * 2U];
                uint8_t b1 = glyph->data[row * 2U + 1U];
                uint8_t col;

                for (col = 0U; col < 16U; col++)
                {
                    uint8_t bit = (col < 8U)
                                ? (uint8_t)((b0 >> (7U - col)) & 1U)
                                : (uint8_t)((b1 >> (15U - col)) & 1U);

                    if (bit != 0U)
                    {
                        uint16_t px = cursor_x + (uint16_t)col * scale;
                        uint16_t py = y + (uint16_t)row * scale;
                        LCD_Fill(px, py,
                                 (uint16_t)(px + scale - 1U),
                                 (uint16_t)(py + scale - 1U), fg);
                    }
                }
            }
        }

        cursor_x += 16U * scale;
    }
}

/* 画一个按钮：填充底色 + 居中文字 */
static void Dashboard_DrawButton(uint16_t x0, uint16_t x1,
                                 const uint16_t *text, uint16_t color)
{
    uint16_t tw = Dashboard_CnWidth(text, 1U);
    uint16_t tx = (uint16_t)(x0 + ((x1 - x0) - tw) / 2U);
    uint16_t ty = (uint16_t)(BTN_Y0 + ((BTN_Y1 - BTN_Y0) - 16U) / 2U);

    LCD_Fill(x0, BTN_Y0, x1, BTN_Y1, color);
    Dashboard_DrawCnText(tx, ty, text, LCD_COLOR_WHITE, color, 1U);
}

/* 顶部标题栏 */
static void Dashboard_DrawHeader(const uint16_t *title)
{
    LCD_Fill(0U, 0U, LCD_WIDTH - 1U, 31U, LCD_COLOR_BLUE);
    Dashboard_DrawCnText(8U, 8U, title, LCD_COLOR_WHITE, LCD_COLOR_BLUE, 1U);
}

/* 当前页面底部按钮：左=返回（上一页），右=下一页 */
static void Dashboard_DrawNavButtons(void)
{
    if (s_page > PAGE_SENSOR)
    {
        Dashboard_DrawButton(BTN_LEFT_X0, BTN_LEFT_X1, CN_RETURN, LCD_COLOR_BLUE);
    }
    else
    {
        LCD_Fill(BTN_LEFT_X0, BTN_Y0, BTN_LEFT_X1, BTN_Y1, LCD_COLOR_BLACK);
    }

    if (s_page < (dash_page_t)(PAGE_COUNT - 1U))
    {
        Dashboard_DrawButton(BTN_RIGHT_X0, BTN_RIGHT_X1, CN_NEXT, LCD_COLOR_BLUE);
    }
    else
    {
        LCD_Fill(BTN_RIGHT_X0, BTN_Y0, BTN_RIGHT_X1, BTN_Y1, LCD_COLOR_BLACK);
    }
}

/* 第 1 页静态部分：温度/湿度/学号/工作时长 */
static void Dashboard_DrawSensorPage(void)
{
    LCD_Clear(LCD_COLOR_BLACK);
    Dashboard_DrawHeader(CN_TEMP);

    Dashboard_DrawCnText(16U, 44U, CN_TEMP, LCD_COLOR_GRAY, LCD_COLOR_BLACK, 1U);
    Dashboard_DrawCnText(16U, 108U, CN_HUMI, LCD_COLOR_GRAY, LCD_COLOR_BLACK, 1U);

    Dashboard_DrawCnText(180U, 44U, CN_ID, LCD_COLOR_GRAY, LCD_COLOR_BLACK, 1U);
    LCD_ShowString(180U, 68U, 2U, STUDENT_ID_STR, LCD_COLOR_WHITE, LCD_COLOR_BLACK);

    Dashboard_DrawCnText(180U, 108U, CN_UPTIME, LCD_COLOR_GRAY, LCD_COLOR_BLACK, 1U);

    Dashboard_DrawNavButtons();
}

/* 第 2 页静态部分：学号/姓名 */
static void Dashboard_DrawInfoPage(void)
{
    LCD_Clear(LCD_COLOR_BLACK);
    Dashboard_DrawHeader(CN_ID);

    Dashboard_DrawCnText(24U, 48U, CN_ID, LCD_COLOR_GRAY, LCD_COLOR_BLACK, 1U);
    LCD_ShowString(24U, 68U, 2U, STUDENT_ID_STR, LCD_COLOR_WHITE, LCD_COLOR_BLACK);

    Dashboard_DrawCnText(24U, 104U, CN_NAME, LCD_COLOR_GRAY, LCD_COLOR_BLACK, 1U);
    Dashboard_DrawCnText(24U, 128U, CN_STU_NAME, LCD_COLOR_WHITE, LCD_COLOR_BLACK, 2U);

    Dashboard_DrawNavButtons();
}

/* 第 3 页静态部分：步数 */
static void Dashboard_DrawStepsPage(void)
{
    LCD_Clear(LCD_COLOR_BLACK);
    Dashboard_DrawHeader(CN_STEPS);

    Dashboard_DrawCnText(24U, 60U, CN_STEPS, LCD_COLOR_GRAY, LCD_COLOR_BLACK, 2U);

    Dashboard_DrawNavButtons();
    Dashboard_UpdateStepsValue();
}

/* 刷新第 1 页的动态数值 */
static void Dashboard_UpdateSensorValues(void)
{
    char buf[16];

    if (s_sensor_ok)
    {
        (void)snprintf(buf, sizeof(buf), "%02u C", (unsigned int)s_temp);
    }
    else
    {
        (void)snprintf(buf, sizeof(buf), "-- C");
    }
    LCD_Fill(16U, 64U, 150U, 103U, LCD_COLOR_BLACK);
    LCD_ShowString(16U, 64U, 2U, buf,
                   s_sensor_ok ? LCD_COLOR_GREEN : LCD_COLOR_RED, LCD_COLOR_BLACK);

    if (s_sensor_ok)
    {
        (void)snprintf(buf, sizeof(buf), "%02u %%", (unsigned int)s_humi);
    }
    else
    {
        (void)snprintf(buf, sizeof(buf), "-- %%");
    }
    LCD_Fill(16U, 128U, 150U, 167U, LCD_COLOR_BLACK);
    LCD_ShowString(16U, 128U, 2U, buf,
                   s_sensor_ok ? LCD_COLOR_GREEN : LCD_COLOR_RED, LCD_COLOR_BLACK);
}

static void Dashboard_UpdateUptime(void)
{
    char buf[16];
    unsigned int hour = (unsigned int)(s_uptime_sec / 3600U);
    unsigned int minute = (unsigned int)((s_uptime_sec % 3600U) / 60U);
    unsigned int second = (unsigned int)(s_uptime_sec % 60U);

    (void)snprintf(buf, sizeof(buf), "%02u:%02u:%02u", hour, minute, second);

    LCD_Fill(180U, 132U, 319U, 163U, LCD_COLOR_BLACK);
    LCD_ShowString(180U, 132U, 2U, buf, LCD_COLOR_WHITE, LCD_COLOR_BLACK);
}

static void Dashboard_UpdateStepsValue(void)
{
    char buf[16];
    uint32_t steps = MPU6050_GetSteps();

    (void)snprintf(buf, sizeof(buf), "%05u", (unsigned int)steps);
    LCD_Fill(24U, 96U, 295U, 143U, LCD_COLOR_BLACK);
    LCD_ShowString(24U, 96U, 3U, buf, LCD_COLOR_GREEN, LCD_COLOR_BLACK);
}

static void Dashboard_UpdateDht(void)
{
    uint8_t temp = 0U;
    uint8_t humi = 0U;

    if (DHT11_ReadData(&temp, &humi) == 0U)
    {
        s_temp = temp;
        s_humi = humi;
        s_sensor_ok = 1U;
    }
    else
    {
        s_sensor_ok = 0U;
    }
}

/* 触摸事件：在“新按下”边沿处理按钮点击 */
static void Dashboard_HandleTouch(void)
{
    uint8_t pressed = XPT2046_TouchDetect();
    uint16_t tx = 0U;
    uint16_t ty = 0U;

    if ((pressed == TOUCH_PRESSED) && (s_touch_was_pressed == 0U))
    {
        if (XPT2046_GetXY(&tx, &ty) != 0U)
        {
            if ((ty >= BTN_Y0) && (ty <= BTN_Y1))
            {
                /* 左按钮：返回上一页 */
                if ((tx >= BTN_LEFT_X0) && (tx <= BTN_LEFT_X1) &&
                    (s_page > PAGE_SENSOR))
                {
                    s_page = (dash_page_t)(s_page - 1U);
                    switch (s_page)
                    {
                        case PAGE_SENSOR:
                            Dashboard_DrawSensorPage();
                            Dashboard_UpdateSensorValues();
                            Dashboard_UpdateUptime();
                            break;
                        case PAGE_INFO:
                            Dashboard_DrawInfoPage();
                            break;
                        default:
                            break;
                    }
                }
                /* 右按钮：下一页 */
                else if ((tx >= BTN_RIGHT_X0) && (tx <= BTN_RIGHT_X1) &&
                         (s_page < (dash_page_t)(PAGE_COUNT - 1U)))
                {
                    s_page = (dash_page_t)(s_page + 1U);
                    if (s_page == PAGE_INFO)
                    {
                        Dashboard_DrawInfoPage();
                    }
                    else if (s_page == PAGE_STEPS)
                    {
                        Dashboard_DrawStepsPage();
                    }
                    else
                    {
                        /* 不会到这里 */
                    }
                }
            }
        }
    }

    s_touch_was_pressed = pressed;
}

void Dashboard_Init(uint32_t now_ms)
{
    s_last_second_ms = now_ms;
    s_last_dht_ms = now_ms - DASH_DHT_INTERVAL;
    s_last_step_ms = now_ms;
    s_uptime_sec = 0U;
    s_temp = 0U;
    s_humi = 0U;
    s_sensor_ok = 0U;
    s_touch_was_pressed = 0U;
    s_page = PAGE_SENSOR;

    Dashboard_DrawSensorPage();
    Dashboard_UpdateSensorValues();
    Dashboard_UpdateUptime();
}

void Dashboard_Process(uint32_t now_ms)
{
    uint32_t elapsed = now_ms - s_last_second_ms;

    /* 触摸检测（每次主循环调用，touch 内部自带消抖） */
    Dashboard_HandleTouch();

    /* 晃板计步：周期采样 + 消抖 */
    MPU6050_StepPoll(now_ms);
    if ((s_page == PAGE_STEPS) &&
        ((now_ms - s_last_step_ms) >= DASH_STEP_INTERVAL))
    {
        s_last_step_ms = now_ms;
        Dashboard_UpdateStepsValue();
    }

    /* 工作时长每秒更新 */
    if (elapsed >= 1000U)
    {
        uint32_t steps = elapsed / 1000U;
        s_last_second_ms += steps * 1000U;
        s_uptime_sec += steps;
        if (s_page == PAGE_SENSOR)
        {
            Dashboard_UpdateUptime();
        }
    }

    /* 温湿度每 2 秒更新 */
    if ((now_ms - s_last_dht_ms) >= DASH_DHT_INTERVAL)
    {
        s_last_dht_ms = now_ms;
        Dashboard_UpdateDht();
        if (s_page == PAGE_SENSOR)
        {
            Dashboard_UpdateSensorValues();
        }
    }
}
