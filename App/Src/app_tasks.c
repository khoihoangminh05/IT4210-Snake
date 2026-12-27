/**
 * @file    app_tasks.c
 * @brief   RTOS objects, GameTask (render loop) and the STM32 port layer.
 *
 *  InputTask (AboveNormal) --inputQueue-->  GameTask (Normal, ~60 FPS)
 *  UART RX ISR             --inputQueue-->      | app_update / app_render
 *                                               | display_swap (v-blank)
 *  GameTask --feedbackQueue--> FeedbackTask (AboveNormal): buzzer, motor, LEDs
 *  GameTask --storageQueue---> StorageTask (BelowNormal): flash sector 23
 *  Idle task: WFI (Sleep mode) + CPU load measurement
 */
#include "app_tasks.h"
#include "app_core.h"
#include "port.h"
#include "display.h"
#include "input.h"
#include "feedback.h"
#include "storage.h"
#include "power.h"
#include "log.h"
#include "main.h"
#include "rng.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdarg.h>
#include <string.h>

osMessageQueueId_t g_inputQueue;
osMessageQueueId_t g_feedbackQueue;
osMessageQueueId_t g_storageQueue;
osMutexId_t        g_crcMutex;

static AppCore    s_app;
static BootCause  s_boot;
static Settings   s_settings;
static HighScores s_scores;
static SnakeGame  s_restored;
static uint8_t    s_has_restored;

/* ---------------- start-up (before the scheduler) ------------------------------ */
void App_PreRtosInit(void)
{
  log_init();
  s_boot = power_boot_cause();
  power_backup_init();
  log_printf("==== IT4210 Snake (STM32F429I-DISC1, %lu MHz) ====", (unsigned long)(SystemCoreClock / 1000000u));
  log_printf("[boot] cause=%u boot#%lu standby#%lu", (unsigned)s_boot,
             (unsigned long)power_boot_count(), (unsigned long)power_standby_count());

  storage_load(&s_settings, &s_scores);
  if (s_boot == BOOT_STANDBY_WAKE)
  {
    s_has_restored = (uint8_t)power_snapshot_load(&s_restored);
    log_printf("[boot] woke from Standby, paused game %s", s_has_restored ? "restored" : "none");
  }
  else
  {
    power_snapshot_clear();
  }

  display_init();
  input_init_hw();
  feedback_init_hw();
  power_cpu_init();
  log_printf("[boot] keys: w/a/s/d move, space=SW, b=B1, B=hold B1, i=info, z=standby");
}

/* ---------------- RTOS objects (MX_FREERTOS_Init, before the tasks run) -------- */
void App_CreateRtosObjects(void)
{
  g_inputQueue = osMessageQueueNew(16, sizeof(InputEvent), NULL);
  g_feedbackQueue = osMessageQueueNew(8, sizeof(uint8_t), NULL);
  g_storageQueue = osMessageQueueNew(2, sizeof(StorageMsg), NULL);
  g_crcMutex = osMutexNew(NULL);
  display_rtos_init();
}

/* ---------------- hooks ---------------------------------------------------------- */
void App_IdleHook(void)
{
  power_idle_hook();
}

void App_Fatal(const char *why)
{
  __disable_irq();
  log_printf("[FATAL] %s", why);
  for (;;)
  {
    HAL_GPIO_TogglePin(LED4_GPIO_Port, LED4_Pin);
    for (volatile uint32_t i = 0; i < 3000000u; i++)
    {
    }
  }
}

/* ---------------- tasks ------------------------------------------------------------ */
void InputTask_Entry(void *argument)    { input_task(argument); }
void FeedbackTask_Entry(void *argument) { feedback_task(argument); }
void StorageTask_Entry(void *argument)  { storage_task(argument); }

void GameTask_Entry(void *argument)
{
  (void)argument;
  app_init(&s_app, &s_settings, &s_scores, s_boot, s_has_restored ? &s_restored : NULL,
           osKernelGetTickCount());

  uint32_t fps_t0 = osKernelGetTickCount();
  uint32_t frames = 0;
  for (;;)
  {
    uint32_t now = osKernelGetTickCount();
    InputEvent ev;
    while (osMessageQueueGet(g_inputQueue, &ev, NULL, 0) == osOK)
    {
      app_input(&s_app, &ev, now);
    }
    app_update(&s_app, now);

    uint32_t c0 = DWT->CYCCNT;
    app_render(&s_app, display_backbuffer(), display_bgcache());
    s_app.frame_ms = (uint8_t)((DWT->CYCCNT - c0) / (SystemCoreClock / 1000u));

    display_swap();                            /* blocks until v-blank       */

    frames++;
    if (now - fps_t0 >= 1000u)
    {
      s_app.fps = (uint8_t)frames;
      frames = 0;
      fps_t0 = now;
      power_cpu_update();
    }
  }
}

/* ---------------- port layer (see port.h) --------------------------------------------- */
void port_feedback(FeedbackEvent e)
{
  uint8_t v = (uint8_t)e;
  (void)osMessageQueuePut(g_feedbackQueue, &v, 0, 0);
}

void port_save(const Settings *s, const HighScores *hs)
{
  StorageMsg m;
  m.settings = *s;
  m.scores = *hs;
  storage_bkp_settings_write(s);               /* instant, survives Standby */
  (void)osMessageQueuePut(g_storageQueue, &m, 0, 0);
}

void port_apply_settings(const Settings *s)
{
  feedback_set_mode(s->feedback);
  input_set_tilt(s->control == CTRL_TILT);
  storage_bkp_settings_write(s);
}

void port_get_diag(DiagInfo *d)
{
  memset(d, 0, sizeof(*d));
  input_fill_diag(d);
  d->heap_free = xPortGetFreeHeapSize();
  d->heap_min = xPortGetMinimumEverFreeHeapSize();
  d->stack_free[0] = (uint16_t)uxTaskGetStackHighWaterMark((TaskHandle_t)gameTaskHandle);
  d->stack_free[1] = (uint16_t)uxTaskGetStackHighWaterMark((TaskHandle_t)inputTaskHandle);
  d->stack_free[2] = (uint16_t)uxTaskGetStackHighWaterMark((TaskHandle_t)feedbackTaskHandle);
  d->stack_free[3] = (uint16_t)uxTaskGetStackHighWaterMark((TaskHandle_t)storageTaskHandle);
  d->cpu_load = power_cpu_load();
  d->fps = s_app.fps;
  d->frame_ms = s_app.frame_ms;
  d->uptime_s = osKernelGetTickCount() / 1000u;
  d->boot_count = power_boot_count();
  d->standby_count = power_standby_count();
  d->flash_seq = storage_seq();
  d->reset_cause = (uint8_t)s_boot;
}

uint32_t port_random(void)
{
  uint32_t v = 0;
  if (HAL_RNG_GenerateRandomNumber(&hrng, &v) != HAL_OK)
  {
    v = DWT->CYCCNT * 2654435761u;             /* never expected */
  }
  return v;
}

void port_log(const char *fmt, ...)
{
  va_list ap;
  va_start(ap, fmt);
  log_vprintf(fmt, ap);
  va_end(ap);
}

void port_enter_standby(const SnakeGame *paused_game, const Settings *s)
{
  power_enter_standby(paused_game, s);
}
