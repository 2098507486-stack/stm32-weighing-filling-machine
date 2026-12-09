#include "app_fill.h"
#include "app_param.h"
#include "app_log.h"
#include "app_weight.h"
#include "app_weight_filter.h"
#include "bsp_pump.h"
#include "bsp_hx711.h"
#include "bsp_input.h"
#include "bsp_buzzer.h"
#include "bsp_oled.h"
#include <stdio.h>
#include <string.h>

/* 重量在控制层统一用毫克。泵和称重阈值均为清水试验初值。 */
typedef enum {
  IDLE, JOG, FAST, SLOW, WAIT_BACK, BACK, SETTLE, TRIM, DONE, STOPPED, FAULT
} State;
static const char *const names[] = {
  "IDLE","JOG","FAST","SLOW","WAIT BACK","BACK","SETTLE","TRIM","DONE","STOPPED","FAULT"
};
extern TIM_HandleTypeDef htim2;
static State state;
static const char *reason = "OK";
static Settings cfg = {0, 1, 100, 250, 100, 75, 0};
static IWDG_HandleTypeDef watchdog;
static uint32_t sample_at, began, changed, gain_at, speed_at, cycle, elapsed;
static int32_t raw, gross, tare, net, peak, gain_base, speed_base, flow, goal;
static int32_t end_net, error, predicted, last_cut;
static uint8_t online, valid, tared, capture, trims, display, end_valid;
static uint16_t previous;
static int32_t detent;
static char line[192];
static const int stage = FILL_STAGE;

static int Running(void) { return state >= FAST && state <= TRIM; }
static int Stable(void) { return valid && WeightFilter_IsStable(); }
static int32_t Limit(int32_t n, int32_t lo, int32_t hi)
{
  return n < lo ? lo : (n > hi ? hi : n);
}

void Fill_CutPower(void) { Pump_Trip(); }
void Fill_Tick(void) { Pump_Tick(); }

static void Change(State next, uint32_t now)
{
  state = next;
  changed = now;
  detent = 0;
}

static void Result(uint32_t now)
{
  end_valid = valid;
  end_net = net;
  elapsed = now - began;
  error = net - goal;
  sprintf(line,"END,%lu,%s,%ld,%u,%ld,%ld,%lu,%u,%lu,%s,%ld,%ld\r\n",
          (unsigned long)cycle, names[state], (long)(goal / 1000), end_valid,
          (long)end_net, (long)error, (unsigned long)elapsed, trims,
          (unsigned long)cfg.reverse_ms, reason, (long)last_cut, (long)predicted);
  Log_Put(line);
}

static void Halt(State next, const char *why, uint32_t now)
{
  int active = Running();
  Pump_Stop();
  Change(next, now);
  reason = why;
  if (active) Result(now);
  else {
    sprintf(line,"# %s %s\r\n", names[state], why);
    Log_Put(line);
  }
  Weight_CancelCapture();
  capture = tared = 0;
  Buzzer_Beep(next == FAULT ? 600 : 150);
}

static void ResetScale(void)
{
  WeightFilter_Reset();
  valid = tared = 0;
  tare = 0;
}

static int Sample(uint32_t now)
{
  uint8_t result;
  float grams;
  int32_t value;

  if (online && now - sample_at >= 500U) {
    online = 0;
    ResetScale();
    if (capture || Running() || state == JOG) Halt(FAULT, "NO DATA", now);
    Log_Put("# HX711 TIMEOUT\r\n");
  }
  if (!HX711_TryRead(&value)) return 0;
  raw = value;
  if (raw >= 8388600L || raw <= -8388600L) {
    online = 0;
    ResetScale();
    if (state != FAULT && state != STOPPED) Halt(FAULT,"ADC LIMIT",now);
    return 0;
  }
  sample_at = now;
  online = 1;
  result = Weight_Update(raw);
  if (result) {
    capture = 0;
    ResetScale();
    if (result == 1) Log_Put("# ZERO OK\r\n");
    else if (result == 2) {
      Weight_Export(&cfg.zero, &cfg.scale);
      sprintf(line,"# CAL OK zero=%ld counts100g=%ld\r\n",
              (long)cfg.zero,(long)(cfg.scale * 100.0f));
      Log_Put(line);
    } else Log_Put("# CAL FAILED\r\n");
    return 0;
  }
  if (!Weight_IsCalibrated()) return 0;
  grams = Weight_GetGrams(raw);
  if (!(grams > -100.0f && grams < 850.0f)) {
    ResetScale();
    if (state != FAULT && state != STOPPED) Halt(FAULT,"RANGE",now);
    return 0;
  }
  if (stage >= 11 && Running() && grams * 1000.0f > tare + goal + 5000) {
    valid = 0;
    Halt(FAULT,"RAW OVER",now);
    ResetScale();
    return 0;
  }
  if (Running() && (grams * 1000.0f < tare - 5000 ||
      grams * 1000.0f < tare + peak - 10000)) {
    valid = 0;
    Halt(FAULT,"CUP DROP",now);
    ResetScale();
    return 0;
  }
  WeightFilter_Update(grams, now);
  valid = WeightFilter_IsReady();
  if (!valid) return 0;
  grams = WeightFilter_GetGrams();
  gross = (int32_t)(grams * 1000.0f + (grams < 0 ? -0.5f : 0.5f));
  net = gross - (tared ? tare : 0);
  return 1;
}

