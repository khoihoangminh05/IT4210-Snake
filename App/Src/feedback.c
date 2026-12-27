/**
 * @file    feedback.c
 * @brief   Sound / vibration / LED patterns.
 *
 * Buzzer: TIM3 clock 90 MHz / (89+1) = 1 MHz, so ARR = 1e6 / f - 1 sets the
 * note frequency and CCR = (ARR+1)/2 gives a 50 % square wave (loudest).
 * Motor:  TIM4 clock 90 MHz / (8+1) = 10 MHz, ARR = 499 -> 20 kHz PWM (above
 * hearing), CCR = duty% * 5 sets the vibration strength.
 */
#include "feedback.h"
#include "app_config.h"
#include "app_tasks.h"
#include "log.h"
#include "main.h"
#include "tim.h"
#include "cmsis_os.h"

#define LED_G  0x01u   /* LD3 green */
#define LED_R  0x02u   /* LD4 red   */

typedef struct
{
  uint16_t freq;       /* Hz, 0 = silence  */
  uint8_t  motor;      /* % duty, 0 = off  */
  uint8_t  led;        /* LED_G | LED_R    */
  uint16_t ms;         /* 0 = end of list  */
} Step;

#define END {0, 0, 0, 0}

/* Required by the topic: hitting the edge of the screen = buzzer + motor */
static const Step P_HIT_WALL[]   = { {350, 100, LED_R, 180}, {220, 100, LED_R, 270}, {0, 0, LED_R, 250}, END };
static const Step P_HIT_SELF[]   = { {440, 90, LED_R, 180}, {0, 0, LED_R, 40}, {349, 90, LED_R, 220},
                                     {262, 0, LED_R, 300}, END };
static const Step P_HIT_OBST[]   = { {300, 100, LED_R, 120}, {0, 0, LED_R, 40}, {200, 100, LED_R, 300}, END };
static const Step P_EAT_FOOD[]   = { {1200, 100, LED_G, 60}, {0, 65, LED_G, 60}, END };
static const Step P_EAT_BONUS[]  = { {1046, 100, LED_G, 80}, {0, 0, 0, 35}, {1568, 100, LED_G, 95},
                                     {0, 0, LED_G, 50}, END };
static const Step P_BONUS[]      = { {1568, 0, LED_G, 40}, {2093, 0, 0, 40}, END };
static const Step P_NEAR_WALL[]  = { {1800, 100, 0, 40}, {0, 25, 0, 50}, END };
static const Step P_MENU_MOVE[]  = { {1500, 0, 0, 8}, END };
static const Step P_MENU_CLICK[] = { {2000, 20, 0, 22}, END };
static const Step P_PAUSE[]      = { {880, 0, 0, 60}, {660, 0, 0, 70}, END };
static const Step P_RESUME[]     = { {660, 0, 0, 60}, {880, 0, 0, 70}, END };
static const Step P_COUNTDOWN[]  = { {880, 50, 0, 90}, END };
static const Step P_GO[]         = { {1760, 80, LED_G, 180}, END };
static const Step P_RECORD[]     = { {523, 0, LED_G, 110}, {659, 0, 0, 110}, {784, 0, LED_G, 110},
                                     {1046, 60, LED_G, 300}, END };
static const Step P_STARTUP[]    = { {523, 0, 0, 70}, {784, 0, 0, 70}, {1046, 40, LED_G, 130}, END };
static const Step P_TEST_BUZ[]   = { {262, 0, 0, 140}, {294, 0, 0, 140}, {330, 0, 0, 140}, {349, 0, 0, 140},
                                     {392, 0, 0, 140}, {440, 0, 0, 140}, {494, 0, 0, 140}, {523, 0, LED_G, 280}, END };
static const Step P_TEST_MOT[]   = { {0, 30, 0, 300}, {0, 0, 0, 150}, {0, 60, 0, 300}, {0, 0, 0, 150},
                                     {0, 100, LED_R, 400}, END };

typedef struct
{
  const Step *steps;
  uint8_t prio;        /* a pattern only interrupts one of lower/equal priority */
  uint8_t ignore_mode; /* test patterns always play                              */
} Pattern;

