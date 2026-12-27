/**
 * @file    power.c
 * @brief   Boot cause, backup domain, Standby entry, CPU load measurement.
 */
#include "power.h"
#include "app_tasks.h"
#include "display.h"
#include "feedback.h"
#include "storage.h"
#include "log.h"
#include "main.h"
#include "rtc.h"
#include "cmsis_os.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stddef.h>
#include <string.h>

#define BKP_MAGIC_VALUE   0x534E4B31u          /* "SNK1" */
#define SNAP_MAGIC        0x534E5053u          /* "SNPS" */

typedef struct
{
  uint32_t  magic;
  uint32_t  size;
  SnakeGame game;
  uint32_t  crc;
} Snapshot;

_Static_assert(sizeof(Snapshot) <= 4096, "backup SRAM is 4 KB");
_Static_assert((offsetof(Snapshot, crc) % 4) == 0, "CRC over whole words");

#define SNAP ((volatile Snapshot *)BKPSRAM_BASE)

/* ---------------- boot cause ------------------------------------------------- */
BootCause power_boot_cause(void)
{
  BootCause c;
  __HAL_RCC_PWR_CLK_ENABLE();
  if (__HAL_PWR_GET_FLAG(PWR_FLAG_SB) != RESET)
  {
    c = BOOT_STANDBY_WAKE;
  }
  else if (__HAL_RCC_GET_FLAG(RCC_FLAG_IWDGRST) || __HAL_RCC_GET_FLAG(RCC_FLAG_WWDGRST))
  {
    c = BOOT_WATCHDOG;
  }
  else if (__HAL_RCC_GET_FLAG(RCC_FLAG_PORRST) || __HAL_RCC_GET_FLAG(RCC_FLAG_BORRST))
  {
    c = BOOT_POWER_ON;
  }
  else if (__HAL_RCC_GET_FLAG(RCC_FLAG_SFTRST))
  {
    c = BOOT_SOFTWARE;
  }
  else
  {
    c = BOOT_PIN_RESET;
  }
  __HAL_RCC_CLEAR_RESET_FLAGS();
  /* same sequence as Lab 3: PA0 back to a normal input, clear SB and WU */
  HAL_PWR_DisableWakeUpPin(PWR_WAKEUP_PIN1);
  __HAL_PWR_CLEAR_FLAG(PWR_FLAG_SB);
  __HAL_PWR_CLEAR_FLAG(PWR_FLAG_WU);
  return c;
}

/* ---------------- backup domain ----------------------------------------------- */
void power_backup_init(void)
{
  HAL_PWR_EnableBkUpAccess();                  /* unlock RTC/backup writes   */
  __HAL_RCC_BKPSRAM_CLK_ENABLE();
  HAL_PWREx_EnableBkUpReg();                   /* keep backup SRAM in Standby */

  if (power_bkp_read(BKP_REG_MAGIC) != BKP_MAGIC_VALUE)
  {
    /* first start after power-up: backup domain is blank */
    power_bkp_write(BKP_REG_BOOTS, 0);
    power_bkp_write(BKP_REG_STANDBYS, 0);
    power_bkp_write(BKP_REG_SETTINGS, 0);
    power_snapshot_clear();
    power_bkp_write(BKP_REG_MAGIC, BKP_MAGIC_VALUE);
  }
  power_bkp_write(BKP_REG_BOOTS, power_bkp_read(BKP_REG_BOOTS) + 1u);
}

uint32_t power_bkp_read(uint32_t reg)
{
  return HAL_RTCEx_BKUPRead(&hrtc, reg);
}

void power_bkp_write(uint32_t reg, uint32_t value)
{
  HAL_RTCEx_BKUPWrite(&hrtc, reg, value);
}

uint32_t power_boot_count(void)    { return power_bkp_read(BKP_REG_BOOTS); }
uint32_t power_standby_count(void) { return power_bkp_read(BKP_REG_STANDBYS); }

/* ---------------- backup SRAM snapshot ------------------------------------------ */
void power_snapshot_save(const SnakeGame *g)
{
  static Snapshot s;                           /* built in RAM, then copied   */
  memset(&s, 0, sizeof(s));
  s.magic = SNAP_MAGIC;
  s.size = sizeof(Snapshot);
  s.game = *g;
  s.game.rand_fn = NULL;
  s.game.rand_ctx = NULL;
  s.crc = app_crc32(&s, offsetof(Snapshot, crc));
  memcpy((void *)SNAP, &s, sizeof(s));
}