static void Encoder(void)
{
  uint16_t pos = (uint16_t)__HAL_TIM_GET_COUNTER(&htim2);
  int16_t delta = (int16_t)(uint16_t)(pos - previous);
  int minimum = stage == 8 ? 20 : 50;
  previous = pos;
  if (state != IDLE || capture) {
    detent = 0;
    return;
  }
  detent += delta;
  cfg.target = Limit(cfg.target + detent / 4, minimum, 300);
  detent %= 4;
  if ((cfg.target == minimum && detent < 0) ||
      (cfg.target == 300 && detent > 0)) detent = 0;
}

static int Drive(int duty, State next, uint32_t now)
{
  if (!Pump_Set(duty)) {
    Halt(STOPPED,"INTERLOCK",now);
    return 0;
  }
  Change(next,now);
  return 1;
}

static void Start(uint32_t now)
{
  if (stage < 8 || now - sample_at > 250U || !Stable() || capture || gross < 5000 ||
      gross > 400000 || gross + cfg.target * 1000 > 800000 ||
      (stage == 8 && (!tared || net < -2000 || net > 2000))) {
    Log_Put("# CHECK CUP TARE CAL\r\n");
    Buzzer_Beep(250);
    return;
  }
  if (stage >= 9) tare = gross;
  tared = 1;
  net = gross - tare;
  goal = cfg.target * 1000;
  if (!Drive((int)cfg.fast,FAST,now)) return;
  ++cycle;
  if (stage >= 13) {
    sprintf(line,"# BEGIN %lu TARE %ld FAST %lu SLOW %lu BACK %lu\r\n",
            (unsigned long)cycle,(long)tare,(unsigned long)cfg.fast,
            (unsigned long)cfg.slow,(unsigned long)cfg.reverse_ms);
    Log_Put(line);
  }
  began = gain_at = speed_at = now;
  speed_base = gain_base = peak = net;
  flow = predicted = last_cut = 0;
  trims = end_valid = 0;
  reason = "OK";
  Buzzer_Beep(60);
}

static void Finish(uint32_t now)
{
  Pump_Stop();
  if (Pump_Tripped()) {
    Halt(STOPPED,"STOP",now);
    return;
  }
  Change(DONE,now);
  Result(now);
  /* 补液会改变误差来源，只用一次停泵后直接合格的样本更新余量。 */
  if (stage >= 10 && !trims && error >= -3000 && error <= 3000)
    cfg.lead_mg = Limit(cfg.lead_mg + error / 4,0,3000);
  Buzzer_Beep(300);
}

