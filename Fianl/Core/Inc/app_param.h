#ifndef APP_PARAM_H
#define APP_PARAM_H
#include "main.h"

typedef struct {
  float zero, scale;
  int32_t target, lead_mg;
  uint32_t fast, slow, reverse_ms;
} Settings;

uint8_t Param_Load(Settings *value);
uint8_t Param_Save(const Settings *value);
#endif
