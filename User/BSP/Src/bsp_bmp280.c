#include "bsp_bmp280.h"
#include "i2c.h"

#define BMP280_ADDR (0x76U << 1)
// BMP280 的 I2C 地址是 0x76，左移一位是因为 STM32 HAL 库要求地址是 8 位的，最低位是读写位。
static struct
{
    uint16_t t1, p1;
    int16_t t2, t3;
    int16_t p2, p3, p4, p5, p6, p7, p8, p9;
} cal;
// 这个结构体用来存储 BMP280 的校准参数，这些参数在传感器出厂时就已经写入了芯片中，需要在初始化时读取出来。
static uint16_t ReadU16(const uint8_t *data)
{
    return (uint16_t)(data[0] | ((uint16_t)data[1] << 8));
}

static HAL_StatusTypeDef ReadReg(uint8_t reg, uint8_t *data, uint16_t size)
{
    return HAL_I2C_Mem_Read(&hi2c1, BMP280_ADDR, reg,
                            I2C_MEMADD_SIZE_8BIT, data, size, 50);
}
//从 I2C 从设备的指定寄存器(或存储地址)读取数据
SensorStatus BMP280_Init(void)
{
    uint8_t id;
    uint8_t data[24];
    uint8_t mode = 0x33;

    if (ReadReg(0xD0, &id, 1) != HAL_OK)
        return SENSOR_NOT_RESPONDING;
    //总线探活（读芯片 ID）
    if (id != 0x58 || ReadReg(0x88, data, sizeof(data)) != HAL_OK)
        return SENSOR_READ_FAILED;
    //身份校验 + 一次性连读 24 字节校准区
    cal.t1 = ReadU16(data);
    cal.t2 = (int16_t)ReadU16(data + 2);
    cal.t3 = (int16_t)ReadU16(data + 4);
    cal.p1 = ReadU16(data + 6);
    cal.p2 = (int16_t)ReadU16(data + 8);
    cal.p3 = (int16_t)ReadU16(data + 10);
    cal.p4 = (int16_t)ReadU16(data + 12);
    cal.p5 = (int16_t)ReadU16(data + 14);
    cal.p6 = (int16_t)ReadU16(data + 16);
    cal.p7 = (int16_t)ReadU16(data + 18);
    cal.p8 = (int16_t)ReadU16(data + 20);
    cal.p9 = (int16_t)ReadU16(data + 22);
    //t1 和 p1 永远是正数，直接存进 uint16_t 就行；
    //其余 10 个参数（t2、t3、p2 ~ p9）可能是负数
    if (cal.p1 == 0)
        return SENSOR_READ_FAILED;
    //p1 为 0 的话，说明校准参数不合法，可能是读取失败了
    if (HAL_I2C_Mem_Write(&hi2c1, BMP280_ADDR, 0xF4, I2C_MEMADD_SIZE_8BIT,
                          &mode, 1, 50) != HAL_OK)//写入控制寄存器，设置为正常模式，温度和压力都开启，采样率 1x，滤波关闭
        return SENSOR_READ_FAILED;

    return SENSOR_OK;
}
// BMP280_Init() 函数的作用是初始化 BMP280 传感器，读取校准参数，并设置传感器为正常工作模式。
static int32_t ReadU20(const uint8_t *data)
{
    return ((int32_t)data[0] << 12)
         | ((int32_t)data[1] << 4)
         | (data[2] >> 4);
}
// BMP280 的温度和压力原始值都是 20 位的，存储在 3 个字节中，高位在前，低位在后。这个函数把 3 个字节的数据拼接成一个 32 位整数返回。
SensorStatus BMP280_Read(int32_t *temp_x100, uint32_t *pressure_pa)
{
    uint8_t data[6];

    if (ReadReg(0xF7, data, sizeof(data)) != HAL_OK)
        return SENSOR_READ_FAILED;
    //0xF7 ~ 0xF9 是气压 0xFA ~ 0xFC 是温度
    int32_t raw_p = ReadU20(data);
    int32_t raw_t = ReadU20(data + 3);
    if (raw_t == 0x80000 || raw_p == 0x80000)
        return SENSOR_READ_FAILED;
    //0x80000 是 BMP280 的原始值无效标记，如果读到这个值，说明读取失败了
    int64_t delta = (raw_t >> 4) - cal.t1;
    int64_t term1 = (((raw_t >> 3) - 2LL * cal.t1) * cal.t2) >> 11;
    int64_t term2 = (((delta * delta) >> 12) * cal.t3) >> 14;
    int64_t fine = term1 + term2;
    // 计算温度补偿值 fine，单位是 0.01 ℃，即乘以 100
    int64_t base = fine - 128000;
    int64_t offset = base * base * cal.p6
                   + base * cal.p5 * 131072LL
                   + cal.p4 * 34359738368LL;

    int64_t gain = ((base * base * cal.p3) >> 8)
                 + base * cal.p2 * 4096LL;
    gain = (((1LL << 47) + gain) * cal.p1) >> 33;
    if (gain == 0)
        return SENSOR_READ_FAILED;

    int64_t pressure = ((1048576LL - raw_p) * 2147483648LL - offset)
                     * 3125 / gain;
    int64_t scaled = pressure >> 13;
    int64_t corr1 = (cal.p9 * scaled * scaled) >> 25;
    int64_t corr2 = (cal.p8 * pressure) >> 19;
    pressure = ((pressure + corr1 + corr2) >> 8) + cal.p7 * 16LL;
    // 计算压力补偿值 pressure，单位是 Pa
    *temp_x100 = (int32_t)((fine * 5 + 128) >> 8);
    *pressure_pa = (uint32_t)((pressure + 128) >> 8);
    return SENSOR_OK;
}