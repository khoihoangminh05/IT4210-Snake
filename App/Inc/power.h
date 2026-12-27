/**
 * @file    power.h
 * @brief   Boot cause, RTC backup registers, and CPU load measurement.
 */
#ifndef POWER_H
#define POWER_H

#include <stdint.h>
#include "app_types.h"

/* RTC backup register map */
#define BKP_REG_MAGIC     RTC_BKP_DR0
#define BKP_REG_SETTINGS  RTC_BKP_DR1
#define BKP_REG_BOOTS     RTC_BKP_DR2

BootCause power_boot_cause(void);            /* reads and clears reset flags */
void      power_backup_init(void);           /* unlock RTC backup registers  */
uint32_t  power_bkp_read(uint32_t reg);
void      power_bkp_write(uint32_t reg, uint32_t value);
uint32_t  power_boot_count(void);

void      power_cpu_init(void);
void      power_idle_hook(void);
uint8_t   power_cpu_update(void);            /* call once per second         */
uint8_t   power_cpu_load(void);

#endif /* POWER_H */
