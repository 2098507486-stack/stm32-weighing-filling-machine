#include "app_weight_filter.h"

/* 初始实验参数，后续依据实际数据调整 */
#define FILTER_TAU_MS       200.0f
#define STABLE_TIME_MS      1000U
#define STABLE_RANGE_G      1.0f
#define SETTLE_ERROR_G      0.5f
#define MAX_SAMPLE_GAP_MS   500U

static float samples[3];
static uint8_t sample_count;
static uint8_t sample_index;

static uint8_t ready;
static uint8_t stable;

static float filtered_g;
static float stable_min;
static float stable_max;

static uint32_t last_tick;
static uint32_t stable_start_tick;

void WeightFilter_Reset(void)
{
  sample_count = 0;
  sample_index = 0;

  ready = 0;
  stable = 0;

  filtered_g = 0.0f;
  stable_min = 0.0f;
  stable_max = 0.0f;

  last_tick = 0;
  stable_start_tick = 0;
}

static float Median3(float a, float b, float c)
{
  float temp;

  if (a > b)
  {
    temp = a;
    a = b;
    b = temp;
  }

  if (b > c)
  {
    temp = b;
    b = c;
    c = temp;
  }

  if (a > b)
  {
    temp = a;
    a = b;
    b = temp;
  }

  return b;
}

void WeightFilter_Update(float grams, uint32_t now)
{
  uint32_t dt;
  float median;
  float alpha;
  float error;

  /* 软件计算有效性检查，不代表允许秤盘承重2kg */
  if (!((grams > -2000.0f) && (grams < 2000.0f)))
  {
    WeightFilter_Reset();
    return;
  }

  if ((sample_count != 0U) &&
      ((uint32_t)(now - last_tick) > MAX_SAMPLE_GAP_MS))
  {
    WeightFilter_Reset();
  }

  dt = now - last_tick;
  last_tick = now;

  samples[sample_index] = grams;
  sample_index = (uint8_t)((sample_index + 1U) % 3U);

  if (sample_count < 3U)
  {
    sample_count++;
  }

  if (sample_count < 3U)
  {
    return;
  }

  median = Median3(samples[0], samples[1], samples[2]);

  if (ready == 0U)
  {
    filtered_g = median;
    stable_min = median;
    stable_max = median;
    stable_start_tick = now;

    ready = 1;
    stable = 0;
    return;
  }

  /* 按实际采样间隔计算低通系数 */
  alpha = (float)dt / (FILTER_TAU_MS + (float)dt);
  filtered_g += alpha * (median - filtered_g);

  if (median < stable_min)
  {
    stable_min = median;
  }

  if (median > stable_max)
  {
    stable_max = median;
  }

  /* 波动超出范围，重新开始稳定计时 */
  if ((stable_max - stable_min) > STABLE_RANGE_G)
  {
    stable_min = median;
    stable_max = median;
    stable_start_tick = now;
    stable = 0;
    return;
  }

  error = filtered_g - median;

  if (((uint32_t)(now - stable_start_tick) >= STABLE_TIME_MS) &&
      (error >= -SETTLE_ERROR_G) &&
      (error <= SETTLE_ERROR_G))
  {
    stable = 1;
  }
  else
  {
    stable = 0;
  }
}

uint8_t WeightFilter_IsReady(void)
{
  return ready;
}

uint8_t WeightFilter_IsStable(void)
{
  return stable;
}

float WeightFilter_GetGrams(void)
{
  return filtered_g;
}
