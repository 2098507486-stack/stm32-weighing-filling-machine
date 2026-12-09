#ifndef BSP_BUZZER_H
#define BSP_BUZZER_H

#include "stm32f1xx_hal.h"

void Buzzer_Init(void);
void Buzzer_Beep(uint32_t duration_ms);
void Buzzer_Task(uint32_t now);

#endif
