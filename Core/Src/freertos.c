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
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
static volatile uint32_t rx_total = 0;
static volatile uint8_t rx_last_byte = 0;
static volatile uint32_t rx_errors = 0;
static volatile uint32_t log_dropped = 0;// 记录 logTask 里丢弃的日志条数
static volatile LogLevel log_level = LOG_LEVEL_INFO;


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
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityBelowNormal,
};
/* Definitions for uartRxTask */
osThreadId_t uartRxTaskHandle;
const osThreadAttr_t uartRxTask_attributes = {
  .name = "uartRxTask",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for sensorTask */
osThreadId_t sensorTaskHandle;
const osThreadAttr_t sensorTask_attributes = {
  .name = "sensorTask",
  .stack_size = 384 * 4,
  .priority = (osPriority_t) osPriorityLow,
};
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

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */
static void RunCommand(const char *line);
/* USER CODE END FunctionPrototypes */

void StartDefaultTask(void *argument);
void StartLogTask(void *argument);
void StartUartRxTask(void *argument);
void StartSensorTask(void *argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* Create the queue(s) */
  /* creation of key_log_queue */
  key_log_queueHandle = osMessageQueueNew (8, sizeof(KeyRecord), &key_log_queue_attributes);

  /* creation of uartRxQueue */
  uartRxQueueHandle = osMessageQueueNew (1, sizeof(uint16_t), &uartRxQueue_attributes);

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

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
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

          if (record.held_ticks > KEY_LONG_TICKS)
          {
              HAL_GPIO_TogglePin(LED1_GPIO_Port, LED1_Pin);
          }
          else
          {
              BSP_StatusLed_Toggle();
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
  char line[64];  
  /* Infinite loop */
  for (;;)
  {
      if (osMessageQueueGet(key_log_queueHandle, &record, NULL, osWaitForever) == osOK)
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

          int length = snprintf(line, sizeof(line),
                      "[%lu ms][INFO][KEY] %s held=%lu ms\r\n",
                      (unsigned long)record.released_at,
                      name,
                      (unsigned long)record.held_ticks);

          if (length > 0 && length < (int)sizeof(line))
          {
              HAL_UART_Transmit(&huart1, (uint8_t *)line, (uint16_t)length, 100);
          }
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
    if(osMessageQueueGet(uartRxQueueHandle, &dma_position, NULL, osWaitForever)== osOK)
    {
        BSP_UartRx_Collect();
        while(BSP_UartRx_Pop(&byte))
        {
          rx_total++;
          rx_last_byte = byte;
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
  SensorStatus status = sensor->init();//先初始化传感器，返回 SENSOR_OK 后再去读取数据
  /* Infinite loop */
  for (;;)
  {
      KeyRecord record = {0};
      if (status == SENSOR_OK)
      {
          status = sensor->read(&sample);
      }

      if (status == SENSOR_OK)
      {
          snprintf(record.sensor_line, sizeof(record.sensor_line),
                  "%s = %ld %ld\r\n", sensor->get_info(),
                  (long)sample.primary_x10, (long)sample.secondary_x10);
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

      osMessageQueuePut(key_log_queueHandle, &record, 0, 0);
      osDelay(2000);
  }

  /* USER CODE END StartSensorTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */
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
        result.reply = "help | loglv 0..3\r\n";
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
    else
    {
        result.reply = "ERR: unknown command\r\n";
    }

    osMessageQueuePut(key_log_queueHandle, &result, 0, 0);
}
/* USER CODE END Application */

