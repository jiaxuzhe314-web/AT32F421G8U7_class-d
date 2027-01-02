/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_param.c
  * @brief    the settings that outlive a power cycle, kept in the top flash page
  **************************************************************************
  * Copyright (c) 2025, Artery Technology, All rights reserved.
  *
  * The software Board Support Package (BSP) that is made available to
  * download from Artery official website is the copyrighted work of Artery.
  * Artery authorizes customers to use, copy, and distribute the BSP
  * software and its related documentation for the purpose of design and
  * development in conjunction with Artery microcontrollers. Use of the
  * software is governed by this copyright notice and the following disclaimer.
  *
  * THIS SOFTWARE IS PROVIDED ON "AS IS" BASIS WITHOUT WARRANTIES,
  * GUARANTEES OR REPRESENTATIONS OF ANY KIND. ARTERY EXPRESSLY DISCLAIMS,
  * TO THE FULLEST EXTENT PERMITTED BY LAW, ALL EXPRESS, IMPLIED OR
  * STATUTORY OR OTHER WARRANTIES, GUARANTEES OR REPRESENTATIONS,
  * INCLUDING BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY,
  * FITNESS FOR A PARTICULAR PURPOSE, OR NON-INFRINGEMENT.
  *
  **************************************************************************
  */
/* add user code end Header */

/* Includes ------------------------------------------------------------------*/
#include "app_param.h"

/* add user code begin 0 */
/* the settings live in the top page of the 64k part, 0x0800FC00, which is the
   last of the 1k sectors.

   THIS DEPENDS ON THE LINKER BEING TOLD TO STOP LOWER. the keil target
   currently declares IROM1 as 0x08000000 + 0x10000, i.e. the whole flash, so
   page 63 is inside the linker's region even though nothing is placed there
   yet - the image ends around 0x08003400. set IROM1 to 0xFC00 in
   options -> target -> read/only memory areas and the page falls outside the
   region for good: code can then never be placed there, growth past 0xFC00
   becomes a link error instead of a save erasing live code, and the debugger's
   "erase sectors" download stops touching our record.

   the write only ever happens at power-down, and here is why it has to:

     - a sector erase blocks until it finishes, and while it runs the flash is
       unreadable, so instruction fetch stalls. nothing executes - not this
       code, not any interrupt handler - for something on the order of ten to
       forty milliseconds. the 1ms tick collapses into one, so ms_tick loses
       time. harmless while shutting down, ruinous mid-run.
     - the only way to reach a shutdown is to hold the key for the shutdown
       hold (RUN_SHUTDOWN_MS in app_input.h), and the key is what holds the
       power rail up. so between the shutdown firing and the user letting go,
       the rail is still there and the main loop still gets to run - which is
       exactly the window this save uses. */
/* add user code end 0 */

/* private typedef -----------------------------------------------------------*/
/* add user code begin private typedef */

/* add user code end private typedef */

/* private define ------------------------------------------------------------*/
/* add user code begin private define */
#define APP_PARAM_ADDR     0x0800FC00u          /* page 63 base, 1k */
#define APP_PARAM_MAGIC    0x5041524Du          /* 'PARM' */
#define APP_PARAM_VERSION  1u
/* magic + version/count + one word per slot + crc */
#define APP_PARAM_WORDS    (2u + APP_PARAM_SLOTS + 1u)
/* add user code end private define */

/* private macro -------------------------------------------------------------*/
/* add user code begin private macro */

/* add user code end private macro */

/* private variables ---------------------------------------------------------*/
/* add user code begin private variables */

/* the caller's array, captured by load. save() takes no arguments because of
   it: the ui hands its values over once and the power-down hook stays trivial. */
static int16_t *s_values;
static uint8_t  s_count;

/* what was last in the caller's array when a record was loaded or written. the
   write is gated on this, so powering off without having touched anything costs
   no erase. */
static int16_t  s_saved[APP_PARAM_SLOTS];

/* add user code end private variables */

/* private function prototypes -----------------------------------------------*/
/* add user code begin function prototypes */
static uint16_t app_param_crc(const uint32_t *words, uint8_t count);
static void app_param_build(uint32_t *rec, const int16_t *values, uint8_t count);
static void app_param_snapshot(void);
/* add user code end function prototypes */

/* private user code ---------------------------------------------------------*/
/* add user code begin 1 */

