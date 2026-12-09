#include "app_weight.h"

#define CAPTURE_COUNT  32U
#define CALIBRATION_G  100.0f

static uint8_t capture_mode;
static uint8_t sample_count;
static int64_t sample_sum;

static uint8_t zero_ready;
static uint8_t calibrated;

static float zero_raw;
static float counts_per_g;

void Weight_Init(void)
{
  capture_mode = 0;
  sample_count = 0;
  sample_sum = 0;

  zero_ready = 0;
  calibrated = 0;

  zero_raw = 0.0f;
  counts_per_g = 1.0f;
}

void Weight_StartZero(void)
{
  capture_mode = 1;
  sample_count = 0;
  sample_sum = 0;

  zero_ready = 0;
  calibrated = 0;
}

uint8_t Weight_StartCalibration(void)
{
  if (zero_ready == 0U)
  {
    return 0;
  }

  capture_mode = 2;
  sample_count = 0;
  sample_sum = 0;
  calibrated = 0;

  return 1;
}

void Weight_CancelCapture(void)
{
  capture_mode = 0;
  sample_count = 0;
  sample_sum = 0;
}

uint8_t Weight_Update(int32_t raw)
{
  float average;
  float difference;
  uint8_t finished_mode;

  if (capture_mode == 0U)
  {
    return 0;
  }

  sample_sum += raw;
  sample_count++;

  if (sample_count < CAPTURE_COUNT)
  {
    return 0;
  }

  average = (float)sample_sum / (float)CAPTURE_COUNT;

  finished_mode = capture_mode;
  capture_mode = 0;

  if (finished_mode == 1U)
  {
    zero_raw = average;
    zero_ready = 1;
    return 1;
  }

  difference = average - zero_raw;

  /*
   * 防止空秤与砝码读数几乎相同，导致除以极小数。
   * 这只是基本有效性检查，不代表已通过稳定性检测。
   */
  if ((difference > -100.0f) && (difference < 100.0f))
  {
    calibrated = 0;
    return 3;
  }

  /*
   * 系数可以为负数。
   * 即使放砝码后raw变小，也可以正确换算重量。
   */
  counts_per_g = difference / CALIBRATION_G;
  calibrated = 1;

  return 2;
}

uint8_t Weight_IsCalibrated(void)
{
  return calibrated;
}

float Weight_GetGrams(int32_t raw)
{
  if (calibrated == 0U)
  {
    return 0.0f;
  }

  return ((float)raw - zero_raw) / counts_per_g;
}

void Weight_Export(float *zero, float *scale)
{
  *zero = zero_raw;
  *scale = counts_per_g;
}

void Weight_Restore(float zero, float scale)
{
  Weight_Init();
  zero_raw = zero;
  counts_per_g = scale;
  zero_ready = 1;
  calibrated = 1;
}
