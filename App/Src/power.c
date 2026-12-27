/**
 * @file    power.c
 * @brief   Boot cause, RTC backup registers, and CPU load measurement.
 */
#include "power.h"
#include "main.h"
#include "rtc.h"

#define BKP_MAGIC_VALUE   0x534E4B31u          /* "SNK1" */

/* ---------------- boot cause ------------------------------------------------- */
BootCause power_boot_cause(void)
{
  BootCause c;
  __HAL_RCC_PWR_CLK_ENABLE();
  if (__HAL_RCC_GET_FLAG(RCC_FLAG_IWDGRST) || __HAL_RCC_GET_FLAG(RCC_FLAG_WWDGRST))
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
  return c;
}

/* ---------------- backup domain ----------------------------------------------- */
void power_backup_init(void)
{
  HAL_PWR_EnableBkUpAccess();                  /* unlock RTC/backup writes   */

  if (power_bkp_read(BKP_REG_MAGIC) != BKP_MAGIC_VALUE)
  {
    /* first start after power-up: backup domain is blank */
    power_bkp_write(BKP_REG_BOOTS, 0);
    power_bkp_write(BKP_REG_SETTINGS, 0);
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

uint32_t power_boot_count(void) { return power_bkp_read(BKP_REG_BOOTS); }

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