static void Control(uint32_t now, int fresh)
{
  int32_t left;
  uint32_t dt = now - changed;
  if (state == JOG) {
    if (dt >= 1000U) {
      Pump_Stop();
      Change(IDLE,now);
      Log_Put("# JOG END\r\n");
    }
    return;
  }
  if (!Running()) return;
  if (!valid || !online) { Halt(FAULT,"NO DATA",now); return; }
  if (now - began >= 600000U) { Halt(FAULT,"TIME LIMIT",now); return; }
  if (net > goal + 3000) { Halt(FAULT,"OVER",now); return; }
  if (net < -3000 || net < peak - 7000) { Halt(FAULT,"CUP DROP",now); return; }
  if (net > peak) peak = net;
  if (state == WAIT_BACK) {
    if (dt >= 600U && fresh) Drive(-(int)cfg.fast,BACK,now);
    return;
  }
  if (state == BACK) {
    if (dt >= cfg.reverse_ms) {
      Pump_Stop();
      Change(SETTLE,now);
    }
    return;
  }
  left = goal - net;
  if (state == TRIM) {
    if (dt >= 250U || left <= 0) {
      Pump_Stop();
      Change(SETTLE,now);
    }
    return;
  }
  if (state == SETTLE) {
    if (dt >= 12000U) { Halt(FAULT,"UNSTABLE",now); return; }
    if (!fresh || dt < 1500U || !Stable()) return;
    if (stage >= 10 && left > 1000) {
      if (trims >= 4 || left > 5000) { Halt(FAULT,"UNDER",now); return; }
      if (Drive((int)cfg.fast,TRIM,now)) ++trims;
    } else Finish(now);
    return;
  }
  if (!fresh) return;
  if (now - gain_at >= 8000U) {
    if (net - gain_base < 500) { Halt(FAULT,"NO GAIN",now); return; }
    gain_base = net;
    gain_at = now;
  }
  if (now - speed_at >= 1000U) {
    flow = Limit((net - speed_base) * 1000 / (int32_t)(now - speed_at),0,50000);
    speed_base = net;
    speed_at = now;
  }
  /* 短窗口增重估算流量，预留滤波滞后和停泵后余滴。 */
  predicted = stage >= 9 ? Limit(flow * 350 / 1000 + cfg.lead_mg,0,5000) : 0;
  if (left <= predicted) {
    Pump_Stop();
    last_cut = net;
    Change(stage >= 12 && cfg.reverse_ms ? WAIT_BACK : SETTLE,now);
  } else if (stage >= 9 && state == FAST && left <= 10000) {
    Drive((int)cfg.slow,SLOW,now);
  }
}

static void Inputs(uint32_t now, uint8_t keys, uint8_t ch)
{
  if (state == DONE || state == STOPPED || state == FAULT) {
    /* 松开停止键后，单独按去皮键确认，不在同一次按键中启动。 */
    if (now - changed >= 250U && keys == KEY_EVENT_TARE && Pump_Clear()) {
      Change(IDLE,now);
      tared = end_valid = 0;
      reason = "OK";
      ResetScale();
      Log_Put("# IDLE\r\n");
    }
    return;
  }
  if (state != IDLE || Pump_Tripped() || capture) return;
  if (ch) {
    if (ch == 'B') Buzzer_Beep(100);
    if ((ch == 'Z' || ch == 'C') && online) {
      if (ch == 'Z') {
        Weight_StartZero();
        capture = 1;
      } else capture = Weight_StartCalibration();
      if (capture) {
        ResetScale();
        Log_Put("# CAPTURE\r\n");
      } else Log_Put("# ZERO FIRST\r\n");
    }
    if (stage == 7 && (ch == 'F' || ch == 'R') && online && now - sample_at <= 250U) {
      Drive(ch == 'F' ? (int)cfg.fast : -(int)cfg.fast,JOG,now);
    }
    if (stage == 7 && (ch == '+' || ch == '-')) {
      cfg.fast = Limit((int32_t)cfg.fast + (ch == '+' ? 5 : -5),30,100);
      sprintf(line,"# JOG DUTY %lu\r\n",(unsigned long)cfg.fast);
      Log_Put(line);
    }
    if (stage >= 12 && ch == 'V') {
      cfg.reverse_ms = cfg.reverse_ms ? 0 : 100;
      Log_Put(cfg.reverse_ms ? "# BACK 100 MS\r\n" : "# BACK OFF\r\n");
    }
    if (stage >= 12 && ch == 'W') {
      if (Stable() && Weight_IsCalibrated() && Pump_Duty() == 0 &&
          !Pump_Tripped()) {
        Weight_Export(&cfg.zero,&cfg.scale);
        Log_Put(Param_Save(&cfg) ? "# SAVE OK\r\n" : "# SAVE FAILED\r\n");
      } else Log_Put("# SAVE BLOCKED\r\n");
    }
    return;
  }
  if (keys == KEY_EVENT_TARE && Stable()) {
    tare = gross;
    net = 0;
    tared = 1;
    Buzzer_Beep(70);
    Log_Put("# TARE OK\r\n");
  } else if (keys == KEY_EVENT_START) Start(now);
}

