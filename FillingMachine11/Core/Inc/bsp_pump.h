#ifndef BSP_PUMP_H
#define BSP_PUMP_H
#include "main.h"
void Pump_Init(void);
void Pump_Stop(void);
void Pump_Trip(void);
void Pump_Tick(void);
void Pump_Service(void);
uint8_t Pump_Set(int duty);
int Pump_Duty(void);
uint8_t Pump_Tripped(void);
uint8_t Pump_Clear(void);
#endif
