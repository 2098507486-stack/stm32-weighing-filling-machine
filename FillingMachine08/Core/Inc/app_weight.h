#ifndef APP_WEIGHT_H
#define APP_WEIGHT_H

#include "stm32f1xx_hal.h"

void Weight_Init(void);

void Weight_StartZero(void);
uint8_t Weight_StartCalibration(void);
void Weight_CancelCapture(void);

/*
 * 每收到一个新的HX711样本调用一次。
 * 返回：
 * 0：没有完成事件
 * 1：空秤采集完成
 * 2：100g标定完成
 * 3：标定失败
 */
uint8_t Weight_Update(int32_t raw);

uint8_t Weight_IsCalibrated(void);
float Weight_GetGrams(int32_t raw);

void Weight_Export(float *zero, float *scale);
void Weight_Restore(float zero, float scale);

#endif