static const Pattern PATTERNS[FB_COUNT] = {
  [FB_HIT_WALL]     = { P_HIT_WALL, 9, 0 },
  [FB_HIT_SELF]     = { P_HIT_SELF, 9, 0 },
  [FB_HIT_OBSTACLE] = { P_HIT_OBST, 9, 0 },
  [FB_EAT_FOOD]     = { P_EAT_FOOD, 4, 0 },
  [FB_EAT_BONUS]    = { P_EAT_BONUS, 5, 0 },
  [FB_BONUS_SPAWN]  = { P_BONUS, 3, 0 },
  [FB_NEAR_WALL]    = { P_NEAR_WALL, 2, 0 },
  [FB_MENU_MOVE]    = { P_MENU_MOVE, 1, 0 },
  [FB_MENU_CLICK]   = { P_MENU_CLICK, 2, 0 },
  [FB_PAUSE]        = { P_PAUSE, 3, 0 },
  [FB_RESUME]       = { P_RESUME, 3, 0 },
  [FB_COUNTDOWN]    = { P_COUNTDOWN, 3, 0 },
  [FB_GO]           = { P_GO, 4, 0 },
  [FB_NEW_RECORD]   = { P_RECORD, 8, 0 },
  [FB_STARTUP]      = { P_STARTUP, 6, 0 },
  [FB_TEST_BUZZER]  = { P_TEST_BUZ, 7, 1 },
  [FB_TEST_MOTOR]   = { P_TEST_MOT, 7, 1 },
};

static volatile uint8_t s_mode = FBMODE_ALL;

static void out_buzzer(uint16_t f)
{
  if (f == 0)
  {
    /* silence = transistor of the module OFF: pin LOW for a normal module,
     * pin HIGH (CCR > ARR -> output stays high) for a "low level trigger" one */
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, BUZZER_ACTIVE_LOW ? 0xFFFFu : 0u);
    return;
  }
#if !BUZZER_PASSIVE
  /* active buzzer: it makes its own fixed tone, we can only switch it on/off,
   * so a pattern becomes a rhythm of beeps (pitch ignored) */
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, BUZZER_ACTIVE_LOW ? 0u : 0xFFFFu);
  return;
#endif
  uint32_t arr = 1000000u / f - 1u;
  __HAL_TIM_SET_AUTORELOAD(&htim3, arr);
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, (arr + 1u) / 2u);
}

static void out_motor(uint8_t pct)
{
  uint32_t arr = __HAL_TIM_GET_AUTORELOAD(&htim4);
  if (pct == 0u)
  {
    __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_2, 0u);
    return;
  }
  if (pct > 100u)
  {
    pct = 100u;
  }
  uint32_t duty = MOTOR_MIN_DUTY + ((100u - MOTOR_MIN_DUTY) * pct) / 100u;
  __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_2, (arr + 1u) * duty / 100u);
}

static void out_led(uint8_t led)
{
  HAL_GPIO_WritePin(LED3_GPIO_Port, LED3_Pin, (led & LED_G) ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LED4_GPIO_Port, LED4_Pin, (led & LED_R) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void apply(const Step *s, uint8_t ignore_mode)
{
  uint8_t mode = ignore_mode ? FBMODE_ALL : s_mode;
  out_buzzer(mode == FBMODE_ALL ? s->freq : 0);
  out_motor(mode != FBMODE_MUTE ? s->motor : 0);
  out_led(s->led);
}

static void feedback_all_off(void)
{
  out_buzzer(0);
  out_motor(0);
  out_led(0);
}

void feedback_set_mode(uint8_t mode)
{
  s_mode = mode < FBMODE_COUNT ? mode : FBMODE_ALL;
}

void feedback_init_hw(void)
{
  out_buzzer(0);
  __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_2, 0);
  HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1);
  HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_2);
}

void feedback_task(void *argument)
{
  (void)argument;
  const Pattern *cur = NULL;
  const Step *step = NULL;
  uint32_t step_end = 0;

  for (;;)
  {
    uint32_t timeout = osWaitForever;
    if (step != NULL)
    {
      int32_t left = (int32_t)(step_end - osKernelGetTickCount());
      timeout = left > 0 ? (uint32_t)left : 0u;
    }

    uint8_t ev;
    if (osMessageQueueGet(g_feedbackQueue, &ev, NULL, timeout) == osOK)
    {
      if (ev == FB_STOP_ALL)
      {
        cur = NULL;
        step = NULL;
        feedback_all_off();
        continue;
      }
      if (ev >= FB_COUNT || PATTERNS[ev].steps == NULL)
      {
        continue;
      }
      const Pattern *p = &PATTERNS[ev];
      if (cur == NULL || p->prio >= cur->prio)
      {
        cur = p;
        step = p->steps;
        apply(step, cur->ignore_mode);
        step_end = osKernelGetTickCount() + step->ms;
      }
      continue;
    }

    /* timeout: next step */
    if (step != NULL)
    {
      step++;
      if (step->ms == 0)
      {
        cur = NULL;
        step = NULL;
        feedback_all_off();
      }
      else
      {
        apply(step, cur->ignore_mode);
        step_end += step->ms;
      }
    }
  }
}