static void Trace(uint32_t now)
{
  static uint32_t tick;
  if (now - tick < 200U) return;
  tick = now;
  sprintf(line,"D,%lu,%lu,%s,%ld,%u,%ld,%ld,%ld,%d,%ld,%d,%ld,%s,%lu\r\n",
          (unsigned long)now,(unsigned long)cycle,names[state],(long)cfg.target,
          valid,(long)raw,(long)gross,(long)net,Pump_Duty(),(long)flow,
          Stable(),(long)cfg.lead_mg,reason,(unsigned long)(now - sample_at));
  Log_Put(line);
}

static void Screen(uint32_t now)
{
  static uint32_t tick;
  static uint8_t row, pos;
  static char buf[22];
  char part[5];
  long value;
  if (!display || now - tick < 8U) return;
  tick = now;
  if (!pos) {
    memset(buf,' ',21);
    buf[21] = 0;
    if (row == 0) sprintf(line,"%s %s",names[state],reason);
    else if (row == 1) sprintf(line,"TARGET %ld G",(long)cfg.target);
    else if (row == 2) {
      if (state == DONE && end_valid) sprintf(line,"FINAL %ld MG",(long)end_net);
      else if (!online) strcpy(line,"NO DATA");
      else if (capture) strcpy(line,"CAPTURE");
      else if (!valid) strcpy(line,Weight_IsCalibrated() ? "WAIT" : "UNCAL");
      else {
        value = tared ? net : gross;
        if (value < 0) value = -value;
        sprintf(line,"%s %s%ld.%ld G",tared ? "NET" : "GROSS",
                (tared ? net : gross) < 0 ? "-" : "",value/1000,value/100%10);
      }
    } else if (state == DONE) {
      sprintf(line,"E%ldMG %lu.%luS",(long)error,(unsigned long)(elapsed/1000),
              (unsigned long)(elapsed/100%10));
    } else sprintf(line,"%s PWM %d",Stable() ? "STABLE" : "WAIT",Pump_Duty());
    memcpy(buf,line,strlen(line) > 20 ? 20 : strlen(line));
  }
  memcpy(part,buf+pos,4);
  part[4] = 0;
  if (OLED_Text(row*2,pos*6,part) != HAL_OK) {
    display = 0;
    Log_Put("# OLED OFFLINE\r\n");
    return;
  }
  pos += 4;
  if (pos == 20) { pos = 0; row = (row + 1U) % 4U; }
}

void Fill_Init(void)
{
  Pump_Init();
  Buzzer_Init();
  Keys_Init();
  Weight_Init();
  ResetScale();
  previous = 32768;
  __HAL_TIM_SET_COUNTER(&htim2,previous);
  if (HAL_TIM_Encoder_Start(&htim2,TIM_CHANNEL_ALL) != HAL_OK) Error_Handler();
  display = OLED_Init() == HAL_OK;
  HX711_Init();
  Log_Init();
  if (stage >= 14) {
    Log_Put("# Z C B S V W / STOP FIRST\r\n");
    if (!display) Log_Put("# OLED OFFLINE\r\n");
  }
  if (stage >= 12) {
    if (Param_Load(&cfg)) {
      Weight_Restore(cfg.zero,cfg.scale);
      Log_Put("# PARAM OK\r\n");
    } else Log_Put("# CAL REQUIRED\r\n");
    watchdog.Instance = IWDG;
    watchdog.Init.Prescaler = IWDG_PRESCALER_64;
    watchdog.Init.Reload = 1249;
    if (HAL_IWDG_Init(&watchdog) != HAL_OK) Error_Handler();
  }
  sprintf(line,"# STEP %d TARGET %ld BACK %lu\r\n",stage,(long)cfg.target,
          (unsigned long)cfg.reverse_ms);
  Log_Put(line);
  sample_at = HAL_GetTick();
}

void Fill_Task(void)
{
  static uint32_t blink;
  uint32_t now = HAL_GetTick();
  uint8_t keys = Keys_Poll(now);
  uint8_t ch = Log_Command();
  int fresh;
  if (keys & KEY_EVENT_STOP) Pump_Trip();
  if (Pump_Tripped() && state != FAULT && state != STOPPED)
    Halt(STOPPED,"STOP",now);
  fresh = Sample(now);
  Encoder();
  Control(now,fresh);
  Inputs(now,keys,ch);
  Pump_Service();
  Buzzer_Task(now);
  if (now - blink >= 500U) {
    blink = now;
    HAL_GPIO_TogglePin(GPIOC,GPIO_PIN_13);
  }
  Trace(now);
  Log_Task();
  Screen(now);
  if (stage >= 12) HAL_IWDG_Refresh(&watchdog);
}
