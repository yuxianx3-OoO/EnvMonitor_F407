#ifndef ENV_DISPLAY_H
#define ENV_DISPLAY_H

#include <stdbool.h>
#include <stdint.h>

#define DISPLAY_WIDTH  240U
#define DISPLAY_HEIGHT 320U

void Display_Init(void);
void Display_Test(void);
uint16_t Display_Id(void);
uint32_t Display_FrameMs(void);
void Display_SetWindow(unsigned left, unsigned top, unsigned right, unsigned bottom);
volatile uint16_t *Display_DataReg(void);
void Display_SetBacklight(bool on);
bool Display_IsBacklightOn(void);
void Display_SensorLine(unsigned int row, const char *line);
void Display_Progress(unsigned int percent);
typedef enum { OTA_IDLE, OTA_DOWNLOADING, OTA_VERIFYING, OTA_ROLLBACK, OTA_FAILED } OtaScreen;
void Display_Ota(OtaScreen state, unsigned int percent, unsigned int error);
void Display_Line(int start_x, int start_y, int end_x, int end_y, uint16_t color);

#endif
