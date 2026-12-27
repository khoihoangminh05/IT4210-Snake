/**
 * @file    input.c
 * @brief   InputTask (priority AboveNormal, 10 ms period).
 *
 * Joystick: ADC1 converts PC3 (X, IN13) and PA5 (Y, IN5) continuously; DMA2
 * Stream0 copies the results into adc_dma[] in circular mode, so the CPU never
 * waits for a conversion. The DMA interrupts are switched off: the task just
 * reads the buffer every 10 ms, averages it and applies a 4-sample moving
 * average, a dead zone with hysteresis and auto-repeat for the menus.
 */
#include "input.h"
#include "app_config.h"
#include "app_tasks.h"
#include "log.h"
#include "main.h"
#include "adc.h"
#include "cmsis_os.h"
#include "stm32f429i_discovery_ts.h"
#include "stm32f429i_discovery_gyroscope.h"
#include <stdlib.h>
#include <string.h>

#define ADC_SEQ        8                     /* conversions kept per channel */
#define FLAG_WAKE      0x0001u               /* set by the EXTI callback      */

extern DMA_HandleTypeDef hdma_adc1;

static uint16_t adc_dma[ADC_SEQ * 2];        /* X,Y,X,Y,... written by DMA    */
static uint16_t hist_x[4], hist_y[4];
static uint8_t  hist_i;
static uint16_t s_x, s_y;                    /* filtered                      */
static uint16_t s_cx = JOY_CENTER_DEFAULT, s_cy = JOY_CENTER_DEFAULT;
static Dir      s_dir = DIR_NONE;
static uint32_t s_dir_t0, s_repeat_t;

typedef struct
{
  GPIO_TypeDef *port;
  uint16_t pin;
  uint8_t  active_high;
  uint8_t  stable;                           /* debounced state (1 = down)    */
  uint8_t  raw_prev;
  uint32_t raw_t;
  uint32_t down_t;
  uint8_t  long_sent;
} Button;

static Button s_btn[2] = {
  [BTN_SW] = { JOY_SW_GPIO_Port, JOY_SW_Pin, 0, 0, 0, 0, 0, 0 },
  [BTN_B1] = { USER_BTN_GPIO_Port, USER_BTN_Pin, 1, 0, 0, 0, 0, 0 },
};

static uint8_t  s_touch_ok, s_touch_down;
static int16_t  s_touch_x, s_touch_y, s_touch_x0, s_touch_y0;

static uint8_t  s_gyro_ok, s_gyro_id;
static int16_t  s_gyro_dps[3];
static volatile uint8_t s_tilt;
static uint32_t s_tilt_t;

/* ---------------- helpers ---------------------------------------------------- */
static void post(uint8_t type, uint8_t code, uint8_t flags, uint8_t src, int16_t x, int16_t y)
{
  InputEvent e = { type, code, flags, src, x, y };
  (void)osMessageQueuePut(g_inputQueue, &e, 0, 0);
}

static const char *dir_txt(Dir d)
{
  static const char *const N[] = { "CENTER", "UP", "DOWN", "LEFT", "RIGHT" };
  return N[d <= DIR_RIGHT ? d : 0];
}

/* EXTI0 (B1) and EXTI2 (joystick SW): wake the task at once */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  if ((GPIO_Pin == USER_BTN_Pin || GPIO_Pin == JOY_SW_Pin) && inputTaskHandle != NULL)
  {
    (void)osThreadFlagsSet(inputTaskHandle, FLAG_WAKE);
  }
}

/* ---------------- init -------------------------------------------------------- */
void input_init_hw(void)
{
  /* The BSP SDRAM driver (called by BSP_LCD_Init) re-initialises DMA2
   * Stream0 for its own memory-to-memory transfers - the same stream CubeMX
   * gave to ADC1. Restore the ADC configuration (kept in hdma_adc1.Init). */
  HAL_DMA_DeInit(&hdma_adc1);
  HAL_DMA_Init(&hdma_adc1);
  HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_dma, ADC_SEQ * 2);
  /* nobody needs the "buffer full" interrupt (~3 kHz): turn it off */
  __HAL_DMA_DISABLE_IT(&hdma_adc1, DMA_IT_TC | DMA_IT_HT);

  s_touch_ok = (BSP_TS_Init(LCD_W, LCD_H) == TS_OK);
  s_gyro_ok = (BSP_GYRO_Init() == GYRO_OK);
  s_gyro_id = s_gyro_ok ? BSP_GYRO_ReadID() : 0;
}

void input_set_tilt(uint8_t enabled)
{
  s_tilt = enabled;
}

