#include "bsp_bh1750.h"
#include "i2c.h"

#define BH1750_ADDR (0x23U << 1)

SensorStatus BH1750_Init(void)
{
    uint8_t command = 0x10;

    if (HAL_I2C_Master_Transmit(&hi2c1, BH1750_ADDR, &command, 1, 50) != HAL_OK)
    {
        return SENSOR_NOT_RESPONDING;
    }
    return SENSOR_OK;
}

SensorStatus BH1750_Read(SensorSample *sample)
{
    uint8_t data[2];

    if (HAL_I2C_Master_Receive(&hi2c1, BH1750_ADDR, data, 2, 50) != HAL_OK)
    {
        return SENSOR_READ_FAILED;
    }

    uint16_t raw = ((uint16_t)data[0] << 8) | data[1];
    sample->primary_x10 = (int32_t)raw * 25 / 3;
    sample->secondary_x10 = 0;
    return SENSOR_OK;
}