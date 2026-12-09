#include "bsp_input.h"

#define KEY_COUNT        3U
#define KEY_SCAN_MS      5U
#define KEY_DEBOUNCE_MS  20U

static const uint16_t key_pins[KEY_COUNT] =
{
  GPIO_PIN_0,
  GPIO_PIN_1,
  GPIO_PIN_10
};

static const uint8_t key_events[KEY_COUNT] =
{
  KEY_EVENT_START,
  KEY_EVENT_STOP,
  KEY_EVENT_TARE
};

static uint8_t raw_state[KEY_COUNT];
static uint8_t stable_state[KEY_COUNT];
static uint32_t change_tick[KEY_COUNT];

static uint32_t last_scan_tick;

void Keys_Init(void)
{
  uint8_t i;
  uint8_t level;
  uint32_t now = HAL_GetTick();

  last_scan_tick = now;

  for (i = 0; i < KEY_COUNT; i++)
  {
    level = (HAL_GPIO_ReadPin(GPIOB, key_pins[i])
             == GPIO_PIN_SET) ? 1U : 0U;

    raw_state[i] = level;
    stable_state[i] = level;
    change_tick[i] = now;
  }
}

uint8_t Keys_Poll(uint32_t now)
{
  uint8_t i;
  uint8_t level;
  uint8_t events = 0;

  /* 未到扫描时间，立即返回 */
  if ((uint32_t)(now - last_scan_tick) < KEY_SCAN_MS)
  {
    return 0;
  }

  last_scan_tick = now;

  for (i = 0; i < KEY_COUNT; i++)
  {
    level = (HAL_GPIO_ReadPin(GPIOB, key_pins[i])
             == GPIO_PIN_SET) ? 1U : 0U;

    /* 原始电平变化，重新开始消抖计时 */
    if (level != raw_state[i])
    {
      raw_state[i] = level;
      change_tick[i] = now;
    }

    /* 新电平持续20ms后，接受状态变化 */
    if ((raw_state[i] != stable_state[i]) &&
        ((uint32_t)(now - change_tick[i])
         >= KEY_DEBOUNCE_MS))
    {
      stable_state[i] = raw_state[i];

      /* 只在确认按下时产生一次事件 */
      if (stable_state[i] == 0U)
      {
        events |= key_events[i];
      }
    }
  }

  return events;
}
