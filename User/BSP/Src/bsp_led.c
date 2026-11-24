#include "bsp_led.h"
#include "main.h"

void BSP_StatusLed_Toggle(void)
{
    HAL_GPIO_TogglePin(LED0_GPIO_Port, LED0_Pin);
}