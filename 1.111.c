#include "stm32f10x.h"

#include "bsp_systick.h"
#include "bsp_ili9341_lcd.h"
#include "bsp_dht11.h"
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

    Dashboard_Init(GetTickMs());

    while (1)
    {
        Dashboard_Process(GetTickMs());
    }
}
