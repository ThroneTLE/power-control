#include "pid_settings.h"

#include "stm32h7xx_hal.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#define PID_SETTINGS_FLASH_START  0x080E0000UL
#define PID_SETTINGS_FLASH_END    0x08100000UL
#define PID_SETTINGS_RECORD_MAGIC 0x50494431UL
#define PID_SETTINGS_VERSION      1U

typedef struct
{
  uint32_t magic;
  uint16_t version;
  uint16_t size;
  uint32_t sequence;
  pid_settings_t settings;
  uint32_t reserved;
  uint32_t crc32;
} pid_settings_record_t;

_Static_assert(sizeof(pid_settings_record_t) == 32U, "PID settings record must fill one flash word");

static uint32_t pid_settings_crc32(const void *data, size_t length);
static bool pid_settings_record_is_erased(const pid_settings_record_t *record);
static bool pid_settings_record_is_valid(const pid_settings_record_t *record);
static bool pid_settings_sequence_is_newer(uint32_t candidate, uint32_t current);
static bool pid_settings_erase_sector(void);

void pid_settings_set_defaults(pid_settings_t *settings)
{
  if (settings == NULL)
  {
    return;
  }

  settings->kp = PID_SETTINGS_DEFAULT_KP;
  settings->ki = PID_SETTINGS_DEFAULT_KI;
  settings->kd = PID_SETTINGS_DEFAULT_KD;
}

bool pid_settings_is_valid(const pid_settings_t *settings)
{
  if (settings == NULL || !isfinite(settings->kp) || !isfinite(settings->ki) || !isfinite(settings->kd))
  {
    return false;
  }

  return settings->kp >= PID_SETTINGS_KP_MIN && settings->kp <= PID_SETTINGS_KP_MAX &&
         settings->ki >= PID_SETTINGS_KI_MIN && settings->ki <= PID_SETTINGS_KI_MAX &&
         settings->kd >= PID_SETTINGS_KD_MIN && settings->kd <= PID_SETTINGS_KD_MAX;
}

bool pid_settings_load(pid_settings_t *settings, uint32_t *sequence)
{
  const pid_settings_record_t *latest = NULL;

  if (settings == NULL)
  {
    return false;
  }

  for (uint32_t address = PID_SETTINGS_FLASH_START;
       address < PID_SETTINGS_FLASH_END;
       address += sizeof(pid_settings_record_t))
  {
    const pid_settings_record_t *record = (const pid_settings_record_t *)address;

    if (!pid_settings_record_is_valid(record))
    {
      continue;
    }

    if (latest == NULL || pid_settings_sequence_is_newer(record->sequence, latest->sequence))
    {
      latest = record;
    }
  }

  if (latest == NULL)
  {
    return false;
  }

  *settings = latest->settings;
  if (sequence != NULL)
  {
    *sequence = latest->sequence;
  }
  return true;
}

bool pid_settings_save(const pid_settings_t *settings, uint32_t *sequence)
{
  const pid_settings_record_t *latest = NULL;
  uint32_t write_address = PID_SETTINGS_FLASH_END;
  uint32_t next_sequence = 1U;
  HAL_StatusTypeDef status = HAL_ERROR;
  pid_settings_record_t record __attribute__((aligned(32))) = {0};

  if (!pid_settings_is_valid(settings))
  {
    return false;
  }

  for (uint32_t address = PID_SETTINGS_FLASH_START;
       address < PID_SETTINGS_FLASH_END;
       address += sizeof(pid_settings_record_t))
  {
    const pid_settings_record_t *candidate = (const pid_settings_record_t *)address;

    if (pid_settings_record_is_erased(candidate))
    {
      if (write_address == PID_SETTINGS_FLASH_END)
      {
        write_address = address;
      }
      continue;
    }

    if (pid_settings_record_is_valid(candidate) &&
        (latest == NULL || pid_settings_sequence_is_newer(candidate->sequence, latest->sequence)))
    {
      latest = candidate;
    }
  }

  if (latest != NULL)
  {
    next_sequence = latest->sequence + 1U;
  }

  if (HAL_FLASH_Unlock() != HAL_OK)
  {
    return false;
  }

  __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS_BANK1);
  if (write_address == PID_SETTINGS_FLASH_END)
  {
    if (!pid_settings_erase_sector())
    {
      (void)HAL_FLASH_Lock();
      return false;
    }
    SCB_InvalidateDCache_by_Addr((void *)PID_SETTINGS_FLASH_START,
                                 (int32_t)(PID_SETTINGS_FLASH_END - PID_SETTINGS_FLASH_START));
    write_address = PID_SETTINGS_FLASH_START;
  }

  record.magic = PID_SETTINGS_RECORD_MAGIC;
  record.version = PID_SETTINGS_VERSION;
  record.size = (uint16_t)sizeof(record);
  record.sequence = next_sequence;
  record.settings = *settings;
  record.reserved = 0U;
  record.crc32 = pid_settings_crc32(&record, offsetof(pid_settings_record_t, crc32));

  status = HAL_FLASH_Program(FLASH_TYPEPROGRAM_FLASHWORD, write_address, (uint32_t)&record);
  (void)HAL_FLASH_Lock();
  SCB_InvalidateDCache_by_Addr((void *)write_address, (int32_t)sizeof(record));

  if (status != HAL_OK || !pid_settings_record_is_valid((const pid_settings_record_t *)write_address))
  {
    return false;
  }

  if (sequence != NULL)
  {
    *sequence = next_sequence;
  }
  return true;
}

static uint32_t pid_settings_crc32(const void *data, size_t length)
{
  const uint8_t *bytes = (const uint8_t *)data;
  uint32_t crc = 0xFFFFFFFFUL;

  for (size_t i = 0U; i < length; ++i)
  {
    crc ^= bytes[i];
    for (uint32_t bit = 0U; bit < 8U; ++bit)
    {
      crc = (crc >> 1U) ^ ((crc & 1U) != 0U ? 0xEDB88320UL : 0U);
    }
  }

  return ~crc;
}

static bool pid_settings_record_is_erased(const pid_settings_record_t *record)
{
  const uint32_t *words = (const uint32_t *)record;

  for (size_t i = 0U; i < (sizeof(*record) / sizeof(*words)); ++i)
  {
    if (words[i] != 0xFFFFFFFFUL)
    {
      return false;
    }
  }
  return true;
}

static bool pid_settings_record_is_valid(const pid_settings_record_t *record)
{
  if (record == NULL || record->magic != PID_SETTINGS_RECORD_MAGIC ||
      record->version != PID_SETTINGS_VERSION || record->size != sizeof(*record) ||
      !pid_settings_is_valid(&record->settings))
  {
    return false;
  }

  return record->crc32 == pid_settings_crc32(record, offsetof(pid_settings_record_t, crc32));
}

static bool pid_settings_sequence_is_newer(uint32_t candidate, uint32_t current)
{
  return (int32_t)(candidate - current) > 0;
}

static bool pid_settings_erase_sector(void)
{
  FLASH_EraseInitTypeDef erase = {
      .TypeErase = FLASH_TYPEERASE_SECTORS,
      .Banks = FLASH_BANK_1,
      .Sector = FLASH_SECTOR_7,
      .NbSectors = 1U,
      .VoltageRange = FLASH_VOLTAGE_RANGE_3,
  };
  uint32_t sector_error = 0xFFFFFFFFUL;

  return HAL_FLASHEx_Erase(&erase, &sector_error) == HAL_OK && sector_error == 0xFFFFFFFFUL;
}
