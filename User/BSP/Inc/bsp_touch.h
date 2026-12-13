#ifndef BSP_TOUCH_H
#define BSP_TOUCH_H

#include <stdbool.h>
#include <stdint.h>

/* Default Alientek Explorer STM32F407 2.8"/3.5" resistive touch (XPT2046) pins */
#ifndef TOUCH_SCK_PORT
#define TOUCH_SCK_PORT  GPIOB
#define TOUCH_SCK_PIN   GPIO_PIN_0
#endif
#ifndef TOUCH_PEN_PORT
#define TOUCH_PEN_PORT  GPIOB
#define TOUCH_PEN_PIN   GPIO_PIN_1
#endif
#ifndef TOUCH_MISO_PORT
#define TOUCH_MISO_PORT GPIOB
#define TOUCH_MISO_PIN  GPIO_PIN_2
#endif
#ifndef TOUCH_MOSI_PORT
#define TOUCH_MOSI_PORT GPIOF
#define TOUCH_MOSI_PIN  GPIO_PIN_11
#endif
#ifndef TOUCH_CS_PORT
#define TOUCH_CS_PORT   GPIOC
#define TOUCH_CS_PIN    GPIO_PIN_13
#endif

/* Fixed-point affine calibration: screen = (a*rx + b*ry + c) >> 16 */
typedef struct
{
    int32_t ax;
    int32_t bx;
    int32_t cx;
    int32_t ay;
    int32_t by;
    int32_t cy;
    uint32_t valid;
} TouchCalib;

void Touch_Init(void);
bool Touch_IsPressed(void);
bool Touch_ReadRaw(uint16_t *raw_x, uint16_t *raw_y);
bool Touch_ReadScreen(int16_t *x, int16_t *y);
void Touch_SetCalib(const TouchCalib *calib);
void Touch_GetCalib(TouchCalib *calib);
bool Touch_IsCalibrated(void);
bool Touch_ComputeCalib(const uint16_t raw_x[4], const uint16_t raw_y[4],
                        const int16_t scr_x[4], const int16_t scr_y[4],
                        TouchCalib *out);

#endif
