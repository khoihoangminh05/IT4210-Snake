/**
 * @file    storage.h
 * @brief   Persistent data.
 *   - Internal flash, sector 23 (0x081E0000, 128 KB, last sector of bank 2):
 *     append-only log of 48-byte records {magic, seq, settings, top 3, CRC}.
 *     A new record is written after the last one; the sector is erased only
 *     when it is full (~2700 saves), so the flash wears very slowly.
 *     Survives power removal.
 *   - RTC backup registers: settings + counters, survive Reset and Standby
 *     (not power removal: VBAT is tied to VDD on the DISC1 board).
 *   StorageTask (BelowNormal) does the slow flash work (erase ~1-2 s).
 */
#ifndef STORAGE_H
#define STORAGE_H

#include <stdint.h>
#include "app_types.h"

typedef struct
{
  Settings   settings;
  HighScores scores;
} StorageMsg;

void     storage_load(Settings *s, HighScores *hs);  /* before the scheduler */
void     storage_task(void *argument);
uint32_t storage_seq(void);                         /* last record number   */
void     storage_bkp_settings_write(const Settings *s);
uint32_t app_crc32(const void *data, uint32_t nbytes); /* hardware CRC unit  */

#endif /* STORAGE_H */