/**
  * @brief  crc-16/ccitt-false over a run of words
  * @param  words: the words to feed in
  * @param  count: how many of them
  * @retval the crc
  * @note   polynomial 0x1021, init 0xffff, no reflection, no final xor. the
  *         bytes go in most significant first, so the value does not depend on
  *         how this compiler happens to lay a word out in memory.
  */
static uint16_t app_param_crc(const uint32_t *words, uint8_t count)
{
  uint16_t crc = 0xFFFFu;
  uint32_t v;
  uint8_t k;
  uint8_t i;

  while(count != 0u)
  {
    count--;
    v = *words;
    words++;

    for(k = 0u; k < 4u; k++)
    {
      crc = (uint16_t)(crc ^ (uint16_t)(((v >> 24) & 0xFFu) << 8));
      v <<= 8;

      for(i = 0u; i < 8u; i++)
      {
        if((crc & 0x8000u) != 0u) crc = (uint16_t)((uint16_t)(crc << 1) ^ 0x1021u);
        else                      crc = (uint16_t)(crc << 1);
      }
    }
  }

  return crc;
}

/**
  * @brief  serialise the values into the word image that goes to flash
  * @param  rec: the destination, APP_PARAM_WORDS words
  * @param  values: the caller's values
  * @param  count: how many of them are real
  * @retval none
  * @note   field by field on purpose. a c struct must never be memcpy'd onto
  *         flash: ac5 inserts padding between members of different widths and
  *         that padding is not something the source controls, so two builds
  *         could write different bytes.
  */
static void app_param_build(uint32_t *rec, const int16_t *values, uint8_t count)
{
  uint8_t i;

  for(i = 0u; i < (uint8_t)APP_PARAM_SLOTS; i++)
  {
    /* spare slots go out as zero and are ignored on the way back. only count
       says how many leading slots mean anything, which is what keeps the layout
       still when the set of settings changes. */
    if(i < count) rec[2u + i] = (uint32_t)((uint16_t)values[i]);
    else          rec[2u + i] = 0u;
  }

  rec[0] = APP_PARAM_MAGIC;
  rec[1] = ((uint32_t)APP_PARAM_VERSION << 16) | (uint32_t)count;
  rec[APP_PARAM_WORDS - 1u] = (uint32_t)app_param_crc(rec, (uint8_t)(APP_PARAM_WORDS - 1u));
}

/**
  * @brief  remember the caller's values as the new baseline
  * @param  none
  * @retval none
  */
static void app_param_snapshot(void)
{
  uint8_t i;

  if(s_values == NULL) return;

  for(i = 0u; i < s_count; i++) s_saved[i] = s_values[i];
}

/* add user code end 1 */

/**
  * @brief  read the stored settings back
  * @param  values: the caller's array, written only when the record is good
  * @param  count: how many values the caller knows about
  * @retval 1 when a good record was read, 0 otherwise
  */
uint8_t app_param_load(int16_t *values, uint8_t count)
{
  /* add user code begin app_param_load 0 */

  /* add user code end app_param_load 0 */

  uint32_t rec[APP_PARAM_WORDS];
  uint8_t  i;
  uint8_t  stored;
  uint8_t  valid = 0u;
  const char *why = "bad-count";

  s_values = values;
  s_count  = count;

  if((values == NULL) || (count == 0u) || (count > (uint8_t)APP_PARAM_SLOTS))
  {
    /* drop the capture as well, or changed() and save() would later walk an
       array with a count nothing vouched for */
    s_values = NULL;
    s_count  = 0u;
    printf("[param] load %s\n", why);
    return 0u;
  }

  why = "erased";

  for(i = 0u; i < (uint8_t)APP_PARAM_WORDS; i++)
  {
    rec[i] = *((const uint32_t *)(APP_PARAM_ADDR + ((uint32_t)i * 4u)));
  }

  if(rec[0] != APP_PARAM_MAGIC)
  {
    /* a blank page reads all ones, and that is the expected state after the
       first flash of a new board */
    why = (rec[0] == 0xFFFFFFFFu) ? "erased" : "magic";
  }
  else if(((rec[1] >> 16) & 0xFFFFu) != APP_PARAM_VERSION)
  {
    why = "version";
  }
  else
  {
    stored = (uint8_t)(rec[1] & 0xFFFFu);

    if((stored == 0u) || (stored > (uint8_t)APP_PARAM_SLOTS))
    {
      why = "count";
    }
    else if((uint16_t)(rec[APP_PARAM_WORDS - 1u] & 0xFFFFu) !=
            app_param_crc(rec, (uint8_t)(APP_PARAM_WORDS - 1u)))
    {
      why = "crc";
    }
    else
    {
      /* A good record. Slots the caller asks about but the record does not
         carry keep the caller's own value - that is how a build that knows
         more settings than the one that wrote the record still gets its
         defaults for the newcomers. */
      for(i = 0u; (i < count) && (i < stored); i++)
      {
        values[i] = (int16_t)(rec[2u + i] & 0xFFFFu);
      }
      valid = 1u;
      why = "ok";
    }
  }

  /* the baseline mirrors what ram holds now, whether or not the record was any
     good. after a bad read the defaults are the baseline, so powering off
     without touching anything still skips the erase. */
  app_param_snapshot();

  printf("[param] load %s count=%u\n", why, (unsigned int)count);

  /* add user code begin app_param_load 1 */

  /* add user code end app_param_load 1 */

  return valid;
}

