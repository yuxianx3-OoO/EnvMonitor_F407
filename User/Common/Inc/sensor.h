#ifndef SENSOR_H
#define SENSOR_H

#include <stdint.h>

typedef enum
{
    SENSOR_OK,
    SENSOR_NOT_RESPONDING,//设备无应答（例如上电探测不到或 SDA 物理断开）；
    SENSOR_READ_FAILED//通信过程中读取失败或忙超时
} SensorStatus;
//双通道定点采样结构体
typedef struct
{
    int32_t primary_x10;
    int32_t secondary_x10;
} SensorSample;

typedef struct
{
    SensorStatus (*init)(void);
    SensorStatus (*read)(SensorSample *sample);
    SensorStatus (*self_test)(void);
    const char *(*get_info)(void);
} SensorDriver;

#endif