#include <stddef.h>
#include "app_param.h"
#include <string.h>

/* 两页交替使用。新页校验成功前不擦旧页。 */
#define PAGE_A 0x0800F800UL
#define PAGE_B 0x0800FC00UL
#define FORMAT 0x464D0101UL

typedef struct {
  uint32_t format, sequence;
  Settings data;
  uint32_t crc;
} Record;

static uint32_t Checksum(const Record *record)
{
  const uint8_t *bytes = (const uint8_t *)record;
  uint32_t crc = 0xFFFFFFFFUL;
  unsigned i, bit;

  for (i = 0; i < offsetof(Record, crc); ++i) {
    crc ^= bytes[i];
    for (bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ ((crc & 1U) ? 0xEDB88320UL : 0U);
  }
  return ~crc;
}

static int InRange(const Settings *s)
{
  return s->zero > -8388608.0f && s->zero < 8388607.0f &&
         ((s->scale >= 1.0f && s->scale < 168000.0f) ||
          (s->scale <= -1.0f && s->scale > -168000.0f)) &&
         s->target >= 50 && s->target <= 300 &&
         s->lead_mg >= 0 && s->lead_mg <= 3000 &&
         s->fast >= 60 && s->fast <= 100 &&
         s->slow >= 30 && s->slow <= s->fast &&
         s->reverse_ms <= 300;
}

static int Valid(const Record *r)
{
  return r->format == FORMAT && r->crc == Checksum(r) && InRange(&r->data);
}

static const Record *Latest(void)
{
  const Record *a = (const Record *)PAGE_A;
  const Record *b = (const Record *)PAGE_B;

  if (!Valid(a)) return Valid(b) ? b : NULL;
  if (!Valid(b)) return a;
  return (int32_t)(b->sequence - a->sequence) > 0 ? b : a;
}

uint8_t Param_Load(Settings *value)
{
  const Record *r = Latest();
  if (!r) return 0;
  *value = r->data;
  return 1;
}

uint8_t Param_Save(const Settings *value)
{
  const Record *old = Latest();
  uint32_t address = (old == (const Record *)PAGE_A) ? PAGE_B : PAGE_A;
  Record next;
  FLASH_EraseInitTypeDef erase = {0};
  uint32_t error, word, i;
  HAL_StatusTypeDef status;

  if (!InRange(value)) return 0;
  next.format = FORMAT;
  next.sequence = old ? old->sequence + 1U : 1U;
  next.data = *value;
  next.crc = Checksum(&next);
  erase.TypeErase = FLASH_TYPEERASE_PAGES;
  erase.PageAddress = address;
  erase.NbPages = 1;
  if (HAL_FLASH_Unlock() != HAL_OK) return 0;
  status = HAL_FLASHEx_Erase(&erase, &error);
  /* 校验字放在末尾，断电留下的半页不能作为有效配置加载。 */
  for (i = 0; status == HAL_OK && i < sizeof(next); i += 4) {
    memcpy(&word, (const uint8_t *)&next + i, 4);
    status = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, address + i, word);
  }
  HAL_FLASH_Lock();
  return status == HAL_OK && Valid((const Record *)address) &&
         memcmp(&next, (const void *)address, sizeof(next)) == 0;
}
