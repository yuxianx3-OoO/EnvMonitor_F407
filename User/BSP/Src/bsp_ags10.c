#include "bsp_ags10.h"
#include "i2c.h"
#include "cmsis_os.h"
#include <string.h>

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

HAL_StatusTypeDef AGS10_GetTvocRaw(uint32_t *ppb, uint8_t raw_frame[5])
{
    uint8_t frame[5];
    HAL_StatusTypeDef status =
        HAL_I2C_Master_Receive(&hi2c2, AGS10_ADDR, frame, sizeof(frame), 50);

    if (status != HAL_OK)
        return status;
    if (raw_frame)
        memcpy(raw_frame, frame, sizeof(frame));
    if (AGS10_Crc8(frame) != frame[4])
        return HAL_ERROR;
    if ((frame[0] & 0x01U) != 0U)
        return HAL_BUSY;
    if ((frame[0] & 0x0EU) != 0U)
        return HAL_ERROR;

    *ppb = ((uint32_t)frame[1] << 16)
         | ((uint32_t)frame[2] << 8)
         | frame[3];
    return HAL_OK;
}

HAL_StatusTypeDef AGS10_GetTvoc(uint32_t *ppb)
{
    return AGS10_GetTvocRaw(ppb, NULL);
}

HAL_StatusTypeDef AGS10_ReadResistance(uint32_t *ohms_x100)
{
    uint8_t cmd = 0x20;
    uint8_t frame[5];
    HAL_StatusTypeDef st = HAL_I2C_Master_Transmit(&hi2c2, AGS10_ADDR, &cmd, 1, 50);
    if (st != HAL_OK) return st;
    osDelay(40);
    st = HAL_I2C_Master_Receive(&hi2c2, AGS10_ADDR, frame, sizeof(frame), 50);
    if (st != HAL_OK) return st;
    if (AGS10_Crc8(frame) != frame[4]) return HAL_ERROR;
    if (ohms_x100)
    {
        *ohms_x100 = ((uint32_t)frame[0] << 24)
                   | ((uint32_t)frame[1] << 16)
                   | ((uint32_t)frame[2] << 8)
                   | frame[3];
    }
    return HAL_OK;
}

HAL_StatusTypeDef AGS10_ZeroCalibrate(bool factory_reset)
{
    return AGS10_SetZeroResistance(factory_reset ? 0xFFFFU : 0x0000U);
}

HAL_StatusTypeDef AGS10_SetZeroResistance(uint16_t ohms_x100)
{
    uint8_t cmd[6] = {
        0x01U,
        0x00U,
        0x0CU,
        (uint8_t)(ohms_x100 >> 8),
        (uint8_t)(ohms_x100 & 0xFFU),
        0x00U
    };
    cmd[5] = AGS10_Crc8(&cmd[1]);
    return HAL_I2C_Master_Transmit(&hi2c2, AGS10_ADDR, cmd, sizeof(cmd), 50);
}