/* ---------------- joystick ------------------------------------------------------ */
static void read_adc(uint16_t *x, uint16_t *y)
{
  uint32_t sx = 0, sy = 0;
  for (int i = 0; i < ADC_SEQ; i++)
  {
    sx += adc_dma[2 * i];
    sy += adc_dma[2 * i + 1];
  }
  *x = (uint16_t)(sx / ADC_SEQ);
  *y = (uint16_t)(sy / ADC_SEQ);
}

static void calibrate(void)
{
  uint32_t sx = 0, sy = 0;
  for (int i = 0; i < 16; i++)
  {
    uint16_t x, y;
    osDelay(3);
    read_adc(&x, &y);
    sx += x;
    sy += y;
  }
  uint16_t cx = (uint16_t)(sx / 16), cy = (uint16_t)(sy / 16);
  /* keep the default if the stick was held (or not connected) at boot */
  if (abs((int)cx - JOY_CENTER_DEFAULT) < 600 && abs((int)cy - JOY_CENTER_DEFAULT) < 600)
  {
    s_cx = cx;
    s_cy = cy;
  }
  for (int i = 0; i < 4; i++)
  {
    hist_x[i] = s_cx;
    hist_y[i] = s_cy;
  }
  log_printf("[joy] centre x=%u y=%u", s_cx, s_cy);
}

static void joystick_poll(uint32_t now)
{
  uint16_t x, y;
  read_adc(&x, &y);
  hist_x[hist_i] = x;
  hist_y[hist_i] = y;
  hist_i = (uint8_t)((hist_i + 1u) & 3u);
  s_x = (uint16_t)((hist_x[0] + hist_x[1] + hist_x[2] + hist_x[3]) / 4u);
  s_y = (uint16_t)((hist_y[0] + hist_y[1] + hist_y[2] + hist_y[3]) / 4u);

  int dx = (int)s_x - (int)s_cx;
  int dy = (int)s_y - (int)s_cy;
#if JOY_SWAP_XY
  { int t = dx; dx = dy; dy = t; }
#endif
#if JOY_INVERT_X
  dx = -dx;
#endif
#if JOY_INVERT_Y
  dy = -dy;                                   /* now dy > 0 means "down"    */
#endif

  int ax = abs(dx), ay = abs(dy);
  Dir d = s_dir;
  if (s_dir == DIR_NONE)
  {
    if (ax > JOY_DEADZONE || ay > JOY_DEADZONE)
    {
      d = (ax >= ay) ? (dx > 0 ? DIR_RIGHT : DIR_LEFT) : (dy > 0 ? DIR_DOWN : DIR_UP);
    }
  }
  else
  {
    int along = (s_dir == DIR_LEFT || s_dir == DIR_RIGHT) ? ax : ay;
    int other = (s_dir == DIR_LEFT || s_dir == DIR_RIGHT) ? ay : ax;
    if (other > JOY_DEADZONE && other > along)
    {
      d = (ax >= ay) ? (dx > 0 ? DIR_RIGHT : DIR_LEFT) : (dy > 0 ? DIR_DOWN : DIR_UP);
    }
    else if (along < JOY_RELEASE)
    {
      d = DIR_NONE;                           /* hysteresis: release lower  */
    }
  }

  if (d != s_dir)
  {
    s_dir = d;
    s_dir_t0 = now;
    s_repeat_t = now + JOY_REPEAT_DELAY_MS;
    if (d != DIR_NONE)
    {
      post(IN_DIR, (uint8_t)d, 0, SRC_JOYSTICK, 0, 0);
    }
    log_printf("[joy] %s (x=%u y=%u)", dir_txt(d), s_x, s_y);
  }
  else if (d != DIR_NONE && (int32_t)(now - s_repeat_t) >= 0)
  {
    s_repeat_t = now + JOY_REPEAT_RATE_MS;
    post(IN_DIR, (uint8_t)d, IN_FLAG_REPEAT, SRC_JOYSTICK, 0, 0);
  }
}

/* ---------------- buttons --------------------------------------------------------- */
static void buttons_poll(uint32_t now)
{
  for (uint8_t i = 0; i < 2; i++)
  {
    Button *b = &s_btn[i];
    uint8_t level = (HAL_GPIO_ReadPin(b->port, b->pin) == GPIO_PIN_SET);
    uint8_t raw = b->active_high ? level : (uint8_t)!level;
    if (raw != b->raw_prev)
    {
      b->raw_prev = raw;
      b->raw_t = now;
    }
    if (raw != b->stable && (now - b->raw_t) >= BTN_DEBOUNCE_MS)
    {
      b->stable = raw;
      if (raw)
      {
        b->down_t = now;
        b->long_sent = 0;
      }
      else if (!b->long_sent)
      {
        post(IN_BTN, i, 0, SRC_BUTTON, 0, 0);            /* short press     */
        log_printf("[btn] %s press", i == BTN_SW ? "SW" : "B1");
      }
    }
    if (b->stable && !b->long_sent && (now - b->down_t) >= BTN_LONG_MS)
    {
      b->long_sent = 1;
      post(IN_BTN, i, IN_FLAG_LONG, SRC_BUTTON, 0, 0);   /* long press      */
      log_printf("[btn] %s long press", i == BTN_SW ? "SW" : "B1");
    }
  }
}

