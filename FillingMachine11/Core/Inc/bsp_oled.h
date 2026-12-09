#ifndef BSP_OLED_H
#define BSP_OLED_H

#include "stm32f1xx_hal.h"

HAL_StatusTypeDef OLED_Init(void);
HAL_StatusTypeDef OLED_Clear(void);

/*
 * page: 0~7，每页高8个像素
 * column: 起始横坐标，0~127
 * text: 支持大写英文字母、数字和空格
 */
HAL_StatusTypeDef OLED_Text(uint8_t page,
                           uint8_t column,
                           const char *text);

#endif
