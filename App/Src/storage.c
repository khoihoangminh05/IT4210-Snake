/**
 * @file    storage.c
 * @brief   High scores and settings in internal flash (sector 23) + backup regs.
 */
#include "storage.h"
#include "app_config.h"
#include "app_tasks.h"
#include "power.h"
#include "log.h"
#include "main.h"
#include "crc.h"
#include "cmsis_os.h"
#include <stddef.h>
#include <string.h>

#define REC_MAGIC   0x534E4B32u           /* "SNK2" (per-mode top 3) */

typedef struct
{
  uint32_t   magic;
  uint32_t   seq;
  Settings   settings;                    /*  8 bytes */
  HighScores scores;                      /* MODE_COUNT * 24 bytes */
  uint32_t   reserved;
  uint32_t   crc;                         /* CRC32 of everything above */
} FlashRecord;

_Static_assert((sizeof(FlashRecord) % 4) == 0, "word aligned");

#define REC_COUNT   (STORE_FLASH_SIZE / sizeof(FlashRecord))
#define REC_AT(i)   ((const FlashRecord *)(STORE_FLASH_ADDR + (i) * sizeof(FlashRecord)))

static uint32_t s_next;                   /* first empty slot */
static uint32_t s_seq;                    /* sequence of the last record */

uint32_t app_crc32(const void *data, uint32_t nbytes)
{
  uint32_t crc;
  int locked = (g_crcMutex != NULL && osKernelGetState() == osKernelRunning);
  if (locked)
  {
    osMutexAcquire(g_crcMutex, osWaitForever);
  }
  crc = HAL_CRC_Calculate(&hcrc, (uint32_t *)data, nbytes / 4u);
  if (locked)
  {
    osMutexRelease(g_crcMutex);
  }
  return crc;
}

static int record_ok(const FlashRecord *r)
{
  return r->magic == REC_MAGIC &&
         r->crc == app_crc32(r, offsetof(FlashRecord, crc));
}

static void defaults(Settings *s, HighScores *hs)
{
  memset(s, 0, sizeof(*s));
  s->mode = MODE_CLASSIC;
  s->level = LEVEL_NORMAL;
  s->theme = THEME_NEON;
  s->feedback = FBMODE_ALL;
  s->control = CTRL_JOYSTICK;
  memset(hs, 0, sizeof(*hs));
}

/* settings packed into one backup register */
static uint32_t pack(const Settings *s)
{
  return 0xA5000000u | (uint32_t)s->mode | ((uint32_t)s->level << 4) | ((uint32_t)s->theme << 8) |
         ((uint32_t)s->feedback << 12) | ((uint32_t)s->control << 16);
}

static int unpack(uint32_t v, Settings *s)
{
  if ((v & 0xFF000000u) != 0xA5000000u)
  {
    return 0;
  }
  s->mode = v & 0xFu;
  s->level = (v >> 4) & 0xFu;
  s->theme = (v >> 8) & 0xFu;
  s->feedback = (v >> 12) & 0xFu;
  s->control = (v >> 16) & 0xFu;
  return 1;
}

void storage_bkp_settings_write(const Settings *s)
{
  power_bkp_write(BKP_REG_SETTINGS, pack(s));
}

void storage_load(Settings *s, HighScores *hs)
{
  extern uint32_t _sidata, _edata, _sdata;
  uint32_t image_end = (uint32_t)&_sidata + ((uint32_t)&_edata - (uint32_t)&_sdata);
  if (image_end >= STORE_FLASH_ADDR)
  {
    log_printf("[store] ERROR: program overlaps the storage sector!");
  }

  defaults(s, hs);
  const FlashRecord *last = NULL;
  uint32_t i;
  for (i = 0; i < REC_COUNT; i++)
  {
    const FlashRecord *r = REC_AT(i);
    if (r->magic == 0xFFFFFFFFu)
    {
      break;                               /* erased: end of the log */
    }
    if (record_ok(r))
    {
      last = r;
    }
  }
  s_next = i;
  if (last != NULL)
  {
    *s = last->settings;
    *hs = last->scores;
    s_seq = last->seq;
  }
  else if (s_next > 0u)
  {
    /* Sector contains old-format records; force a clean erase on next save */
    s_next = REC_COUNT;
  }
  uint8_t m = s->mode < MODE_COUNT ? s->mode : 0;
  log_printf("[store] flash: %lu records, seq=%lu, best=%lu", (unsigned long)s_next,
             (unsigned long)s_seq, (unsigned long)hs->top[m][0].score);

  /* backup registers hold the newest settings if they survived a reset */
  Settings b = *s;
  if (unpack(power_bkp_read(BKP_REG_SETTINGS), &b))
  {
    *s = b;
  }
}

uint32_t storage_seq(void)
{
  return s_seq;
}

static int flash_write(const StorageMsg *m)
{
  FlashRecord rec;
  memset(&rec, 0, sizeof(rec));
  rec.magic = REC_MAGIC;
  rec.seq = s_seq + 1u;
  rec.settings = m->settings;
  rec.scores = m->scores;
  rec.crc = app_crc32(&rec, offsetof(FlashRecord, crc));

  HAL_FLASH_Unlock();
  __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR |
                         FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);
  if (s_next >= REC_COUNT)
  {
    /* sector full: erase it (only bank 2 is busy, code keeps running from bank 1) */
    FLASH_EraseInitTypeDef er = {0};
    uint32_t bad = 0;
    er.TypeErase = FLASH_TYPEERASE_SECTORS;
    er.Sector = FLASH_SECTOR_23;
    er.NbSectors = 1;
    er.VoltageRange = FLASH_VOLTAGE_RANGE_3;
    uint32_t t0 = osKernelGetTickCount();
    if (HAL_FLASHEx_Erase(&er, &bad) != HAL_OK)
    {
      HAL_FLASH_Lock();
      return 0;
    }
    log_printf("[store] sector 23 erased in %lu ms", (unsigned long)(osKernelGetTickCount() - t0));
    s_next = 0;
  }
  uint32_t addr = STORE_FLASH_ADDR + s_next * sizeof(FlashRecord);
  const uint32_t *w = (const uint32_t *)&rec;
  int ok = 1;
  for (uint32_t k = 0; k < sizeof(rec) / 4u && ok; k++)
  {
    ok = (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr + 4u * k, w[k]) == HAL_OK);
  }
  HAL_FLASH_Lock();
  if (ok && record_ok(REC_AT(s_next)))
  {
    s_next++;
    s_seq = rec.seq;
    return 1;
  }
  s_next++;                                /* skip a damaged slot */
  return 0;
}

void storage_task(void *argument)
{
  (void)argument;
  StorageMsg m;
  for (;;)
  {
    if (osMessageQueueGet(g_storageQueue, &m, NULL, osWaitForever) != osOK)
    {
      continue;
    }
    /* several requests in a row: only the newest one matters */
    while (osMessageQueueGet(g_storageQueue, &m, NULL, 0) == osOK)
    {
    }
    uint32_t t0 = osKernelGetTickCount();
    int ok = flash_write(&m);
    log_printf("[store] save #%lu %s (%lu ms, slot %lu/%lu)", (unsigned long)s_seq, ok ? "ok" : "FAILED",
               (unsigned long)(osKernelGetTickCount() - t0), (unsigned long)s_next, (unsigned long)REC_COUNT);
  }
}