/* ---------------- touch screen ------------------------------------------------------- */
static void touch_poll(void)
{
  if (!s_touch_ok)
  {
    return;
  }
  TS_StateTypeDef ts;
  BSP_TS_GetState(&ts);
  if (ts.TouchDetected)
  {
    s_touch_x = (int16_t)ts.X;
    s_touch_y = (int16_t)ts.Y;
    if (!s_touch_down)
    {
      s_touch_down = 1;
      s_touch_x0 = s_touch_x;
      s_touch_y0 = s_touch_y;
    }
  }
  else if (s_touch_down)
  {
    s_touch_down = 0;
    int dx = s_touch_x - s_touch_x0, dy = s_touch_y - s_touch_y0;
    if (abs(dx) >= SWIPE_MIN_PX || abs(dy) >= SWIPE_MIN_PX)
    {
      Dir d = (abs(dx) > abs(dy)) ? (dx > 0 ? DIR_RIGHT : DIR_LEFT) : (dy > 0 ? DIR_DOWN : DIR_UP);
      post(IN_SWIPE, (uint8_t)d, 0, SRC_TOUCH, s_touch_x0, s_touch_y0);
      log_printf("[touch] swipe %s", dir_txt(d));
    }
    else
    {
      post(IN_TAP, 0, 0, SRC_TOUCH, s_touch_x0, s_touch_y0);
      log_printf("[touch] tap %d,%d", s_touch_x0, s_touch_y0);
    }
  }
}

/* ---------------- gyroscope (tilt control) -------------------------------------------- */
static void gyro_poll(uint32_t now)
{
  if (!s_gyro_ok)
  {
    return;
  }
  float mdps[3];
  BSP_GYRO_GetXYZ(mdps);                       /* milli-degrees per second   */
  for (int i = 0; i < 3; i++)
  {
    s_gyro_dps[i] = (int16_t)(mdps[i] / 1000.0f);
  }
  if (!s_tilt || (now - s_tilt_t) < TILT_REFRACTORY_MS)
  {
    return;
  }
  int gx = s_gyro_dps[0], gy = s_gyro_dps[1];
#if TILT_SWAP_XY
  { int t = gx; gx = gy; gy = t; }
#endif
#if TILT_INVERT_X
  gx = -gx;
#endif
#if TILT_INVERT_Y
  gy = -gy;
#endif
  /* rotation around X (top edge toward/away from you) -> up/down,
   * rotation around Y (left/right edge down)          -> left/right */
  Dir d = DIR_NONE;
  if (abs(gx) > TILT_THRESHOLD_DPS && abs(gx) >= abs(gy))
  {
    d = gx > 0 ? DIR_UP : DIR_DOWN;
  }
  else if (abs(gy) > TILT_THRESHOLD_DPS)
  {
    d = gy > 0 ? DIR_RIGHT : DIR_LEFT;
  }
  if (d != DIR_NONE)
  {
    s_tilt_t = now;
    post(IN_DIR, (uint8_t)d, 0, SRC_TILT, 0, 0);
    log_printf("[tilt] %s (gx=%d gy=%d dps)", dir_txt(d), gx, gy);
  }
}

/* ---------------- task --------------------------------------------------------------- */
void input_task(void *argument)
{
  (void)argument;
  log_start_rx();
  calibrate();
  uint32_t tick = 0;
  for (;;)
  {
    /* 10 ms period, or earlier when a button edge raised an EXTI */
    (void)osThreadFlagsWait(FLAG_WAKE, osFlagsWaitAny, 10);
    uint32_t now = osKernelGetTickCount();
    buttons_poll(now);
    joystick_poll(now);
    if ((tick++ & 1u) == 0u)                   /* 20 ms                       */
    {
      touch_poll();
      gyro_poll(now);
    }
  }
}

void input_fill_diag(DiagInfo *d)
{
  d->adc_x = s_x;
  d->adc_y = s_y;
  d->center_x = s_cx;
  d->center_y = s_cy;
  d->joy_dir = (uint8_t)s_dir;
  d->sw_down = s_btn[BTN_SW].stable;
  d->b1_down = s_btn[BTN_B1].stable;
  d->touch_down = s_touch_down;
  d->touch_x = s_touch_x;
  d->touch_y = s_touch_y;
  d->gyro_ok = s_gyro_ok;
  d->gyro_id = s_gyro_id;
  memcpy(d->gyro_dps, s_gyro_dps, sizeof(s_gyro_dps));
}
