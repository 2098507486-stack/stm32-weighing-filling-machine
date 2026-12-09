#ifndef APP_WEIGHT_FILTER_H
#define APP_WEIGHT_FILTER_H

#include "stm32f1xx_hal.h"

void WeightFilter_Reset(void);

/* 只在收到一个新样本后调用 */
void WeightFilter_Update(float grams, uint32_t now);

uint8_t WeightFilter_IsReady(void);
uint8_t WeightFilter_IsStable(void);
float WeightFilter_GetGrams(void);

#endif
