#include "dashboard_spl.h"

#include "bsp_ili9341_lcd.h"
#include "bsp_dht11.h"
#include "dashboard_font.h"

#include <stdio.h>

#define STUDENT_ID_STR "249051191047"

static const uint16_t CN_TEMP[]     = { 0x6E29, 0x5EA6, 0x0000 };                 /* 温度 */
static const uint16_t CN_HUMI[]     = { 0x6E7F, 0x5EA6, 0x0000 };                 /* 湿度 */
static const uint16_t CN_NAME[]     = { 0x59D3, 0x540D, 0x0000 };                 /* 姓名 */
static const uint16_t CN_ID[]       = { 0x5B66, 0x53F7, 0x0000 };                 /* 学号 */
static const uint16_t CN_UPTIME[]   = { 0x5DE5, 0x4F5C, 0x65F6, 0x957F, 0x0000 }; /* 工作时长 */
static const uint16_t CN_STU_NAME[] = { 0x9AD8, 0x94C2, 0x5BB8, 0x0000 };         /* 高铂宸 */

#define DASH_SPLIT_X      159U
#define DASH_LEFT_X       16U
#define DASH_RIGHT_X      176U
#define DASH_HEADER_H     31U
#define DASH_TEMP_Y       56U
#define DASH_HUMI_Y       144U
#define DASH_NAME_Y       56U
#define DASH_ID_Y         120U
#define DASH_UPTIME_LBL_Y 168U
#define DASH_UPTIME_Y     196U
#define DASH_DHT_INTERVAL 2000U

static uint32_t s_last_second_ms;
static uint32_t s_last_dht_ms;
static uint32_t s_uptime_sec;
static uint8_t s_temp;
static uint8_t s_humi;
static uint8_t s_sensor_ok;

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

static void Dashboard_DrawStatic(void)
{
    LCD_Clear(LCD_COLOR_BLACK);

    LCD_Fill(DASH_SPLIT_X, 0U, DASH_SPLIT_X, LCD_HEIGHT - 1U, LCD_COLOR_WHITE);

    LCD_Fill(0U, 0U, DASH_SPLIT_X - 1U, DASH_HEADER_H, LCD_COLOR_BLUE);
    LCD_Fill(DASH_SPLIT_X + 1U, 0U, LCD_WIDTH - 1U, DASH_HEADER_H, LCD_COLOR_BLUE);

    Dashboard_DrawCnText(16U, 8U, CN_TEMP, LCD_COLOR_WHITE, LCD_COLOR_BLUE, 1U);
    Dashboard_DrawCnText(88U, 8U, CN_HUMI, LCD_COLOR_WHITE, LCD_COLOR_BLUE, 1U);
    Dashboard_DrawCnText(DASH_RIGHT_X, 8U, CN_NAME, LCD_COLOR_WHITE, LCD_COLOR_BLUE, 1U);
    Dashboard_DrawCnText(256U, 8U, CN_ID, LCD_COLOR_WHITE, LCD_COLOR_BLUE, 1U);

    Dashboard_DrawCnText(DASH_RIGHT_X, DASH_NAME_Y, CN_STU_NAME,
                         LCD_COLOR_WHITE, LCD_COLOR_BLACK, 2U);

    LCD_ShowString(DASH_RIGHT_X, DASH_ID_Y, 2U, STUDENT_ID_STR,
                   LCD_COLOR_WHITE, LCD_COLOR_BLACK);

    Dashboard_DrawCnText(DASH_RIGHT_X, DASH_UPTIME_LBL_Y, CN_UPTIME,
                         LCD_COLOR_GRAY, LCD_COLOR_BLACK, 1U);
}

static void Dashboard_DrawTempHum(void)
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
    LCD_Fill(DASH_LEFT_X, DASH_TEMP_Y - 4U, 151U, DASH_TEMP_Y + 39U, LCD_COLOR_BLACK);
    LCD_ShowString(DASH_LEFT_X, DASH_TEMP_Y, 2U, buf,
                   s_sensor_ok ? LCD_COLOR_GREEN : LCD_COLOR_RED, LCD_COLOR_BLACK);

    if (s_sensor_ok)
    {
        (void)snprintf(buf, sizeof(buf), "%02u %%", (unsigned int)s_humi);
    }
    else
    {
        (void)snprintf(buf, sizeof(buf), "-- %%");
    }
    LCD_Fill(DASH_LEFT_X, DASH_HUMI_Y - 4U, 151U, DASH_HUMI_Y + 39U, LCD_COLOR_BLACK);
    LCD_ShowString(DASH_LEFT_X, DASH_HUMI_Y, 2U, buf,
                   s_sensor_ok ? LCD_COLOR_GREEN : LCD_COLOR_RED, LCD_COLOR_BLACK);
}

static void Dashboard_DrawUptime(void)
{
    char buf[16];
    unsigned int hour = (unsigned int)(s_uptime_sec / 3600U);
    unsigned int minute = (unsigned int)((s_uptime_sec % 3600U) / 60U);
    unsigned int second = (unsigned int)(s_uptime_sec % 60U);

    (void)snprintf(buf, sizeof(buf), "%02u:%02u:%02u", hour, minute, second);

    LCD_Fill(DASH_RIGHT_X, DASH_UPTIME_Y - 4U, 319U, DASH_UPTIME_Y + 27U, LCD_COLOR_BLACK);
    LCD_ShowString(DASH_RIGHT_X, DASH_UPTIME_Y, 2U, buf,
                   LCD_COLOR_WHITE, LCD_COLOR_BLACK);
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

    Dashboard_DrawTempHum();
}

void Dashboard_Init(uint32_t now_ms)
{
    s_last_second_ms = now_ms;
    s_last_dht_ms = now_ms - DASH_DHT_INTERVAL;
    s_uptime_sec = 0U;
    s_temp = 0U;
    s_humi = 0U;
    s_sensor_ok = 0U;

    Dashboard_DrawStatic();
    Dashboard_DrawTempHum();
    Dashboard_DrawUptime();
}

void Dashboard_Process(uint32_t now_ms)
{
    uint32_t elapsed = now_ms - s_last_second_ms;

    if (elapsed >= 1000U)
    {
        uint32_t steps = elapsed / 1000U;
        s_last_second_ms += steps * 1000U;
        s_uptime_sec += steps;
        Dashboard_DrawUptime();
    }

    if ((now_ms - s_last_dht_ms) >= DASH_DHT_INTERVAL)
    {
        s_last_dht_ms = now_ms;
        Dashboard_UpdateDht();
    }
}
