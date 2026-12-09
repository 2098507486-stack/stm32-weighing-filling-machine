#include "bsp_hx711.h"

#define HX711_PORT       GPIOB
#define HX711_DOUT_PIN   GPIO_PIN_12
#define HX711_SCK_PIN    GPIO_PIN_13

static uint32_t cycles_per_us;

/* 使用Cortex-M3的周期计数器，产生短延时 */
static void HX711_DelayUs(uint32_t us)
{
  uint32_t start;
  uint32_t cycles;

  start = DWT->CYCCNT;
  cycles = cycles_per_us * us;

  while ((uint32_t)(DWT->CYCCNT - start) < cycles)
  {
  }
}

/*
 * 产生一个时钟脉冲，并读取一位数据。
 * 仅在SCK高电平这一小段保护中断，
 * 避免中断把高电平拉得过长。
 */
static uint8_t HX711_ClockBit(void)
{
  uint32_t primask;
  uint8_t bit;

  primask = __get_PRIMASK();
  __disable_irq();

  HAL_GPIO_WritePin(HX711_PORT,
                    HX711_SCK_PIN,
                    GPIO_PIN_SET);

  HX711_DelayUs(1);

  bit = (HAL_GPIO_ReadPin(HX711_PORT,
                         HX711_DOUT_PIN) == GPIO_PIN_SET)
        ? 1U : 0U;

  HAL_GPIO_WritePin(HX711_PORT,
                    HX711_SCK_PIN,
                    GPIO_PIN_RESET);

  __set_PRIMASK(primask);

  HX711_DelayUs(1);

  return bit;
}

void HX711_Init(void)
{
  /* 开启周期计数器 */
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

  cycles_per_us = SystemCoreClock / 1000000U;

  /*
   * 启动时复位HX711。
   * 这里有意让SCK保持高电平1ms，
   * 使其进入掉电，再拉低重新启动。
   */
  HAL_GPIO_WritePin(HX711_PORT,
                    HX711_SCK_PIN,
                    GPIO_PIN_SET);

  HAL_Delay(1);

  HAL_GPIO_WritePin(HX711_PORT,
                    HX711_SCK_PIN,
                    GPIO_PIN_RESET);
}

uint8_t HX711_TryRead(int32_t *raw)
{
  uint32_t value = 0;
  uint8_t i;

  if (raw == NULL)
  {
    return 0;
  }

  /* 数据未就绪就返回，不在这里等转换 */
  if (HAL_GPIO_ReadPin(HX711_PORT,
                      HX711_DOUT_PIN) == GPIO_PIN_SET)
  {
    return 0;
  }

  /* 读取24位数据，先读最高位 */
  for (i = 0; i < 24U; i++)
  {
    value = (value << 1) | HX711_ClockBit();
  }

  /* 第25个脉冲：下一次仍为A通道、128倍增益 */
  (void)HX711_ClockBit();

  /* 正常完成后DOUT应恢复高电平 */
  if (HAL_GPIO_ReadPin(HX711_PORT,
                      HX711_DOUT_PIN) != GPIO_PIN_SET)
  {
    return 0;
  }

  /* 将24位有符号数扩展成32位有符号数 */
  if ((value & 0x00800000UL) != 0U)
  {
    *raw = (int32_t)value - 16777216L;
  }
  else
  {
    *raw = (int32_t)value;
  }

  return 1;
}
