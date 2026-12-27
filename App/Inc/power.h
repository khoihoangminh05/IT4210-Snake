/**
 * @file    power.h
 * @brief   Power management (chapter 6.1 / Lab 3).
 *   - Sleep: the FreeRTOS idle task executes WFI whenever no task is ready,
 *     the core sleeps until the next interrupt (SysTick, TIM6, LTDC, EXTI...).
 *   - Standby: after 60 s without input on a menu, or on request. Wake-up by
 *     the WKUP pin (PA0 = blue USER button) restarts the MCU from reset.
 *   - Data kept across Standby: RTC backup registers (settings, counters) and
 *     the 4 KB backup SRAM (a paused game), powered by the backup regulator.
 */
#ifndef POWER_H
#define POWER_H

#include <stdint.h>
#include "app_types.h"
#include "snake_engine.h"

/* RTC backup register map */
#define BKP_REG_MAGIC     RTC_BKP_DR0
#define BKP_REG_SETTINGS  RTC_BKP_DR1
#define BKP_REG_BOOTS     RTC_BKP_DR2
#define BKP_REG_STANDBYS  RTC_BKP_DR3

BootCause power_boot_cause(void);            /* reads and clears the flags  */
void      power_backup_init(void);           /* backup domain + backup SRAM */
uint32_t  power_bkp_read(uint32_t reg);
void      power_bkp_write(uint32_t reg, uint32_t value);
uint32_t  power_boot_count(void);
uint32_t  power_standby_count(void);

int       power_snapshot_load(SnakeGame *g); /* 1 if a valid game was found */
void      power_snapshot_save(const SnakeGame *g);
void      power_snapshot_clear(void);

void      power_enter_standby(const SnakeGame *paused, const Settings *s) __attribute__((noreturn));

void      power_cpu_init(void);
void      power_idle_hook(void);
uint8_t   power_cpu_update(void);            /* call once per second         */
uint8_t   power_cpu_load(void);

#endif /* POWER_H */
