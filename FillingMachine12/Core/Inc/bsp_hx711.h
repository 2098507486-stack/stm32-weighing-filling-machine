#ifndef BSP_HX711_H
#define BSP_HX711_H

#include "stm32f1xx_hal.h"

void HX711_Init(void);

/*
 * 返回1：读到一个新样本，结果写入raw
 * 返回0：没有新样本，立即返回
 */
uint8_t HX711_TryRead(int32_t *raw);

#endif
