#include "bsp_dwt.h"
#include "main.h"

static uint32_t cycles_per_us;

void BSP_DWT_Init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    cycles_per_us = HAL_RCC_GetHCLKFreq() / 1000000U;
}

void BSP_DelayUs(uint16_t us)
{
    uint32_t target = (uint32_t)us * cycles_per_us;
    uint32_t start = DWT->CYCCNT;

    while ((uint32_t)(DWT->CYCCNT - start) < target)
    {
    }
}