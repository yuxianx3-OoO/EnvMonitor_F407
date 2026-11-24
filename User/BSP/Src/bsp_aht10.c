#include "bsp_aht10.h"
#include "i2c.h"

#define AHT10_ADDRESS (0x38U << 1)

static bool AHT10_ReadOnce(uint8_t frame[6])
{
    const uint16_t address = AHT10_ADDRESS;
    uint8_t status;
    uint8_t init[] = {0xE1, 0x08, 0x00};
    uint8_t measure[] = {0xAC, 0x33, 0x00};
    //通过硬件 hi2c1 向 AHT10 读取 1 个字节存入 status，超时时间设为 50ms
    if (HAL_I2C_Master_Receive(&hi2c1, address, &status, 1, 50) != HAL_OK)
    {
        return false;
    }

    if ((status & 0x08U) == 0U)// AHT10 未初始化
    {
        if (HAL_I2C_Master_Transmit(&hi2c1, address, init, sizeof(init), 50) != HAL_OK)
        {
            return false;
        }
        // 等待 AHT10 初始化完成，官方文档建议 40ms
        HAL_Delay(50);
    }

    if (HAL_I2C_Master_Transmit(&hi2c1, address, measure, sizeof(measure), 50) != HAL_OK)
    {
        return false;
    }
    // 等待 AHT10 测量完成，官方文档建议 75ms
    uint32_t started_at = HAL_GetTick();
    HAL_Delay(85);

    for (;;)
    {
        //总耗时达到 150ms 传感器还没算完，立刻判定忙超时
        if (HAL_GetTick() - started_at >= 150U)
        {
            return false;
        }

        if (HAL_I2C_Master_Receive(&hi2c1, address, &status, 1, 20) != HAL_OK)
        {
            return false;
        }
        //不忙
        if ((status & 0x80U) == 0U)
        {
            break;
        }

        HAL_Delay(5);
    }

    if (HAL_I2C_Master_Receive(&hi2c1, address, frame, 6, 50) != HAL_OK)
    {
        return false;
    }
    // 检查状态字节的标志位，bit7=0表示不忙，bit3=1表示校准成功
    return (frame[0] & 0x88U) == 0x08U;
}
bool BSP_AHT10_Read(int32_t *temperature_x10, uint32_t *humidity_x10)
{
    uint8_t frame[6];
    //失败后软复位，最多尝试 3 次
    bool read_ok = false;

    for (uint32_t attempt = 1U; attempt <= 3U; attempt++)
    {
        if (AHT10_ReadOnce(frame))
        {
            read_ok = true;
            break;
        }

        if (attempt < 3U)
        {
            uint8_t reset = 0xBA;// 软复位命令
            HAL_I2C_Master_Transmit(&hi2c1, AHT10_ADDRESS, &reset, 1, 20);
            HAL_Delay(30);
        }
    }

    if (!read_ok)
    {
        return false;
    }

    //湿度 20 位拼接
    uint32_t humidity_raw = ((uint32_t)frame[1] << 12) |
                            ((uint32_t)frame[2] << 4) | (frame[3] >> 4);
    //温度 20 位拼接
    uint32_t temperature_raw = ((uint32_t)(frame[3] & 0x0FU) << 16) |
                               ((uint32_t)frame[4] << 8) | frame[5];

    *humidity_x10 = (humidity_raw * 1000U) >> 20;
    *temperature_x10 = (int32_t)((temperature_raw * 2000U) >> 20) - 500;
    return true;
}
//用来判断传感器物理上是不是还挂在总线上
static SensorStatus AHT10_SelfTest(void)
{
    if (HAL_I2C_IsDeviceReady(&hi2c1, AHT10_ADDRESS, 1, 20) == HAL_OK)
    {
        return SENSOR_OK;
    }
    return SENSOR_NOT_RESPONDING;
}
//直接调用 AHT10_SelfTest() 检查设备是否就绪
static SensorStatus AHT10_Init(void)
{
    return AHT10_SelfTest();
}
/*调用底层 BSP_AHT10_Read 读取温湿度原始数据
并通过指针 sample 把结果写回外部变量*/
static SensorStatus AHT10_ReadSample(SensorSample *sample)
{
    int32_t temperature_x10;
    uint32_t humidity_x10;

    if (!BSP_AHT10_Read(&temperature_x10, &humidity_x10))
    {
        if (AHT10_SelfTest() != SENSOR_OK)
        {
            return SENSOR_NOT_RESPONDING;// 设备无应答（例如上电探测不到或 SDA 物理断开）
        }
        return SENSOR_READ_FAILED;// 通信过程中读取失败或忙超时
    }

    sample->primary_x10 = temperature_x10;
    sample->secondary_x10 = (int32_t)humidity_x10;
    return SENSOR_OK;
}

static const char *AHT10_GetInfo(void)
{
    return "AHT10 T(0.1C) RH(0.1%RH)";
}
//将上述 4 个函数赋值给 SensorDriver 结构体中的函数指针
const SensorDriver AHT10_Driver = {
    .init = AHT10_Init,
    .read = AHT10_ReadSample,
    .self_test = AHT10_SelfTest,
    .get_info = AHT10_GetInfo
};