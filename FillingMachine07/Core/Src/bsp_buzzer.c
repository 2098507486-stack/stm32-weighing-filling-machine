#include "bsp_buzzer.h"

/*
 * 高电平触发：GPIO_PIN_SET
 * 低电平触发：GPIO_PIN_RESET
 */
#define BUZZER_ACTIVE_LEVEL  GPIO_PIN_RESET

static uint8_t buzzer_active;
static uint32_t buzzer_start_tick;
static uint32_t buzzer_duration_ms;

static void Buzzer_Set(uint8_t on)
{
  GPIO_PinState level;

  if (on != 0U)
  {
    level = BUZZER_ACTIVE_LEVEL;
  }
  else
  {
    level = (BUZZER_ACTIVE_LEVEL == GPIO_PIN_SET)
            ? GPIO_PIN_RESET : GPIO_PIN_SET;
  }

  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_2, level);
}

void Buzzer_Init(void)
{
  buzzer_active = 0;
  buzzer_start_tick = 0;
  buzzer_duration_ms = 0;

  Buzzer_Set(0);
}

void Buzzer_Beep(uint32_t duration_ms)
{
  if (duration_ms == 0U)
  {
    buzzer_active = 0;
    Buzzer_Set(0);
    return;
  }

  /* 本阶段限制单次最长鸣叫1秒 */
  if (duration_ms > 1000U)
  {
    duration_ms = 1000U;
  }

  buzzer_start_tick = HAL_GetTick();
  buzzer_duration_ms = duration_ms;
  buzzer_active = 1;

  Buzzer_Set(1);
}

void Buzzer_Task(uint32_t now)
{
  if ((buzzer_active != 0U) &&
      ((uint32_t)(now - buzzer_start_tick)
       >= buzzer_duration_ms))
  {
    buzzer_active = 0;
    Buzzer_Set(0);
  }
}
