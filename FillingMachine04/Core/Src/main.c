/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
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
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include "bsp_oled.h"
#include "bsp_hx711.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
I2C_HandleTypeDef hi2c1;

UART_HandleTypeDef huart1;


/* USER CODE BEGIN PV */
static uint8_t uart_rx_byte;
static volatile uint8_t uart_received_byte;
static volatile uint8_t uart_rx_ready;

static uint32_t led_tick;
static uint32_t log_tick;
static uint8_t oled_ready = 0;

static int32_t hx_raw;
static uint32_t hx_last_sample_tick;
static uint32_t hx_fault_log_tick;
static uint8_t hx_has_sample = 0;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART1_UART_Init(void);
static void MX_I2C1_Init(void);
/* USER CODE BEGIN PFP */
static void I2C1_Scan(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_USART1_UART_Init();
  MX_I2C1_Init();
	/* USER CODE BEGIN 2 */
	HAL_UART_Receive_IT(&huart1, &uart_rx_byte, 1);

	HAL_Delay(100);
	I2C1_Scan();

	if (OLED_Init() == HAL_OK)
	{
		oled_ready = 1;

		OLED_Text(0, 0, "FILLING MACHINE");
		OLED_Text(2, 0, "STEP04 HX711");
		OLED_Text(4, 0, "TIME");
		OLED_Text(4, 84, "S");
		OLED_Text(6, 0, "RAW VIA UART");
	}

	HX711_Init();

	hx_last_sample_tick = HAL_GetTick();
	hx_fault_log_tick = hx_last_sample_tick;
/* USER CODE END 2 */

/* Infinite loop */
/* USER CODE BEGIN WHILE */
	while (1)
{
  uint32_t now = HAL_GetTick();

  /* LED心跳 */
  if ((uint32_t)(now - led_tick) >= 500U)
  {
    led_tick = now;
    HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
  }

  /* 串口单字符回显 */
  if (uart_rx_ready != 0U)
  {
    uint8_t echo_byte = uart_received_byte;
    uart_rx_ready = 0U;

    HAL_UART_Transmit(&huart1, &echo_byte, 1, 10);
  }

  /* 检查HX711是否有新样本 */
  if (HX711_TryRead(&hx_raw) != 0U)
  {
    uint32_t sample_tick;
    uint32_t interval;
    char text[96];
    int length;

    sample_tick = HAL_GetTick();

    if (hx_has_sample != 0U)
    {
      interval = sample_tick - hx_last_sample_tick;
    }
    else
    {
      interval = 0;
    }

    hx_has_sample = 1;
    hx_last_sample_tick = sample_tick;

    length = snprintf(text, sizeof(text),
                      "HX711,time_ms=%lu,raw=%ld,dt_ms=%lu\r\n",
                      (unsigned long)sample_tick,
                      (long)hx_raw,
                      (unsigned long)interval);

    if ((length > 0) && (length < (int)sizeof(text)))
    {
      HAL_UART_Transmit(&huart1,
                        (uint8_t *)text,
                        (uint16_t)length,
                        20);
    }
  }

  /* 重新取时间，避免使用读取样本前的旧时间 */
  now = HAL_GetTick();

  /* 超过1.5秒没有新样本，周期报告超时 */
  if ((uint32_t)(now - hx_last_sample_tick) >= 1500U)
  {
    if ((uint32_t)(now - hx_fault_log_tick) >= 1000U)
    {
      const char message[] = "HX711 TIMEOUT\r\n";

      hx_fault_log_tick = now;
      hx_has_sample = 0;

      HAL_UART_Transmit(&huart1,
                        (uint8_t *)message,
                        sizeof(message) - 1U,
                        20);
    }
  }

  /* 每秒输出运行日志并更新OLED */
  if ((uint32_t)(now - log_tick) >= 1000U)
  {
    char text[64];
    char seconds_text[6];
    int length;

    log_tick = now;

    length = snprintf(text, sizeof(text),
                      "FillingMachine,Step04,time_ms=%lu\r\n",
                      (unsigned long)now);

    if ((length > 0) && (length < (int)sizeof(text)))
    {
      HAL_UART_Transmit(&huart1,
                        (uint8_t *)text,
                        (uint16_t)length,
                        20);
    }

    if (oled_ready != 0U)
    {
      snprintf(seconds_text, sizeof(seconds_text),
               "%05lu",
               (unsigned long)((now / 1000U) % 100000U));

      OLED_Text(4, 36, seconds_text);
    }
  }

  /* USER CODE END WHILE */

  /* USER CODE BEGIN 3 */
}
/* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief I2C1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C1_Init(void)
{

  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = 100000;
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */

  /* USER CODE END I2C1_Init 2 */

}

/**
  * @brief USART1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART1_UART_Init(void)
{

  /* USER CODE BEGIN USART1_Init 0 */

  /* USER CODE END USART1_Init 0 */

  /* USER CODE BEGIN USART1_Init 1 */

  /* USER CODE END USART1_Init 1 */
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART1_Init 2 */
  /* USER CODE END USART1_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
/* USER CODE BEGIN MX_GPIO_Init_1 */
/* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_13, GPIO_PIN_RESET);

  /*Configure GPIO pin : PC13 */
  GPIO_InitStruct.Pin = GPIO_PIN_13;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pin : PB12 */
  GPIO_InitStruct.Pin = GPIO_PIN_12;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pin : PB13 */
  GPIO_InitStruct.Pin = GPIO_PIN_13;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

/* USER CODE BEGIN MX_GPIO_Init_2 */
/* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1)
  {
    uart_received_byte = uart_rx_byte;
    uart_rx_ready = 1U;

    /* 继续接收下一个字符 */
    HAL_UART_Receive_IT(&huart1, &uart_rx_byte, 1);
  }
}

static void I2C1_Scan(void)
{
  uint8_t address;
  uint8_t found = 0;
  char text[64];
  int length;

  const char start_text[] = "\r\nI2C1 scan start\r\n";
  const char end_text[] = "I2C1 scan end\r\n";
  const char none_text[] = "No I2C device found\r\n";

  HAL_UART_Transmit(&huart1,
                    (uint8_t *)start_text,
                    sizeof(start_text) - 1U,
                    100);

  for (address = 0x08; address <= 0x77; address++)
  {
    if (HAL_I2C_IsDeviceReady(&hi2c1,
                             (uint16_t)(address << 1),
                             2,
                             10) == HAL_OK)
    {
      found++;

      length = snprintf(text, sizeof(text),
                        "Found I2C device: 0x%02X\r\n",
                        (unsigned int)address);

      if ((length > 0) && (length < (int)sizeof(text)))
      {
        HAL_UART_Transmit(&huart1,
                          (uint8_t *)text,
                          (uint16_t)length,
                          100);
      }
    }
  }

  if (found == 0U)
  {
    HAL_UART_Transmit(&huart1,
                      (uint8_t *)none_text,
                      sizeof(none_text) - 1U,
                      100);
  }

  HAL_UART_Transmit(&huart1,
                    (uint8_t *)end_text,
                    sizeof(end_text) - 1U,
                    100);
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef  USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
