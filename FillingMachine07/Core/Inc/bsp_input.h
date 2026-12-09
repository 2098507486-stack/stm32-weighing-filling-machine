#ifndef BSP_INPUT_H
#define BSP_INPUT_H

#include "stm32f1xx_hal.h"

#define KEY_EVENT_START  0x01U
#define KEY_EVENT_STOP   0x02U
#define KEY_EVENT_TARE   0x04U

void Keys_Init(void);

/*
 * 在主循环持续调用。
 * 返回本次新产生的按下事件。
 * 没有新事件时返回0。
 */
uint8_t Keys_Poll(uint32_t now);

#endif
