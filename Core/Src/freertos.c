/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "usart.h"
#include "bsp_led.h"
#include <stdio.h>
#include "bsp_uart_rx.h"
#include <string.h>
#include "bsp_aht10.h"
#include "bsp_bh1750.h"
#include "bsp_bmp280.h"
#include "i2c.h"
#include "bsp_ags10.h"
#include "adc.h"
#include "tim.h"
#include "rtc.h"
#include "display.h"
#include "bsp_settings.h"
#include "eth_net.h"
#include "bsp_nor.h"
#include "bsp_modbus.h"
#include "modbus_rtu.h"
#include "env_sample.h"
#include "env_network.h"
#include "env_update.h"
#include "env_config.h"
#include "app_bridge.h"
#include "gui.h"
#include "elog.h"
#include <stdatomic.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
typedef struct
{
    uint32_t released_at;
    uint32_t held_ticks;
    const char *reply;// 这个按键事件对应的回复字符串
    char sensor_line[80];

} KeyRecord;

typedef enum
{
    LOG_LEVEL_OFF,
    LOG_LEVEL_ERROR,
    LOG_LEVEL_WARN,
    LOG_LEVEL_INFO
} LogLevel;


/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define KEY0_CHANGED_FLAG  1U
#define KEY_LONG_TICKS  1000U
#define KEY_CALIB_TICKS 3000U
#define TVOC_ZERO_FLAG  (1U << 1)
#define DISPLAY_TEST_FLAG (1U << 2)
#define SAMPLE_READY (1U << 0)
#define DISPLAY_READY (1U << 1)
#define NETWORK_READY (1U << 2)
#define REPORT_DUE (1U << 3)
#define HEALTH_SENSOR (1U << 4)
#define HEALTH_DISPLAY (1U << 5)
#define HEALTH_LOG (1U << 6)
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
static volatile uint32_t rx_total = 0;
static uint32_t stress_left;
static uint32_t stress_errors;
static volatile uint8_t rx_last_byte = 0;
static volatile uint32_t rx_errors = 0;
static volatile uint32_t log_dropped = 0;// 记录 logTask 里丢弃的日志条数
static volatile LogLevel log_level = LOG_LEVEL_INFO;
static atomic_uint sample_dropped;
static atomic_uint sample_irq_dropped;
static atomic_uint max_i2c_wait;
static atomic_uint st_aht10;
static atomic_uint st_bh1750;
static atomic_uint st_bmp280;
static atomic_uint st_ags10;
static atomic_uint st_nor;
static uint8_t ags_last_frame[5];
static uint32_t ags_last_ppb;
static uint32_t ags_last_res_x100;
static atomic_uint ags_cmd_req; /* 1=zero cal, 2=factory reset, 3=read resistance */
static uint16_t modbus_snapshot[10];