/**
  * @brief  whether the values differ from the last record loaded or written
  * @param  none
  * @retval 1 when there is something to write, 0 when there is not
  */
uint8_t app_param_changed(void)
{
  uint8_t i;

  if(s_values == NULL) return 0u;

  for(i = 0u; i < s_count; i++)
  {
    if(s_values[i] != s_saved[i]) return 1u;
  }

  return 0u;
}

/**
  * @brief  erase the parameter page and write the values back
  * @param  none
  * @retval none
  * @note   main loop only, and expect the chip to disappear for a few tens of
  *         milliseconds while it runs.
  */
void app_param_save(void)
{
  /* add user code begin app_param_save 0 */

  /* add user code end app_param_save 0 */

  uint32_t rec[APP_PARAM_WORDS];
  flash_status_type st;
  uint8_t i;
  uint8_t ok = 1u;

  if(s_values == NULL) return;      /* load was never called: nothing to write */

  if(app_param_changed() == 0u)
  {
    printf("[param] no change, skip\n");
    return;
  }

  /* build the whole image in ram first. once the erase starts the page is
     unreadable and the cpu stalls, so there is nothing left to prepare after
     this point. */
  app_param_build(rec, s_values, s_count);

  flash_unlock();

  /* clear the sticky error flags before starting. flash_operation_wait_for()
     reports prgmerr/epperr ahead of done, so a flag left set by any earlier
     failed attempt would make every later wait look like a failure too. */
  flash_flag_clear(FLASH_PRGMERR_FLAG | FLASH_EPPERR_FLAG);

  printf("[param] erase @ %08x\n", (unsigned int)APP_PARAM_ADDR);

  st = flash_sector_erase(APP_PARAM_ADDR);
  if(st != FLASH_OPERATE_DONE)
  {
    /* no retry. a retry would freeze the chip again for another full erase
       timeout while the rail may already be on its way down. the old record
       survives if the erase never started, and the crc rejects anything torn. */
    flash_flag_clear(FLASH_PRGMERR_FLAG | FLASH_EPPERR_FLAG);
    flash_lock();
    printf("[param] erase failed %d\n", (int)st);
    return;
  }

  for(i = 0u; i < (uint8_t)APP_PARAM_WORDS; i++)
  {
    st = flash_word_program(APP_PARAM_ADDR + ((uint32_t)i * 4u), rec[i]);
    if(st != FLASH_OPERATE_DONE)
    {
      flash_flag_clear(FLASH_PRGMERR_FLAG | FLASH_EPPERR_FLAG);
      printf("[param] program failed at word %u: %d\n", (unsigned int)i, (int)st);
      ok = 0u;
      break;
    }
  }

  flash_lock();

  if(ok != 0u)
  {
    /* only now is the new record the baseline, so a failed write is retried by
       the next power-down rather than being forgotten */
    app_param_snapshot();
    printf("[param] saved %u words\n", (unsigned int)APP_PARAM_WORDS);
  }

  /* add user code begin app_param_save 1 */

  /* add user code end app_param_save 1 */
}

/* add user code begin 2 */

/* add user code end 2 */