void power_snapshot_clear(void)
{
  SNAP->magic = 0;
}

int power_snapshot_load(SnakeGame *g)
{
  static Snapshot s;
  memcpy(&s, (const void *)SNAP, sizeof(s));
  power_snapshot_clear();                      /* restore only once           */
  if (s.magic != SNAP_MAGIC || s.size != sizeof(Snapshot) ||
      s.crc != app_crc32(&s, offsetof(Snapshot, crc)) || !snake_validate(&s.game))
  {
    return 0;
  }
  *g = s.game;
  return 1;
}

/* ---------------- Standby ----------------------------------------------------- */
void power_enter_standby(const SnakeGame *paused, const Settings *s)
{
  log_printf("[pwr] entering Standby (paused game kept: %s). Press B1 to wake up.",
             paused ? "yes" : "no");
  if (paused)
  {
    power_snapshot_save(paused);
  }
  else
  {
    power_snapshot_clear();
  }
  storage_bkp_settings_write(s);
  power_bkp_write(BKP_REG_STANDBYS, power_bkp_read(BKP_REG_STANDBYS) + 1u);

  /* stop the other tasks that use SPI5 / the PWM outputs */
  osThreadSuspend(inputTaskHandle);
  osThreadSuspend(feedbackTaskHandle);
  feedback_all_off();
  display_off();
  log_flush(200);

  /* the WKUP pin wakes on a rising edge: wait until B1 is released */
  while (HAL_GPIO_ReadPin(USER_BTN_GPIO_Port, USER_BTN_Pin) == GPIO_PIN_SET)
  {
    osDelay(10);
  }
  osDelay(50);

  vTaskSuspendAll();
  __disable_irq();
  HAL_SuspendTick();
  SysTick->CTRL = 0;
  for (uint32_t i = 0; i < 8u; i++)
  {
    NVIC->ICER[i] = 0xFFFFFFFFu;               /* no interrupt may abort WFI */
    NVIC->ICPR[i] = 0xFFFFFFFFu;
  }
  HAL_PWR_DisableWakeUpPin(PWR_WAKEUP_PIN1);
  __HAL_PWR_CLEAR_FLAG(PWR_FLAG_WU);
  HAL_PWR_EnableWakeUpPin(PWR_WAKEUP_PIN1);
  HAL_PWR_EnterSTANDBYMode();                  /* wake-up = reset            */
  for (;;)
  {
  }
}

/* ---------------- CPU load (idle hook) ------------------------------------------- *
 * DWT->CYCCNT counts core clock cycles. Depending on the debug settings the
 * core clock may or may not run during WFI, so we count the cycles spent in
 * WFI and subtract them: active = elapsed cycles - sleeping cycles.            */
static volatile uint32_t s_sleep_cycles;
static uint32_t s_last_cyc, s_last_ms;
static uint8_t s_load;

void power_cpu_init(void)
{
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  s_last_cyc = 0;
  s_last_ms = HAL_GetTick();
}

void power_idle_hook(void)
{
  /* PRIMASK set: a pending interrupt still wakes the core from WFI, but its
   * handler (and any task switch it causes) only runs after __enable_irq(),
   * i.e. after we have read the counter - so only real sleep time is counted. */
  __disable_irq();
  uint32_t t0 = DWT->CYCCNT;
  __DSB();
  __WFI();                                     /* Sleep mode until next IRQ   */
  s_sleep_cycles += DWT->CYCCNT - t0;
  __enable_irq();
}

uint8_t power_cpu_update(void)
{
  if (!(CoreDebug->DEMCR & CoreDebug_DEMCR_TRCENA_Msk) || !(DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk))
  {
    power_cpu_init();                          /* a debugger detach cleared it */
    return s_load;
  }
  uint32_t now_ms = HAL_GetTick();
  uint32_t cyc = DWT->CYCCNT;
  uint32_t elapsed = (now_ms - s_last_ms) * (SystemCoreClock / 1000u);
  uint32_t counted = cyc - s_last_cyc;
  uint32_t sleep = s_sleep_cycles;
  s_sleep_cycles = 0;
  s_last_cyc = cyc;
  s_last_ms = now_ms;
  if (elapsed > 0u)
  {
    uint32_t active = counted > sleep ? counted - sleep : 0u;
    uint32_t pct = (uint32_t)(((uint64_t)active * 100u) / elapsed);
    s_load = (uint8_t)(pct > 100u ? 100u : pct);
  }
  return s_load;
}

uint8_t power_cpu_load(void)
{
  return s_load;
}
