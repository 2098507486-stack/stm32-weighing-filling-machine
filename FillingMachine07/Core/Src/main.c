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
#include <string.h>
#include "bsp_oled.h"
#include "bsp_hx711.h"
#include "app_weight.h"
#include "app_weight_filter.h"
#include "bsp_input.h"
#include "bsp_buzzer.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
typedef enum
{
  APP_IDLE = 0,
  APP_TEST_RUN,
  APP_STOPPED
} AppMode;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define ENCODER_COUNTS_PER_DETENT  4
#define ENCODER_DIRECTION          1

#define TARGET_MIN_G               50
#define TARGET_MAX_G               300
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
I2C_HandleTypeDef hi2c1;

TIM_HandleTypeDef htim2;
TIM_HandleTypeDef htim3;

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
static uint32_t hx_interval_ms;
static uint16_t target_g = 100;
static int32_t encoder_accumulator = 0;
static uint32_t encoder_tick;
static uint16_t encoder_previous;
static float tare_offset_g = 0.0f;
static AppMode app_mode = APP_IDLE;
static uint8_t displayed_mode = 0xFF;
static uint8_t tare_valid = 0;
static uint16_t run_target_g = 100;
static uint8_t pwm_test_active = 0;
static uint32_t pwm_test_start_tick;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART1_UART_Init(void);
static void MX_I2C1_Init(void);
static void MX_TIM2_Init(void);
static void MX_TIM3_Init(void);
/* USER CODE BEGIN PFP */
static void I2C1_Scan(void);
static void SendText(const char *text);
static void App_SetMode(AppMode mode);
static const char *App_ModeText(void);
static void App_HandleKeys(uint32_t now);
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
  MX_TIM2_Init();
  MX_TIM3_Init();
  /* USER CODE BEGIN 2 */
	/* 先确保两个通道均为0，再启动PWM */
	__HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 0);
	__HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, 0);

	if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1) != HAL_OK)
	{
		Error_Handler();
	}

	if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_2) != HAL_OK)
	{
		Error_Handler();
	}
		Buzzer_Init();
		HAL_UART_Receive_IT(&huart1, &uart_rx_byte, 1);

		HAL_Delay(100);
		I2C1_Scan();

	if (OLED_Init() == HAL_OK)
	{
		oled_ready = 1;

		OLED_Text(0, 0, "MODE IDLE        ");
		OLED_Text(2, 0, "TARGET 100 G");
		OLED_Text(4, 0, "UNCAL");
		OLED_Text(6, 0, "WAIT");
	}

	HX711_Init();
	Weight_Init();
	WeightFilter_Reset();

	hx_last_sample_tick = HAL_GetTick();
	hx_fault_log_tick = hx_last_sample_tick;

	SendText("\r\nStep05 filter: empty scale -> Z\r\n");
	SendText("Then place 100g -> C\r\n");
	
	/* 计数器从中点起步，方便观察两个方向 */
	__HAL_TIM_SET_COUNTER(&htim2, 32768U);
	encoder_previous = 32768U;

	if (HAL_TIM_Encoder_Start(&htim2, TIM_CHANNEL_ALL) != HAL_OK)
	{
		Error_Handler();
	}

	SendText("ENC START,count=32768\r\n");
	Keys_Init();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