/* USER CODE END Variables */
/* Definitions for defaultTask */
osThreadId_t defaultTaskHandle;
const osThreadAttr_t defaultTask_attributes = {
  .name = "defaultTask",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for logTask */
osThreadId_t logTaskHandle;
const osThreadAttr_t logTask_attributes = {
  .name = "logTask",
  .stack_size = 384 * 4,
  .priority = (osPriority_t) osPriorityBelowNormal,
};
/* Definitions for uartRxTask */
osThreadId_t uartRxTaskHandle;
const osThreadAttr_t uartRxTask_attributes = {
  .name = "uartRxTask",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for sensorTask */
osThreadId_t sensorTaskHandle;
const osThreadAttr_t sensorTask_attributes = {
  .name = "sensorTask",
  .stack_size = 768 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
osThreadId_t displayTaskHandle;
const osThreadAttr_t displayTask_attributes = {
  .name = "guiTask", .stack_size = 1024 * 4, .priority = osPriorityLow
};
osThreadId_t cfgTaskHandle;
const osThreadAttr_t cfgTask_attributes = {
  .name = "cfgTask", .stack_size = 384 * 4, .priority = osPriorityBelowNormal
};
osThreadId_t networkTaskHandle;
const osThreadAttr_t networkTask_attributes = {
  .name = "networkTask", .stack_size = 1280 * 4, .priority = osPriorityNormal
};
osThreadId_t watchdogTaskHandle;
const osThreadAttr_t watchdogTask_attributes = {
  .name = "watchdogTask", .stack_size = 256 * 4, .priority = osPriorityBelowNormal
};
osMessageQueueId_t displayQueueHandle;
const osMessageQueueAttr_t displayQueue_attributes = { .name = "displayQueue" };
osMessageQueueId_t cfgQueueHandle;
const osMessageQueueAttr_t cfgQueue_attributes = { .name = "cfgQueue" };
osMessageQueueId_t cfgResultQueueHandle;
const osMessageQueueAttr_t cfgResultQueue_attributes = { .name = "cfgResultQueue" };
osMessageQueueId_t uploadQueueHandle;
const osMessageQueueAttr_t uploadQueue_attributes = { .name = "uploadQueue" };
osMutexId_t i2cMutexHandle;
const osMutexAttr_t i2cMutex_attributes = { .name = "i2cMutex", .attr_bits = osMutexPrioInherit };
osMutexId_t flashMutexHandle;
const osMutexAttr_t flashMutex_attributes = { .name = "flashMutex", .attr_bits = osMutexPrioInherit };
osMutexId_t norMutexHandle;
const osMutexAttr_t norMutex_attributes = { .name = "norMutex", .attr_bits = osMutexPrioInherit };
osEventFlagsId_t systemEventsHandle;
const osEventFlagsAttr_t systemEvents_attributes = { .name = "systemEvents" };
osTimerId_t serviceTimerHandle;
const osTimerAttr_t serviceTimer_attributes = { .name = "serviceTimer" };
/* Definitions for key_log_queue */
osMessageQueueId_t key_log_queueHandle;
const osMessageQueueAttr_t key_log_queue_attributes = {
  .name = "key_log_queue"
};
/* Definitions for uartRxQueue */
osMessageQueueId_t uartRxQueueHandle;
const osMessageQueueAttr_t uartRxQueue_attributes = {
  .name = "uartRxQueue"
};
/* Definitions for rtcSampleSem */
osSemaphoreId_t rtcSampleSemHandle;
const osSemaphoreAttr_t rtcSampleSem_attributes = {
  .name = "rtcSampleSem"
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */
static void RunCommand(const char *line);
static void QueueSample(osMessageQueueId_t queue, const EnvSample *sample);
static void LockI2c(void);
/* USER CODE END FunctionPrototypes */

void StartDefaultTask(void *argument);
void StartLogTask(void *argument);
void StartUartRxTask(void *argument);
void StartSensorTask(void *argument);
void StartDisplayTask(void *argument);
void StartCfgTask(void *argument);
void StartNetworkTask(void *argument);
void StartWatchdogTask(void *argument);
void ServiceTimerCallback(void *argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */
  log_level = (LogLevel)Settings_LoadLevel(LOG_LEVEL_INFO);

  /* USER CODE END Init */

  i2cMutexHandle = osMutexNew(&i2cMutex_attributes);
  flashMutexHandle = osMutexNew(&flashMutex_attributes);
  norMutexHandle = osMutexNew(&norMutex_attributes);
  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* Create the semaphores(s) */
  /* creation of rtcSampleSem */
  rtcSampleSemHandle = osSemaphoreNew(8, 0, &rtcSampleSem_attributes);

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  serviceTimerHandle = osTimerNew(ServiceTimerCallback, osTimerPeriodic, NULL, &serviceTimer_attributes);
  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* Create the queue(s) */
  /* creation of key_log_queue */
  key_log_queueHandle = osMessageQueueNew (8, sizeof(KeyRecord), &key_log_queue_attributes);

  /* creation of uartRxQueue */
  uartRxQueueHandle = osMessageQueueNew (1, sizeof(uint16_t), &uartRxQueue_attributes);
  displayQueueHandle = osMessageQueueNew(2, sizeof(EnvSample), &displayQueue_attributes);
  cfgQueueHandle = osMessageQueueNew(4, sizeof(CfgRequest), &cfgQueue_attributes);
  cfgResultQueueHandle = osMessageQueueNew(4, sizeof(CfgResult), &cfgResultQueue_attributes);
  uploadQueueHandle = osMessageQueueNew(2, sizeof(EnvSample), &uploadQueue_attributes);

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of defaultTask */
  defaultTaskHandle = osThreadNew(StartDefaultTask, NULL, &defaultTask_attributes);

  /* creation of logTask */
  logTaskHandle = osThreadNew(StartLogTask, NULL, &logTask_attributes);

  /* creation of uartRxTask */
  uartRxTaskHandle = osThreadNew(StartUartRxTask, NULL, &uartRxTask_attributes);

  /* creation of sensorTask */
  sensorTaskHandle = osThreadNew(StartSensorTask, NULL, &sensorTask_attributes);
  displayTaskHandle = osThreadNew(StartDisplayTask, NULL, &displayTask_attributes);
  cfgTaskHandle = osThreadNew(StartCfgTask, NULL, &cfgTask_attributes);
  networkTaskHandle = osThreadNew(StartNetworkTask, NULL, &networkTask_attributes);
  watchdogTaskHandle = osThreadNew(StartWatchdogTask, NULL, &watchdogTask_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  /* USER CODE END RTOS_THREADS */

  systemEventsHandle = osEventFlagsNew(&systemEvents_attributes);
  /* USER CODE BEGIN RTOS_EVENTS */
  if (!i2cMutexHandle || !flashMutexHandle || !norMutexHandle || !rtcSampleSemHandle || !serviceTimerHandle ||
      !key_log_queueHandle || !uartRxQueueHandle || !displayQueueHandle || !cfgQueueHandle || !cfgResultQueueHandle ||
      !uploadQueueHandle || !systemEventsHandle || !defaultTaskHandle || !logTaskHandle ||
      !uartRxTaskHandle || !sensorTaskHandle || !displayTaskHandle || !cfgTaskHandle || !networkTaskHandle ||
      !watchdogTaskHandle)
      Error_Handler();
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the defaultTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
  /* USER CODE BEGIN StartDefaultTask */
  GPIO_PinState stable_level = GPIO_PIN_SET;
  uint32_t pressed_at = 0;
  /* Infinite loop */
  for(;;)
  {
    osThreadFlagsWait(KEY0_CHANGED_FLAG, osFlagsWaitAny, osWaitForever);
    GPIO_PinState level = HAL_GPIO_ReadPin(KEY0_GPIO_Port, KEY0_Pin);

    if (level != stable_level)
    {
      osDelay(20);
      if(HAL_GPIO_ReadPin(KEY0_GPIO_Port, KEY0_Pin) == level)
      {
        stable_level = level;
        if (level == GPIO_PIN_RESET)
        {
          pressed_at = osKernelGetTickCount();
        }
        else
        {
          KeyRecord record = {0};
          record.released_at = osKernelGetTickCount();
          record.held_ticks = record.released_at - pressed_at;

          if (record.held_ticks >= KEY_CALIB_TICKS)
          {
              Gui_RequestCalibration();
          }
          else if (record.held_ticks > KEY_LONG_TICKS)
          {
              HAL_GPIO_TogglePin(LED1_GPIO_Port, LED1_Pin);
              osThreadFlagsSet(sensorTaskHandle, TVOC_ZERO_FLAG);
          }
          else
          {
              BSP_StatusLed_Toggle();
              Gui_NotifyKeyPress();
          }
          // 记录日志
          if (log_level >= LOG_LEVEL_INFO)
          {
              if (osMessageQueuePut(key_log_queueHandle, &record, 0, 0) != osOK)
              {
                  log_dropped++;
              }
          }          
        }
    }  
        
    }

  }
  /* USER CODE END StartDefaultTask */
}

/* USER CODE BEGIN Header_StartLogTask */
/**
* @brief Function implementing the logTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartLogTask */
void StartLogTask(void *argument)
{
  /* USER CODE BEGIN StartLogTask */
  KeyRecord record;
  if (elog_init() != ELOG_NO_ERR) Error_Handler();
  elog_set_fmt(ELOG_LVL_INFO, ELOG_FMT_LVL | ELOG_FMT_TAG | ELOG_FMT_TIME);
  elog_start();
  /* Infinite loop */
  for (;;)
  {
      osStatus_t received = osMessageQueueGet(key_log_queueHandle, &record, NULL, 1000U);
      osEventFlagsSet(systemEventsHandle, HEALTH_LOG);
      if (received == osOK)
      {
          if (record.sensor_line[0] != '\0')
          {
              HAL_UART_Transmit(&huart1, (uint8_t *)record.sensor_line,
                                (uint16_t)strlen(record.sensor_line), 100);
              continue;
          }          


          if(record.reply != NULL)
          {
              HAL_UART_Transmit(&huart1, (uint8_t *)record.reply, (uint16_t)strlen(record.reply), 100);
              continue;
          }
          const char *name = "KEY_SHORT";
          if (record.held_ticks > KEY_LONG_TICKS)
          {
              name = "KEY_LONG";
          }

          elog_i("KEY", "%s at=%lu ms held=%lu ms", name,
                 (unsigned long)record.released_at, (unsigned long)record.held_ticks);
      }
  }  
  /* USER CODE END StartLogTask */
}

/* USER CODE BEGIN Header_StartUartRxTask */
/**
* @brief Function implementing the uartRxTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartUartRxTask */
void StartUartRxTask(void *argument)
{
  /* USER CODE BEGIN StartUartRxTask */
  uint16_t dma_position;
  uint8_t byte;

  char line[32];       // 拼句子的草稿纸，最多装 31 个有效字符 + 1 个结束符 '\0'
  uint16_t used = 0;   // 记录草稿纸上已经写了几个字（当前写入下标）
  bool too_long = false; // 报警旗帜：记录当前这一行是不是已经写超（超过 31 个字）了  
  if(!BSP_UartRx_Start())
  {
      Error_Handler();
  }
  /* Infinite loop */
  for(;;)
  {
    uint16_t registers[10];
    taskENTER_CRITICAL();
    memcpy(registers, modbus_snapshot, sizeof(registers));
    taskEXIT_CRITICAL();
    registers[9] = EnvUpdate_Status();
    Modbus_SetTelemetry(registers);
    Modbus_Service();
    if(osMessageQueueGet(uartRxQueueHandle, &dma_position, NULL, Modbus_Enabled() ? 2U : osWaitForever)== osOK)
    {
        BSP_UartRx_Collect();
        while(BSP_UartRx_Pop(&byte))
        {
          rx_total++;
          rx_last_byte = byte;
          if (stress_left > 0U)
          {
              if (byte != (uint8_t)(100000U - stress_left)) stress_errors++;
              if (--stress_left == 0U)
              {
                  KeyRecord summary = {0};
                  snprintf(summary.sensor_line, sizeof(summary.sensor_line),
                           "RXTEST DONE errors=%lu overflow=%lu\r\n",
                           (unsigned long)stress_errors, (unsigned long)BSP_UartRx_OverflowCount());
                  osMessageQueuePut(key_log_queueHandle, &summary, 0, 50);
              }
              continue;
          }
          if (byte == '\r' || byte == '\n')
          {
              if (too_long)
              {
                KeyRecord result = {0};
                result.reply = "ERR: line too long\r\n";
                osMessageQueuePut(key_log_queueHandle, &result, 0, 0);
              }
              else if (used > 0)
              {
                  line[used] = '\0';
                  RunCommand(line);
              }
              used = 0;
              too_long = false;   
          }
          else if(used < sizeof(line)-1)
          {
              line[used++] = byte;
          }
          else
          {
              too_long = true;
          } 
        }
    }
  }
  /* USER CODE END StartUartRxTask */
}

/* USER CODE BEGIN Header_StartSensorTask */
/**
* @brief Function implementing the sensorTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartSensorTask */
void StartSensorTask(void *argument)
{
  /* USER CODE BEGIN StartSensorTask */
    const SensorDriver *sensor = &AHT10_Driver;//sensor 是一个指针,指向 const SensorDriver 类型的对象
    SensorSample sample;
    osDelay(50);
    LockI2c();
    SensorStatus status = sensor->init();//先初始化传感器，返回 SENSOR_OK 后再去读取数据

    SensorStatus light_status = BH1750_Init();
    SensorStatus bmp_status = BMP280_Init();
    osMutexRelease(i2cMutexHandle);
    osDelay(200);

    uint32_t base_pa = 0;
    uint32_t ags_start = HAL_GetTick();
    uint32_t last_ags_tick = 0;
    bool have_ags_value = false;
    uint32_t last_rel_ppb = 0;

    uint32_t zero_offset = 0;
    uint32_t zero_start = 0;
    uint32_t zero_sum = 0;
    uint32_t zero_count = 0;
    bool calibrating = false;

    uint8_t command = 0x11;
    uint8_t frame[5];
    KeyRecord ags_log = {0};

    LockI2c();
    HAL_StatusTypeDef result =
        HAL_I2C_Master_Transmit(&hi2c2, 0x1A << 1, &command, 1, 50);

    if (result == HAL_OK)
    {
        osDelay(30);
        result = HAL_I2C_Master_Receive(&hi2c2, 0x1A << 1, frame, sizeof(frame), 50);
    }
    osMutexRelease(i2cMutexHandle);

    if (result == HAL_OK)
    {
        snprintf(ags_log.sensor_line, sizeof(ags_log.sensor_line),
                "AGS10 version=0x%02X\r\n", (unsigned)frame[3]);
    }
    else
    {
        snprintf(ags_log.sensor_line, sizeof(ags_log.sensor_line),
                "AGS10 I2C error=0x%lX\r\n",
                (unsigned long)HAL_I2C_GetError(&hi2c2));
    }

    osMessageQueuePut(key_log_queueHandle, &ags_log, 0, 0);
  // LSE 为 32768 Hz，除以 16 后为 2048 Hz，5120 个计数正好 2.5 秒
    bool using_lsi = (__HAL_RCC_GET_RTC_SOURCE() == RCC_RTCCLKSOURCE_LSI);

    KeyRecord rtc_log = {0};
    snprintf(rtc_log.sensor_line, sizeof(rtc_log.sensor_line), "%s\r\n",
            using_lsi ? "RTC WARN: LSE timeout, using LSI"
                    : "RTC OK: using LSE");
    osMessageQueuePut(key_log_queueHandle, &rtc_log, 0, 0);

    uint32_t wake_count = using_lsi ? 4999U : 5119U;
    if (HAL_RTCEx_SetWakeUpTimer_IT(&hrtc, wake_count,
                                    RTC_WAKEUPCLOCK_RTCCLK_DIV16) != HAL_OK)
        Error_Handler();


    RTC_AlarmTypeDef alarm = {0};
    alarm.Alarm = RTC_ALARM_A;
    alarm.AlarmTime.Seconds = 10;
    alarm.AlarmDateWeekDay = 1;
    alarm.AlarmMask = RTC_ALARMMASK_DATEWEEKDAY |
                    RTC_ALARMMASK_HOURS |
                    RTC_ALARMMASK_MINUTES;
    alarm.AlarmSubSecondMask = RTC_ALARMSUBSECONDMASK_ALL;

    if (HAL_RTC_SetAlarm_IT(&hrtc, &alarm, RTC_FORMAT_BIN) != HAL_OK)
       Error_Handler();


  /* Infinite loop */
  for (;;)
  {
      osSemaphoreAcquire(rtcSampleSemHandle, osWaitForever);
      EnvSample snapshot = { .tick = HAL_GetTick(), .voltage = Battery_Millivolts() };
      KeyRecord record = {0};
      LockI2c();
      if (status != SENSOR_OK) status = sensor->init();
      if (status == SENSOR_OK)
      {
          status = sensor->read(&sample);
      }
      osMutexRelease(i2cMutexHandle);

      if (status == SENSOR_OK)
      {
        snapshot.temperature = sample.primary_x10;
        snapshot.humidity = sample.secondary_x10;
        snapshot.valid |= 1U;
        long temperature = sample.primary_x10;
        long humidity = sample.secondary_x10;
        long magnitude = temperature < 0 ? -temperature : temperature;

        RTC_TimeTypeDef time = {0};
        RTC_DateTypeDef date = {0};

        HAL_RTC_GetTime(&hrtc, &time, RTC_FORMAT_BIN);
        HAL_RTC_GetDate(&hrtc, &date, RTC_FORMAT_BIN);

        snprintf(record.sensor_line, sizeof(record.sensor_line),
                "[%02u:%02u:%02u] AHT10: T=%s%ld.%ld C, RH=%ld.%ld %%RH\r\n",
                (unsigned)time.Hours, (unsigned)time.Minutes, (unsigned)time.Seconds,
                temperature < 0 ? "-" : "",
                magnitude / 10, magnitude % 10,
                humidity / 10, humidity % 10);
      }
      else
      {
          // const char *error = status == SENSOR_NOT_RESPONDING
          //                     ? "no I2C response" : "read failed";
          const char *error; // 1. 先定义一个字符指针 error

          if (status == SENSOR_NOT_RESPONDING) // 2. 判断是不是“无响应”错误
          {
              error = "no I2C response";       // 是的话，让 error 指向这句提示
          }
          else
          {
              error = "read failed";           // 不是的话，让 error 指向另一句提示
          }
          snprintf(record.sensor_line, sizeof(record.sensor_line),
                  "AHT10 ERR: %s\r\n", error);
      }

      memcpy(snapshot.lines[0], record.sensor_line, sizeof(snapshot.lines[0]));
      osMessageQueuePut(key_log_queueHandle, &record, 0, 0);

      KeyRecord light_log = {0};
      LockI2c();
      if (light_status != SENSOR_OK) light_status = BH1750_Init();
      SensorSample light;
      bool light_ok = light_status == SENSOR_OK && BH1750_Read(&light) == SENSOR_OK;
      osMutexRelease(i2cMutexHandle);

      if (light_ok)
      {
          snapshot.light = light.primary_x10;
          snapshot.valid |= 2U;
          long value = (long)light.primary_x10;
          snprintf(light_log.sensor_line, sizeof(light_log.sensor_line),
                  "BH1750: %ld.%ld lux\r\n", value / 10, value % 10);
      }
      else
      {
          snprintf(light_log.sensor_line, sizeof(light_log.sensor_line),
                  "BH1750: I2C error\r\n");
      }

      memcpy(snapshot.lines[1], light_log.sensor_line, sizeof(snapshot.lines[1]));
      osMessageQueuePut(key_log_queueHandle, &light_log, 0, 0);

      KeyRecord bmp_log = {0};
      int32_t temp_x100;
      uint32_t pressure_pa;
      LockI2c();
      if (bmp_status != SENSOR_OK) bmp_status = BMP280_Init();
      bool bmp_ok = bmp_status == SENSOR_OK && BMP280_Read(&temp_x100, &pressure_pa) == SENSOR_OK;
      osMutexRelease(i2cMutexHandle);

      if (bmp_status != SENSOR_OK)
      {
          snprintf(bmp_log.sensor_line, sizeof(bmp_log.sensor_line),
                  "BMP280: init error\r\n");
      }
      else if (bmp_ok)
      {
        snapshot.pressure = pressure_pa;
        snapshot.valid |= 4U;
        if (base_pa == 0)
        {
            base_pa = pressure_pa;
        }

        int32_t delta_pa = (int32_t)base_pa - (int32_t)pressure_pa;
        int32_t height_cm = delta_pa * 85 / 10;

        long temp_abs = temp_x100 < 0 ? -(long)temp_x100 : (long)temp_x100;
        snprintf(bmp_log.sensor_line, sizeof(bmp_log.sensor_line),
                "BMP280: T=%s%ld.%02ld C, P=%lu.%02lu hPa, H=%ld cm\r\n",
                temp_x100 < 0 ? "-" : "", temp_abs / 100, temp_abs % 100,
                (unsigned long)(pressure_pa / 100),
                (unsigned long)(pressure_pa % 100), (long)height_cm);


      }
      else
      {
          snprintf(bmp_log.sensor_line, sizeof(bmp_log.sensor_line),
                  "BMP280: read error\r\n");
      }
      memcpy(snapshot.lines[2], bmp_log.sensor_line, sizeof(snapshot.lines[2]));
      osMessageQueuePut(key_log_queueHandle, &bmp_log, 0, 0);

      uint32_t ags_req = atomic_exchange(&ags_cmd_req, 0U);
      if (ags_req == 1U || ags_req == 2U)
      {
          LockI2c();
          HAL_StatusTypeDef cst = AGS10_ZeroCalibrate(ags_req == 2U);
          osMutexRelease(i2cMutexHandle);
          if (cst == HAL_OK)
          {
              AppConfig cfg;
              Settings_Get(&cfg);
              if (cfg.ags_zero_r0 != 0U)
              {
                  cfg.ags_zero_r0 = 0U;
                  (void)Settings_Put(&cfg);
              }
          }
          zero_offset = 0;
          last_ags_tick = HAL_GetTick();
          KeyRecord msg = {0};
          snprintf(msg.sensor_line, sizeof(msg.sensor_line),
                   "AGS10 %s: %s\r\n",
                   ags_req == 2U ? "FACTORY_RST" : "ZERO_CAL",
                   cst == HAL_OK ? "OK" : "ERR");
          osMessageQueuePut(key_log_queueHandle, &msg, 0, 0);
      }

      uint32_t elapsed = HAL_GetTick() - ags_start;
      if (osThreadFlagsWait(TVOC_ZERO_FLAG, osFlagsWaitAny, 0) == TVOC_ZERO_FLAG)
      {
          if (elapsed >= 120000U && !calibrating)
          {
              calibrating = true;
              zero_start = HAL_GetTick();
              zero_sum = 0;
              zero_count = 0;
          }
      }

      /* Read resistance periodically or on request (minimum 2s gap before next TVOC read) */
      if (ags_req == 3U)
      {
          uint32_t res_x100 = 0;
          LockI2c();
          HAL_StatusTypeDef rst = AGS10_ReadResistance(&res_x100);
          osMutexRelease(i2cMutexHandle);
          last_ags_tick = HAL_GetTick();
          if (rst == HAL_OK) ags_last_res_x100 = res_x100;
          KeyRecord msg = {0};
          snprintf(msg.sensor_line, sizeof(msg.sensor_line),
                   "AGS10 diag: frame=%02X %02X %02X %02X %02X raw=%lu R=%lu.%lu kOhm (%s)\r\n",
                   ags_last_frame[0], ags_last_frame[1], ags_last_frame[2],
                   ags_last_frame[3], ags_last_frame[4],
                   (unsigned long)ags_last_ppb,
                   (unsigned long)(ags_last_res_x100 / 10U),
                   (unsigned long)(ags_last_res_x100 % 10U),
                   rst == HAL_OK ? "OK" : "R_ERR");
          osMessageQueuePut(key_log_queueHandle, &msg, 0, 0);
      }
      else if (elapsed >= 120000U)
      {
          uint32_t now_tick = HAL_GetTick();
          if (last_ags_tick == 0U || (now_tick - last_ags_tick) >= 2000U)
          {
              last_ags_tick = now_tick;
              LockI2c();
              HAL_StatusTypeDef status = AGS10_StartRead();
              osMutexRelease(i2cMutexHandle);
              osDelay(40);

              uint32_t ppb = 0;
              uint8_t raw_f[5] = {0};
              if (status == HAL_OK)
              {
                  LockI2c();
                  status = AGS10_GetTvocRaw(&ppb, raw_f);
                  osMutexRelease(i2cMutexHandle);
                  memcpy(ags_last_frame, raw_f, sizeof(raw_f));
              }

              if (calibrating)
              {
                  if (HAL_GetTick() - zero_start < 30000U)
                  {
                      if (status == HAL_OK)
                      {
                          zero_sum += ppb;
                          zero_count++;
                      }
                  }
                  else
                  {
                      if (zero_count >= 10U)
                      {
                          zero_offset = (zero_sum + zero_count / 2U) / zero_count;
                      }
                      calibrating = false;

                      KeyRecord message = {0};
                      snprintf(message.sensor_line, sizeof(message.sensor_line),
                              "ZERO %s: samples=%lu offset=%lu ppb\r\n",
                              zero_count >= 10U ? "OK" : "FAIL",
                              (unsigned long)zero_count, (unsigned long)zero_offset);
                      osMessageQueuePut(key_log_queueHandle, &message, 0, 0);
                  }
              }

              KeyRecord tvoc_log = {0};
              if (status == HAL_OK)
              {
                ags_last_ppb = ppb;
                uint32_t relative_ppb = (ppb > zero_offset) ? ppb - zero_offset : 0U;
                last_rel_ppb = relative_ppb;
                have_ags_value = true;
                snapshot.tvoc = relative_ppb;
                snapshot.valid |= 8U;
                uint16_t threshold = Settings_LoadThreshold();

                snprintf(tvoc_log.sensor_line, sizeof(tvoc_log.sensor_line),
                        "AGS10 raw=%lu rel=%lu ppb%s\r\n",
                        (unsigned long)ppb, (unsigned long)relative_ppb,
                        calibrating ? " [CAL]" : relative_ppb > threshold ? " [HIGH]" : "");
              }
              else
              {
                  snprintf(tvoc_log.sensor_line, sizeof(tvoc_log.sensor_line),
                          "AGS10: %s\r\n",
                          status == HAL_BUSY ? "busy" : "read failed");
              }
              memcpy(snapshot.lines[3], tvoc_log.sensor_line, sizeof(snapshot.lines[3]));
              osMessageQueuePut(key_log_queueHandle, &tvoc_log, 0, 0);
          }
          else if (have_ags_value)
          {
              snapshot.tvoc = last_rel_ppb;
              snapshot.valid |= 8U;
          }
      }
      else
      {
          strcpy(snapshot.lines[3], "AGS10: warming up");
      }
      atomic_store(&st_aht10, (snapshot.valid & 1U) ? 1U : 0U);
      atomic_store(&st_bh1750, (snapshot.valid & 2U) ? 1U : 0U);
      atomic_store(&st_bmp280, (snapshot.valid & 4U) ? 1U : 0U);
      if (elapsed < 120000U || calibrating) atomic_store(&st_ags10, 2U);
      else atomic_store(&st_ags10, (snapshot.valid & 8U) ? 1U : 0U);

      QueueSample(displayQueueHandle, &snapshot);
      QueueSample(uploadQueueHandle, &snapshot);
      uint16_t registers[] = {snapshot.valid, (uint16_t)snapshot.temperature,
                             snapshot.humidity, snapshot.light, snapshot.pressure >> 16,
                             snapshot.pressure, snapshot.tvoc >> 16, snapshot.tvoc, ENV_FW_VERSION, 0U};
      taskENTER_CRITICAL();
      memcpy(modbus_snapshot, registers, sizeof(registers));
      taskEXIT_CRITICAL();
      osEventFlagsSet(systemEventsHandle, SAMPLE_READY | HEALTH_SENSOR);
  }

  /* USER CODE END StartSensorTask */
}

void StartDisplayTask(void *argument)
{
  /* USER CODE BEGIN StartDisplayTask */
  (void)argument;
  Gui_RunTask();
  /* USER CODE END StartDisplayTask */
}

void StartCfgTask(void *argument)
{
  (void)argument;

  /* Probe external NOR Flash once for Device Info page */
  osMutexAcquire(norMutexHandle, osWaitForever);
  uint32_t jedec = Nor_Id();
  osMutexRelease(norMutexHandle);
  atomic_store(&st_nor, (jedec != 0U && jedec != 0xFFFFFFU) ? 1U : 0U);

  AppConfig prev;
  Settings_Get(&prev);

  CfgRequest req;
  for (;;)
  {
    if (osMessageQueueGet(cfgQueueHandle, &req, NULL, osWaitForever) != osOK)
      continue;

    CfgResult res = { .op = req.op, .ok = false };
    switch (req.op)
    {
    case CFG_OP_SAVE_CONFIG:
    {
      bool mb_changed = (req.config.modbus_baud != prev.modbus_baud) ||
                        (req.config.modbus_address != prev.modbus_address);
      res.ok = Settings_Put(&req.config);
      if (res.ok)
      {
        log_level = (LogLevel)req.config.log_level;
        if (mb_changed || Modbus_Enabled())
          (void)Modbus_Configure(req.config.modbus_baud, req.config.modbus_address);
        prev = req.config;
      }
      break;
    }
    case CFG_OP_SET_DATETIME:
    {
      RTC_TimeTypeDef t = {0};
      RTC_DateTypeDef d = {0};
      t.Hours = req.dt.hour;
      t.Minutes = req.dt.minute;
      t.Seconds = 0;
      t.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
      t.StoreOperation = RTC_STOREOPERATION_RESET;
      d.Year = (uint8_t)(req.dt.year >= 2000U ? req.dt.year - 2000U : 26U);
      d.Month = req.dt.month;
      d.Date = req.dt.day;
      d.WeekDay = RTC_WEEKDAY_MONDAY;
      HAL_PWR_EnableBkUpAccess();
      res.ok = (HAL_RTC_SetTime(&hrtc, &t, RTC_FORMAT_BIN) == HAL_OK) &&
               (HAL_RTC_SetDate(&hrtc, &d, RTC_FORMAT_BIN) == HAL_OK);
      if (res.ok) HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR0, 0xA5U);
      break;
    }
    case CFG_OP_RESET_DEFAULTS:
      res.ok = Settings_ResetDefaults();
      if (res.ok)
      {
        Settings_Get(&prev);
        log_level = (LogLevel)prev.log_level;
        if (Modbus_Enabled())
          (void)Modbus_Configure(prev.modbus_baud, prev.modbus_address);
      }
      break;
    case CFG_OP_REQUEST_OTA:
      res.ok = EnvUpdate_Request();
      break;
    case CFG_OP_REBOOT:
      osDelay(120);
      NVIC_SystemReset();
      break;
    default:
      break;
    }
    osMessageQueuePut(cfgResultQueueHandle, &res, 0U, 50U);
  }
}

void StartNetworkTask(void *argument)
{
  /* USER CODE BEGIN StartNetworkTask */
  EthInit();
  if (osTimerStart(serviceTimerHandle, 1000U) != osOK) Error_Handler();
  EnvSample sample;
  bool have_sample = false;
  for (;;)
  {
    EthPoll();
    uint32_t events = osEventFlagsWait(systemEventsHandle, REPORT_DUE, osFlagsWaitAny, 2U);
    if (events & osFlagsError) continue;
    eth_stats.stack_words = uxTaskGetStackHighWaterMark(NULL);
    EnvUpdate_Service();
    while (osMessageQueueGet(uploadQueueHandle, &sample, NULL, 0) == osOK)
      have_sample = true;
    uint32_t ready = osEventFlagsGet(systemEventsHandle);
    if (EnvNetwork_Service(have_sample ? &sample : NULL,
                           (ready & (SAMPLE_READY | DISPLAY_READY)) == (SAMPLE_READY | DISPLAY_READY)))
        osEventFlagsSet(systemEventsHandle, NETWORK_READY);
    else
        osEventFlagsClear(systemEventsHandle, NETWORK_READY);
  }
  /* USER CODE END StartNetworkTask */
}

void ServiceTimerCallback(void *argument)
{
  /* USER CODE BEGIN ServiceTimerCallback */
  osEventFlagsSet(systemEventsHandle, REPORT_DUE);
  /* USER CODE END ServiceTimerCallback */
}

void StartWatchdogTask(void *argument)
{
  /* USER CODE BEGIN StartWatchdogTask */
  for (;;)
  {
    uint32_t health = osEventFlagsWait(systemEventsHandle, HEALTH_SENSOR | HEALTH_DISPLAY | HEALTH_LOG,
                                      osFlagsWaitAll, osWaitForever);
    if (!(health & osFlagsError)) EnvUpdate_Heartbeat();
  }
  /* USER CODE END StartWatchdogTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */
ElogErrCode elog_port_init(void) { return ELOG_NO_ERR; }
void elog_port_deinit(void) {}
void elog_port_output_lock(void) {}
void elog_port_output_unlock(void) {}
const char *elog_port_get_p_info(void) { return ""; }
const char *elog_port_get_t_info(void) { return "logTask"; }

const char *elog_port_get_time(void)
{
    static char time[24];
    snprintf(time, sizeof(time), "%lu ms", (unsigned long)HAL_GetTick());
    return time;
}

void elog_port_output(const char *line, size_t size)
{
    HAL_UART_Transmit(&huart1, (const uint8_t *)line, (uint16_t)size, 100);
}
static void QueueSample(osMessageQueueId_t queue, const EnvSample *sample)
{
    if (osMessageQueuePut(queue, sample, 0, 0) == osOK) return;
    static EnvSample discarded;
    if (osMessageQueueGet(queue, &discarded, NULL, 0) == osOK) sample_dropped++;
    if (osMessageQueuePut(queue, sample, 0, 0) != osOK) sample_dropped++;
}

static void LockI2c(void)
{
    uint32_t start = osKernelGetTickCount();
    if (osMutexAcquire(i2cMutexHandle, osWaitForever) != osOK) Error_Handler();
    uint32_t elapsed = osKernelGetTickCount() - start;
    uint32_t previous = max_i2c_wait;
    while (elapsed > previous &&
           !atomic_compare_exchange_weak(&max_i2c_wait, &previous, elapsed))
    {
    }
}

void AppRuntime_Init(void)
{
    __HAL_RCC_TIM5_CLK_ENABLE();
    uint32_t clock = HAL_RCC_GetPCLK1Freq();
    if ((RCC->CFGR & RCC_CFGR_PPRE1) != RCC_CFGR_PPRE1_DIV1) clock *= 2U;
    TIM5->PSC = clock / 10000U - 1U;
    TIM5->ARR = UINT32_MAX;
    TIM5->EGR = TIM_EGR_UG;
    TIM5->CR1 = TIM_CR1_CEN;
}

uint32_t AppRuntime_Count(void)
{
    return TIM5->CNT;
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    Error_Handler();
}

void EnvImage_Lock(void)
{
    if (osMutexAcquire(flashMutexHandle, osWaitForever) != osOK) Error_Handler();
}

void EnvImage_Unlock(void)
{
    osMutexRelease(flashMutexHandle);
}

bool AppBridge_SubmitConfig(const CfgRequest *req)
{
    if (!req || !cfgQueueHandle) return false;
    return osMessageQueuePut(cfgQueueHandle, req, 0U, 20U) == osOK;
}

bool AppBridge_PollConfigResult(CfgResult *res)
{
    if (!res || !cfgResultQueueHandle) return false;
    return osMessageQueueGet(cfgResultQueueHandle, res, NULL, 0U) == osOK;
}

void AppBridge_GetDateTime(AppDateTime *dt)
{
    if (!dt) return;
    RTC_TimeTypeDef t = {0};
    RTC_DateTypeDef d = {0};
    HAL_RTC_GetTime(&hrtc, &t, RTC_FORMAT_BIN);
    HAL_RTC_GetDate(&hrtc, &d, RTC_FORMAT_BIN);
    dt->year   = (uint16_t)(2000U + d.Year);
    dt->month  = d.Month ? d.Month : 1U;
    dt->day    = d.Date ? d.Date : 1U;
    dt->hour   = t.Hours;
    dt->minute = t.Minutes;
}

void AppBridge_GetSystemInfo(AppSystemInfo *info)
{
    if (!info) return;
    memset(info, 0, sizeof(*info));
    info->uptime_ms = HAL_GetTick();
    info->free_heap_bytes = (uint32_t)xPortGetFreeHeapSize();
    info->modbus_enabled = Modbus_Enabled() ? 1U : 0U;
    Modbus_GetStats(&info->modbus_frames, &info->modbus_errors);
    info->net_status = (uint8_t)EnvNetwork_Status();
    info->ota_status = (uint8_t)EnvUpdate_Status();
    info->ota_percent = (uint8_t)EnvUpdate_Progress();
    info->fw_version = (uint8_t)ENV_FW_VERSION;
    info->sensor_aht10 = (uint8_t)atomic_load(&st_aht10);
    info->sensor_bh1750 = (uint8_t)atomic_load(&st_bh1750);
    info->sensor_bmp280 = (uint8_t)atomic_load(&st_bmp280);
    info->sensor_ags10 = (uint8_t)atomic_load(&st_ags10);
    info->nor_ok = (uint8_t)atomic_load(&st_nor);
    if (info->net_status == 2U || info->net_status == 3U) info->eth_ok = 1U;
    else if (info->net_status == 1U) info->eth_ok = 2U;
    else info->eth_ok = 0U;

    /* Compute CPU utilization via FreeRTOS idle task runtime counter delta */
    static uint32_t prev_total, prev_idle;
    static uint8_t last_cpu;
    static TaskStatus_t tasks[12];
    uint32_t total = 0U;
    UBaseType_t count = uxTaskGetSystemState(tasks, 12, &total);
    uint32_t idle = 0U;
    for (UBaseType_t i = 0; i < count; i++)
    {
        if (strcmp(tasks[i].pcTaskName, "IDLE") == 0)
        {
            idle = tasks[i].ulRunTimeCounter;
            break;
        }
    }
    uint32_t dt_total = total - prev_total;
    uint32_t dt_idle = idle - prev_idle;
    if (dt_total > 100U)
    {
        uint32_t busy = (dt_total > dt_idle) ? (dt_total - dt_idle) : 0U;
        uint32_t pct = (uint32_t)((uint64_t)busy * 100U / dt_total);
        if (pct > 100U) pct = 100U;
        last_cpu = (uint8_t)pct;
        prev_total = total;
        prev_idle = idle;
    }
    info->cpu_percent = last_cpu;
}

void AppBridge_MarkDisplayHealth(void)
{
    osEventFlagsSet(systemEventsHandle, DISPLAY_READY | HEALTH_DISPLAY);
}

bool AppBridge_PollDisplaySample(EnvSample *sample)
{
    if (!sample || !displayQueueHandle) return false;
    return osMessageQueueGet(displayQueueHandle, sample, NULL, 0U) == osOK;
}

bool AppBridge_TakeLcdTestRequest(void)
{
    return osThreadFlagsWait(DISPLAY_TEST_FLAG, osFlagsWaitAny, 0U) == DISPLAY_TEST_FLAG;
}
//周期采集
void HAL_RTCEx_WakeUpTimerEventCallback(RTC_HandleTypeDef *hrtc)
{
    if (osKernelGetState() == osKernelRunning && osSemaphoreRelease(rtcSampleSemHandle) != osOK)
        sample_irq_dropped++;
}
//闹钟回调
void HAL_RTC_AlarmAEventCallback(RTC_HandleTypeDef *hrtc)
{
    static const KeyRecord alarm_log = {
        .sensor_line = "RTC Alarm A: second 10\r\n"
    };

    if (osKernelGetState() == osKernelRunning)
        osMessageQueuePut(key_log_queueHandle, &alarm_log, 0, 0);
}


void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    if (pin == KEY0_Pin && osKernelGetState() == osKernelRunning)
    {
        osThreadFlagsSet(defaultTaskHandle, KEY0_CHANGED_FLAG);
    }
}
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t size)
{
    if (huart == &huart1)
    {
        osMessageQueuePut(uartRxQueueHandle, &size, 0U, 0U);
    }
}

static void RunCommand(const char *line)
{
    KeyRecord result = {0};

    if (strcmp(line, "help") == 0)
    {
        result.reply = "help | loglv 0..3 | save | status | stacks | cpu | sync | lvmem | i2cscan | lcd | lcdtest | calib | eth | nor | outbox | append | last | modbus | ota | sensor | reboot\r\n";
    }
    else if (strcmp(line, "reboot") == 0)
    {
        NVIC_SystemReset();
    }
    else if (strcmp(line, "sensor") == 0)
    {
        uint16_t values[10];
        taskENTER_CRITICAL();
        memcpy(values, modbus_snapshot, sizeof(values));
        taskEXIT_CRITICAL();
        snprintf(result.sensor_line, sizeof(result.sensor_line),
                 "mask=%u t10=%d rh10=%u lx10=%u pa=%lu ppb=%lu\r\n",
                 (unsigned)values[0], (int)(int16_t)values[1], (unsigned)values[2],
                 (unsigned)values[3], (unsigned long)(((uint32_t)values[4] << 16) | values[5]),
                 (unsigned long)(((uint32_t)values[6] << 16) | values[7]));
    }
    else if (strcmp(line, "modbus") == 0)
    {
        result.reply = Modbus_Enable() ? "Modbus USART6 9600 8N2\r\n" : "ERR: USART6\r\n";
    }
    else if (strncmp(line, "modbus ", 7) == 0)
    {
        unsigned long baud;
        unsigned address;
        char extra;
        bool configured = sscanf(line + 7, "%lu %u %c", &baud, &address, &extra) == 2 &&
                          address >= 1U && address <= 247U && Modbus_Configure(baud, address);
        result.reply = configured ? "Modbus configured\r\n" : "ERR: modbus <baud> <1..247>\r\n";
    }
    else if (strcmp(line, "nor") == 0)
    {
        osMutexAcquire(norMutexHandle, osWaitForever);
        snprintf(result.sensor_line, sizeof(result.sensor_line), "JEDEC=%06lX\r\n", (unsigned long)Nor_Id());
        osMutexRelease(norMutexHandle);
    }
    else if (strcmp(line, "outbox") == 0)
    {
        osMutexAcquire(norMutexHandle, osWaitForever);
        int pending = Nor_OutboxInspect();
        osMutexRelease(norMutexHandle);
        snprintf(result.sensor_line, sizeof(result.sensor_line), "outbox enabled=%d pending=%d\r\n",
                 ENV_ALLOW_NOR_OUTBOX, pending);
    }
    else if (strcmp(line, "append") == 0)
    {
        osMutexAcquire(norMutexHandle, osWaitForever);
        result.reply = Nor_Append(Battery_Millivolts(), HAL_GetTick()) ? "NOR verified\r\n" : "ERR: NOR write\r\n";
        osMutexRelease(norMutexHandle);
    }
    else if (strcmp(line, "last") == 0)
    {
        uint32_t voltage, tick;
        osMutexAcquire(norMutexHandle, osWaitForever);
        if (Nor_Last(&voltage, &tick))
            snprintf(result.sensor_line, sizeof(result.sensor_line), "NOR tick=%lu mV=%lu\r\n", (unsigned long)tick, (unsigned long)voltage);
        else result.reply = "NOR: empty or unavailable\r\n";
        osMutexRelease(norMutexHandle);
    }
    else if (strcmp(line, "eth") == 0)
    {
        snprintf(result.sensor_line, sizeof(result.sensor_line),
                 "IP=%s PHY=%08lX link=%luM rx=%lu tx=%lu HTTP=%lu\r\n",
                 ENV_ETH_IP, (unsigned long)eth_stats.phy_id, (unsigned long)eth_stats.link_mbps,
                 (unsigned long)eth_stats.rx, (unsigned long)eth_stats.tx, (unsigned long)eth_stats.http_status);
    }
    else if (strcmp(line, "ota") == 0)
    {
        result.reply = EnvUpdate_Request() ? "OTA scheduled\r\n" : "ERR: OTA unavailable\r\n";
    }
    else if (strcmp(line, "i2c") == 0)
    {
        LockI2c();
        bool detected = HAL_I2C_IsDeviceReady(&hi2c1, 0x38U << 1, 1, 20) == HAL_OK;
        osMutexRelease(i2cMutexHandle);
        result.reply = detected ? "AHT10 present\r\n" : "AHT10 unavailable\r\n";
    }
    else if (strcmp(line, "i2cscan") == 0)
    {
        static const uint8_t addresses[] = {0x38, 0x23, 0x5C, 0x76, 0x77, 0x1A};
        uint32_t found[2] = {0};
        I2C_HandleTypeDef *const buses[] = {&hi2c1, &hi2c2};
        LockI2c();
        for (unsigned bus = 0; bus < 2; bus++)
        {
            for (unsigned index = 0; index < sizeof(addresses); index++)
            {
                if (HAL_I2C_IsDeviceReady(buses[bus], addresses[index] << 1, 1, 10) == HAL_OK)
                    found[bus] |= 1U << index;
            }
        }
        osMutexRelease(i2cMutexHandle);
        snprintf(result.sensor_line, sizeof(result.sensor_line),
                 "I2C ACK 38/23/5C/76/77/1A: bus1=%02lX bus2=%02lX\r\n",
                 (unsigned long)found[0], (unsigned long)found[1]);
    }
    else if (strcmp(line, "sync") == 0)
    {
        snprintf(result.sensor_line, sizeof(result.sensor_line),
                 "drop=%lu rtc=%lu wait=%lu ms net=%u ota=%u\r\n",
                 (unsigned long)sample_dropped, (unsigned long)sample_irq_dropped,
                 (unsigned long)max_i2c_wait, EnvNetwork_Status(), EnvUpdate_Status());
    }
    else if (strcmp(line, "lvmem") == 0)
    {
        GuiMemoryStats s = Gui_GetMemoryStats();
        if (!s.total)
            result.reply = "LVGL not ready\r\n";
        else
            snprintf(result.sensor_line, sizeof(result.sensor_line),
                     "LVGL total=%lu free=%lu peak=%lu largest=%lu frag=%u%%\r\n",
                     (unsigned long)s.total, (unsigned long)s.free_bytes,
                     (unsigned long)s.peak, (unsigned long)s.largest, (unsigned)s.frag_pct);
    }
    else if (strcmp(line, "cpu") == 0)
    {
        static TaskStatus_t tasks[12];
        uint32_t total;
        UBaseType_t count = uxTaskGetSystemState(tasks, 12, &total);
        for (UBaseType_t index = 0; index < count && total; index++)
        {
            KeyRecord entry = {0};
            snprintf(entry.sensor_line, sizeof(entry.sensor_line), "%s cpu=%lu%% stack=%lu B\r\n",
                     tasks[index].pcTaskName,
                     (unsigned long)((uint64_t)tasks[index].ulRunTimeCounter * 100U / total),
                     (unsigned long)(tasks[index].usStackHighWaterMark * sizeof(StackType_t)));
            osMessageQueuePut(key_log_queueHandle, &entry, 0, 20);
        }
        return;
    }
    else if (strcmp(line, "lcdtest") == 0)
    {
        if (Display_Id() == 0x9341)
        {
            osThreadFlagsSet(displayTaskHandle, DISPLAY_TEST_FLAG);
            result.reply = "LCD test scheduled\r\n";
        }
        else result.reply = "ERR: unsupported LCD\r\n";
    }
    else if (strcmp(line, "rxtest") == 0)
    {
        stress_left = 100000U;
        stress_errors = 0;
        result.reply = "RXTEST READY\r\n";
    }
    else if (strcmp(line, "calib") == 0)
    {
        Gui_RequestCalibration();
        result.reply = "Touch calibration scheduled\r\n";
    }
    else if (strcmp(line, "ags") == 0)
    {
        atomic_store(&ags_cmd_req, 3U);
        result.reply = "AGS10 diag scheduled\r\n";
    }
    else if (strcmp(line, "agszero") == 0)
    {
        atomic_store(&ags_cmd_req, 1U);
        result.reply = "AGS10 zero-cal scheduled\r\n";
    }
    else if (strcmp(line, "agsrst") == 0)
    {
        atomic_store(&ags_cmd_req, 2U);
        result.reply = "AGS10 factory reset scheduled\r\n";
    }
    else if (strcmp(line, "save") == 0)
    {
        AppConfig cfg;
        Settings_Get(&cfg);
        cfg.log_level = (uint8_t)log_level;
        if (Modbus_Enabled())
        {
            cfg.modbus_baud = Modbus_GetBaud();
            cfg.modbus_address = Modbus_GetAddress();
        }
        result.reply = Settings_Put(&cfg) ? "settings saved\r\n" : "ERR: flash\r\n";
    }
    else if (strcmp(line, "status") == 0)
    {
        snprintf(result.sensor_line, sizeof(result.sensor_line),
                 "bat=%lu mV rx=%lu overflow=%lu key_log_drop=%lu\r\n",
                 (unsigned long)Battery_Millivolts(), (unsigned long)rx_total,
                 (unsigned long)BSP_UartRx_OverflowCount(), (unsigned long)log_dropped);
    }
    else if (strcmp(line, "stacks") == 0)
    {
        snprintf(result.sensor_line, sizeof(result.sensor_line),
                 "stack free B: key=%lu log=%lu rx=%lu sen=%lu gui=%lu cfg=%lu\r\n",
                 (unsigned long)osThreadGetStackSpace(defaultTaskHandle),
                 (unsigned long)osThreadGetStackSpace(logTaskHandle),
                 (unsigned long)osThreadGetStackSpace(uartRxTaskHandle),
                 (unsigned long)osThreadGetStackSpace(sensorTaskHandle),
                 (unsigned long)osThreadGetStackSpace(displayTaskHandle),
                 (unsigned long)osThreadGetStackSpace(cfgTaskHandle));
    }
    else if (strcmp(line, "lcd") == 0)
    {
        snprintf(result.sensor_line, sizeof(result.sensor_line),
                 "LCD ID=0x%04X %s full fill=%lu ms\r\n", (unsigned)Display_Id(),
                 Display_Id() == 0x9341 ? "ILI9341" : "unsupported",
                 (unsigned long)Display_FrameMs());
    }
    else if (strncmp(line, "loglv ", 6) == 0)
    {
        char level = line[6];

        if (level >= '0' && level <= '3' && line[7] == '\0')
        {
            log_level = (LogLevel)(level - '0');
            result.reply = "OK\r\n";
        }
        else
        {
            result.reply = "ERR: use loglv 0..3\r\n";
        }
    }
    else if (strcmp(line, "loglv") == 0)
    {
        result.reply = "ERR: use loglv 0..3\r\n";
    }
    else
    {
        result.reply = "ERR: unknown command\r\n";
    }

    if (osMessageQueuePut(key_log_queueHandle, &result, 0, 50) != osOK && stress_left)
        stress_left = 0;
}
/* USER CODE END Application */

