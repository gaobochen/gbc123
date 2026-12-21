#include "stm32f10x.h"

#include "bsp_systick.h"
#include "bsp_ili9341_lcd.h"
#include "bsp_dht11.h"
#include "bsp_xpt2046.h"
#include "bsp_mpu6050.h"
#include "dashboard_spl.h"

/**
  * @brief  主函数
  * @param  无
  * @retval 无
  */
int main(void)
{
    SysTick_Init();

    LCD_Init();
    DHT11_Init();
    XPT2046_Init();
    MPU6050_Init();

    Dashboard_Init(GetTickMs());

    while (1)
    {
        /* 触摸翻页 + 温湿度/工作时长刷新 + 晃板计步 */
        Dashboard_Process(GetTickMs());
    }
}