while (1)
{
  uint32_t now = HAL_GetTick();
  /* 停止键按下，或测试满5秒，关闭两路输出 */
  if ((HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_1) == GPIO_PIN_RESET) ||
      ((pwm_test_active != 0U) &&
       ((uint32_t)(now - pwm_test_start_tick) >= 5000U)))
  {
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 0);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, 0);

    if (pwm_test_active != 0U)
    {
      pwm_test_active = 0;
      SendText("PWM TEST STOPPED\r\n");
    }
  }	
  Buzzer_Task(now);
	App_HandleKeys(now);
	   /* 每隔20毫秒处理一次编码器 */
  if ((uint32_t)(now - encoder_tick) >= 20U)
  {
    uint16_t current;
    int16_t delta;

    encoder_tick = now;

    current = (uint16_t)__HAL_TIM_GET_COUNTER(&htim2);
    delta = (int16_t)(uint16_t)(current - encoder_previous);
    encoder_previous = current;

    if (app_mode == APP_TEST_RUN)
    {
      encoder_accumulator = 0;
    }

    if ((delta != 0) && (app_mode != APP_TEST_RUN))
    {
      int32_t steps;

      encoder_accumulator +=
          (int32_t)delta * ENCODER_DIRECTION;

      /* 到达边界后丢弃向外的剩余计数 */
      if (((target_g >= TARGET_MAX_G) &&
           (encoder_accumulator > 0)) ||
          ((target_g <= TARGET_MIN_G) &&
           (encoder_accumulator < 0)))
      {
        encoder_accumulator = 0;
      }

      steps = encoder_accumulator /
              ENCODER_COUNTS_PER_DETENT;

      encoder_accumulator %= ENCODER_COUNTS_PER_DETENT;

      if (steps != 0)
      {
        int32_t next_target;
        uint16_t previous_target;

        previous_target = target_g;
        next_target = (int32_t)target_g + steps;

        if (next_target >= TARGET_MAX_G)
        {
          next_target = TARGET_MAX_G;
          encoder_accumulator = 0;
        }
        else if (next_target <= TARGET_MIN_G)
        {
          next_target = TARGET_MIN_G;
          encoder_accumulator = 0;
        }

        target_g = (uint16_t)next_target;

        if (target_g != previous_target)
        {
          char text[48];
          int length;

          length = snprintf(text, sizeof(text),
                            "TARGET,target_g=%u\r\n",
                            (unsigned int)target_g);

          if ((length > 0) &&
              (length < (int)sizeof(text)))
          {
            HAL_UART_Transmit(&huart1,
                              (uint8_t *)text,
                              (uint16_t)length,
                              20);
          }
        }
      }
    }
  }

  /* LED心跳 */
  if ((uint32_t)(now - led_tick) >= 500U)
  {
    led_tick = now;
    HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
  }

  /* 串口标定命令 */
  if (uart_rx_ready != 0U)
  {
    uint8_t command = uart_received_byte;
    uart_rx_ready = 0U;

    if ((command == 'Z') || (command == 'C'))
    {
      if (app_mode == APP_TEST_RUN)
      {
        Buzzer_Beep(300);
        SendText("CAL REJECTED - TEST RUN ACTIVE\r\n");
      }
      else if ((hx_has_sample == 0U) ||
               ((uint32_t)(now - hx_last_sample_tick) >= 500U))
      {
        SendText("NO RECENT HX711 DATA\r\n");
      }
      else if (command == 'Z')
      {
        tare_offset_g = 0.0f;
				tare_valid = 0;
        Weight_StartZero();
        WeightFilter_Reset();
        SendText("ZERO CAPTURE START - KEEP EMPTY\r\n");
      }
      else
      {
        if (Weight_StartCalibration() != 0U)
        {
          tare_offset_g = 0.0f;
					tare_valid = 0;
          WeightFilter_Reset();
          SendText("100G CAPTURE START - KEEP STILL\r\n");
        }
        else
        {
          SendText("SEND Z WITH EMPTY SCALE FIRST\r\n");
        }
      }
    }
    else if ((command == 'F') || (command == 'R'))
    {
      if ((app_mode == APP_TEST_RUN) ||
          (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_1)
           == GPIO_PIN_RESET))
      {
        SendText("PWM REJECTED - STOP TEST RUN OR RELEASE STOP\r\n");
      }
      else if (pwm_test_active != 0U)
      {
        SendText("PWM BUSY - SEND S FIRST\r\n");
      }
      else
      {
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 0);
        __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, 0);

        if (command == 'F')
        {
          __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 50);
          SendText("PWM F: PA6=50PCT, PA7=0\r\n");
        }
        else
        {
          __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, 50);
          SendText("PWM R: PA6=0, PA7=50PCT\r\n");
        }

        pwm_test_start_tick = HAL_GetTick();
        pwm_test_active = 1;
      }
    }
    else if (command == 'S')
    {
      __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 0);
      __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, 0);

      pwm_test_active = 0;
      SendText("PWM OFF\r\n");
    }		
    else if (command == 'B')
    {
      Buzzer_Beep(100);
      SendText("BEEP TEST\r\n");
    }
    else
    {
      HAL_UART_Transmit(&huart1, &command, 1, 10);
    }
  }

  /* 每个新样本只处理一次 */
  if (HX711_TryRead(&hx_raw) != 0U)
  {
    uint32_t sample_tick;
    uint8_t event;

    sample_tick = HAL_GetTick();

    if (hx_has_sample != 0U)
    {
      hx_interval_ms = sample_tick - hx_last_sample_tick;
    }
    else
    {
      hx_interval_ms = 0;
    }

    hx_has_sample = 1;
    hx_last_sample_tick = sample_tick;

    event = Weight_Update(hx_raw);

    if (event == 1U)
    {
      SendText("ZERO OK - PLACE 100G THEN SEND C\r\n");
    }
    else if (event == 2U)
    {
      WeightFilter_Reset();
      SendText("CAL OK - WEIGHT UNIT IS G\r\n");
    }
    else if (event == 3U)
    {
      WeightFilter_Reset();
      SendText("CAL FAILED - CHECK 100G LOAD\r\n");
    }

    if (Weight_IsCalibrated() != 0U)
    {
      WeightFilter_Update(Weight_GetGrams(hx_raw),
                          sample_tick);
    }
  }

  now = HAL_GetTick();

  /* 无新样本时清除稳定标志 */
  if ((uint32_t)(now - hx_last_sample_tick) >= 500U)
  {
    WeightFilter_Reset();
    tare_valid = 0;

    if (app_mode == APP_TEST_RUN)
    {
      App_SetMode(APP_STOPPED);
      Buzzer_Beep(300);
      SendText("STOPPED - HX711 DATA LOST\r\n");
    }
  }

    if ((uint32_t)(now - hx_last_sample_tick) >= 1500U)
  {
    tare_offset_g = 0.0f;
		tare_valid = 0;
    Weight_CancelCapture();
    hx_has_sample = 0;

    if ((uint32_t)(now - hx_fault_log_tick) >= 1000U)
    {
      hx_fault_log_tick = now;
      SendText("HX711 TIMEOUT\r\n");
    }
  }

  /* 每隔200毫秒更新日志和显示 */
  if ((uint32_t)(now - log_tick) >= 200U)
  {
    uint8_t fresh;
    const char *state;
    char oled_line[22];

    log_tick = now;

    fresh = (uint8_t)
            ((hx_has_sample != 0U) &&
             ((uint32_t)(now - hx_last_sample_tick) < 500U));

    if (fresh == 0U)
    {
      state = "OFFLINE      ";
      snprintf(oled_line, sizeof(oled_line),
               "NO DATA       ");
    }
    else if (Weight_IsCalibrated() == 0U)
    {
      state = "UNCAL        ";
      snprintf(oled_line, sizeof(oled_line),
               "SEND Z THEN C ");
    }
    else if (WeightFilter_IsReady() == 0U)
    {
      state = "WAIT         ";
      snprintf(oled_line, sizeof(oled_line),
               "WAIT DATA     ");
    }
    else
    {
      float instant_g;
      float filtered_g;
      float gross_g;
      int32_t instant_mg;
      int32_t filtered_mg;
      int32_t gross_mg;
      uint32_t magnitude;
      uint32_t display_dg;
      const char *sign;
      char text[128];
      int length;

      gross_g = WeightFilter_GetGrams();

      instant_g = Weight_GetGrams(hx_raw) - tare_offset_g;
      filtered_g = gross_g - tare_offset_g;

      gross_mg = (int32_t)
                 (gross_g * 1000.0f +
                 ((gross_g >= 0.0f) ? 0.5f : -0.5f));

      instant_mg = (int32_t)
                   (instant_g * 1000.0f +
                   ((instant_g >= 0.0f) ? 0.5f : -0.5f));

      filtered_mg = (int32_t)
                    (filtered_g * 1000.0f +
                    ((filtered_g >= 0.0f) ? 0.5f : -0.5f));

      if (filtered_mg < 0)
      {
        sign = "-";
        magnitude = (uint32_t)(-filtered_mg);
      }
      else
      {
        sign = "";
        magnitude = (uint32_t)filtered_mg;
      }

      /* 按0.1克显示 */
      display_dg = (magnitude + 50U) / 100U;

      snprintf(oled_line, sizeof(oled_line),
               "NET %s%lu.%lu    ",
               sign,
               (unsigned long)(display_dg / 10U),
               (unsigned long)(display_dg % 10U));

      state = (WeightFilter_IsStable() != 0U)
              ? "STABLE       " : "MOVING       ";

      length = snprintf(text, sizeof(text),
                        "t=%lu,dt_ms=%lu,gross_mg=%ld,instant_net_mg=%ld,net_mg=%ld,stable=%u\r\n",
                        (unsigned long)now,
                        (unsigned long)hx_interval_ms,
                        (long)gross_mg,
                        (long)instant_mg,
                        (long)filtered_mg,
                        (unsigned int)WeightFilter_IsStable());

      if ((length > 0) && (length < (int)sizeof(text)))
      {
        HAL_UART_Transmit(&huart1,
                          (uint8_t *)text,
                          (uint16_t)length,
                          20);
      }
    }

		if (oled_ready != 0U)
    {
      char target_line[22];

      snprintf(target_line, sizeof(target_line),
               "TARGET %03u G   ",
               (unsigned int)target_g);

      OLED_Text(2, 0, target_line);
      OLED_Text(4, 0, oled_line);
      OLED_Text(6, 0, state);
      if (displayed_mode != (uint8_t)app_mode)
      {
        OLED_Text(0, 0, App_ModeText());
        displayed_mode = (uint8_t)app_mode;
      }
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
  * @brief TIM2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM2_Init(void)
{

  /* USER CODE BEGIN TIM2_Init 0 */

  /* USER CODE END TIM2_Init 0 */

  TIM_Encoder_InitTypeDef sConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};

  /* USER CODE BEGIN TIM2_Init 1 */

  /* USER CODE END TIM2_Init 1 */
  htim2.Instance = TIM2;
  htim2.Init.Prescaler = 0;
  htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim2.Init.Period = 65535;
  htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  sConfig.EncoderMode = TIM_ENCODERMODE_TI12;
  sConfig.IC1Polarity = TIM_ICPOLARITY_RISING;
  sConfig.IC1Selection = TIM_ICSELECTION_DIRECTTI;
  sConfig.IC1Prescaler = TIM_ICPSC_DIV1;
  sConfig.IC1Filter = 15;
  sConfig.IC2Polarity = TIM_ICPOLARITY_RISING;
  sConfig.IC2Selection = TIM_ICSELECTION_DIRECTTI;
  sConfig.IC2Prescaler = TIM_ICPSC_DIV1;
  sConfig.IC2Filter = 15;
  if (HAL_TIM_Encoder_Init(&htim2, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM2_Init 2 */

  /* USER CODE END TIM2_Init 2 */

}

/**
  * @brief TIM3 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM3_Init(void)
{

  /* USER CODE BEGIN TIM3_Init 0 */

  /* USER CODE END TIM3_Init 0 */

  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};

  /* USER CODE BEGIN TIM3_Init 1 */

  /* USER CODE END TIM3_Init 1 */
  htim3.Instance = TIM3;
  htim3.Init.Prescaler = 71;
  htim3.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim3.Init.Period = 99;
  htim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim3) != HAL_OK)
  {
    Error_Handler();
  }
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim3, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_Init(&htim3) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim3, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 0;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  if (HAL_TIM_PWM_ConfigChannel(&htim3, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_ConfigChannel(&htim3, &sConfigOC, TIM_CHANNEL_2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM3_Init 2 */

  /* USER CODE END TIM3_Init 2 */
  HAL_TIM_MspPostInit(&htim3);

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
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_2, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_13, GPIO_PIN_RESET);

  /*Configure GPIO pin : PC13 */
  GPIO_InitStruct.Pin = GPIO_PIN_13;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pin : PA2 */
  GPIO_InitStruct.Pin = GPIO_PIN_2;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pins : PB0 PB1 PB10 PB12 */
  GPIO_InitStruct.Pin = GPIO_PIN_0|GPIO_PIN_1|GPIO_PIN_10|GPIO_PIN_12;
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

static void SendText(const char *text)
{
  HAL_UART_Transmit(&huart1,
                    (uint8_t *)text,
                    (uint16_t)strlen(text),
                    20);
}

static void App_SetMode(AppMode mode)
{
  app_mode = mode;

  /* 状态切换时清除旋钮的剩余计数 */
  encoder_accumulator = 0;
}

static const char *App_ModeText(void)
{
  switch (app_mode)
  {
    case APP_TEST_RUN:
      return "MODE TEST RUN    ";

    case APP_STOPPED:
      return "MODE STOPPED     ";

    default:
      return "MODE IDLE        ";
  }
}

static void App_HandleKeys(uint32_t now)
{
  uint8_t keys;
  uint8_t fresh;
  const char *reason = NULL;

  keys = Keys_Poll(now);

  /* 停止键按住期间禁止其他操作 */
  if ((HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_1) == GPIO_PIN_RESET) ||
      ((keys & KEY_EVENT_STOP) != 0U))
  {
    if (app_mode != APP_STOPPED)
    {
      App_SetMode(APP_STOPPED);
      Buzzer_Beep(150);
      SendText("STOPPED\r\n");
    }

    return;
  }

  /* 启动和去皮同时按下时忽略两者 */
  if (((keys & KEY_EVENT_START) != 0U) &&
      ((keys & KEY_EVENT_TARE) != 0U))
  {
    Buzzer_Beep(300);
    SendText("REJECTED - PRESS ONE KEY AT A TIME\r\n");
    return;
  }

  fresh = (uint8_t)
          ((hx_has_sample != 0U) &&
           ((uint32_t)(now - hx_last_sample_tick) < 500U));

  if ((keys & KEY_EVENT_TARE) != 0U)
  {
    if (app_mode == APP_TEST_RUN)
    {
      reason = "TARE REJECTED - TEST RUN ACTIVE\r\n";
    }
    else if (fresh == 0U)
    {
      reason = "TARE REJECTED - NO FRESH DATA\r\n";
    }
    else if (Weight_IsCalibrated() == 0U)
    {
      reason = "TARE REJECTED - NOT CALIBRATED\r\n";
    }
    else if ((WeightFilter_IsReady() == 0U) ||
             (WeightFilter_IsStable() == 0U))
    {
      reason = "TARE REJECTED - NOT STABLE\r\n";
    }

    if (reason != NULL)
    {
      Buzzer_Beep(300);
      SendText(reason);
      return;
    }

    tare_offset_g = WeightFilter_GetGrams();
    tare_valid = 1;

    App_SetMode(APP_IDLE);
    Buzzer_Beep(100);
    SendText("TARE OK\r\n");
    return;
  }

  if ((keys & KEY_EVENT_START) != 0U)
  {
    float net_g;

    /* 运行中忽略重复启动 */
    if (app_mode == APP_TEST_RUN)
    {
      return;
    }

    if (Weight_IsCalibrated() == 0U)
    {
      reason = "START REJECTED - NOT CALIBRATED\r\n";
    }
    else if (fresh == 0U)
    {
      reason = "START REJECTED - NO FRESH DATA\r\n";
    }
    else if ((WeightFilter_IsReady() == 0U) ||
             (WeightFilter_IsStable() == 0U))
    {
      reason = "START REJECTED - NOT STABLE\r\n";
    }
    else if (tare_valid == 0U)
    {
      reason = "START REJECTED - TARE FIRST\r\n";
    }
    else
    {
      net_g = WeightFilter_GetGrams() - tare_offset_g;

      if (!((net_g >= -3.0f) && (net_g <= 3.0f)))
      {
        reason = "START REJECTED - NET NOT NEAR ZERO\r\n";
      }
    }

    if (reason != NULL)
    {
      Buzzer_Beep(300);
      SendText(reason);
      return;
    }

    run_target_g = target_g;
    App_SetMode(APP_TEST_RUN);
    Buzzer_Beep(100);

    {
      char text[64];
      int length;

      length = snprintf(text, sizeof(text),
                        "TEST START,target_g=%u\r\n",
                        (unsigned int)run_target_g);

      if ((length > 0) && (length < (int)sizeof(text)))
      {
        HAL_UART_Transmit(&huart1,
                          (uint8_t *)text,
                          (uint16_t)length,
                          20);
      }
    }
  }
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
