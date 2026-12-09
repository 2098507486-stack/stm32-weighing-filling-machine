#include "bsp_pump.h"

extern TIM_HandleTypeDef htim3;
static volatile int output;
static volatile uint8_t blocked, ready;
static volatile uint32_t serviced, stopped;

/* 正数走第一路，负数走第二路。换向前至少停半秒。 */
void Pump_Stop(void)
{
  if (ready) {
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 0);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, 0);
  }
  if (output) stopped = HAL_GetTick();
  output = 0;
}

void Pump_Trip(void)
{
  blocked = 1;
  Pump_Stop();
}

void Pump_Init(void)
{
  ready = 1;
  Pump_Stop();
  stopped = serviced = HAL_GetTick();
  if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1) != HAL_OK ||
      HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_2) != HAL_OK) Error_Handler();
}

uint8_t Pump_Set(int duty)
{
  uint32_t mask = __get_PRIMASK();
  uint8_t ok = 0;
  __disable_irq();
  if (ready && !blocked && duty && duty >= -100 && duty <= 100 &&
      HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_1) == GPIO_PIN_SET &&
      ((output == 0 && HAL_GetTick() - stopped >= 500U) ||
       (output > 0 && duty > 0) || (output < 0 && duty < 0))) {
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, duty > 0 ? duty : 0);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, duty < 0 ? -duty : 0);
    output = duty;
    ok = 1;
  } else {
    Pump_Stop();
  }
  __set_PRIMASK(mask);
  return ok;
}

/* 停止键不等消抖。主循环卡住时也撤销输出。 */
void Pump_Tick(void)
{
  if (ready && (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_1) == GPIO_PIN_RESET ||
      (output && HAL_GetTick() - serviced > 150U))) Pump_Trip();
}

uint8_t Pump_Clear(void)
{
  uint32_t mask = __get_PRIMASK();
  __disable_irq();
  if (!output && HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_1) == GPIO_PIN_SET)
    blocked = 0;
  __set_PRIMASK(mask);
  return !blocked;
}

void Pump_Service(void) { serviced = HAL_GetTick(); }
uint8_t Pump_Tripped(void) { return blocked; }
int Pump_Duty(void) { return output; }
