#ifndef APP_LOG_H
#define APP_LOG_H
#include "main.h"

void Log_Init(void);
void Log_Put(const char *text);
void Log_Task(void);
uint8_t Log_Command(void);
#endif
