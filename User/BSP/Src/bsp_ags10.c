#include "bsp_ags10.h"
#include "i2c.h"

#define AGS10_ADDR (0x1AU << 1)

static uint8_t AGS10_Crc8(const uint8_t *data)
{
    uint8_t crc = 0xFF;

    for (unsigned index = 0; index < 4; index++)
    {
        crc ^= data[index];
        for (unsigned bit = 0; bit < 8; bit++)
        {
            crc = (crc & 0x80U) ? (crc << 1) ^ 0x31U : crc << 1;
        }
    }
    return crc;
}

HAL_StatusTypeDef AGS10_StartRead(void)
{
    uint8_t command = 0x00;
    return HAL_I2C_Master_Transmit(&hi2c2, AGS10_ADDR, &command, 1, 50);
}

HAL_StatusTypeDef AGS10_GetTvoc(uint32_t *ppb)
{
    uint8_t frame[5];
    HAL_StatusTypeDef status =
        HAL_I2C_Master_Receive(&hi2c2, AGS10_ADDR, frame, sizeof(frame), 50);

    if (status != HAL_OK)
        return status;
    if (AGS10_Crc8(frame) != frame[4])
        return HAL_ERROR;
    if (frame[0] & 0x01U)
        return HAL_BUSY;

    *ppb = ((uint32_t)frame[1] << 16)
         | ((uint32_t)frame[2] << 8)
         | frame[3];
    return HAL_OK;
}