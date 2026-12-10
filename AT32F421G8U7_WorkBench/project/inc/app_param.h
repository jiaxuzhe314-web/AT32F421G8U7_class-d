/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_param.h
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

/* define to prevent recursive inclusion -------------------------------------*/
#ifndef __APP_PARAM_H
#define __APP_PARAM_H

#ifdef __cplusplus
extern "C" {
#endif

/* includes ------------------------------------------------------------------*/
#include "at32f421_wk_config.h"

/* private includes ----------------------------------------------------------*/
/* add user code begin private includes */

/* add user code end private includes */

/* exported types ------------------------------------------------------------*/
/* add user code begin exported types */

/* add user code end exported types */

/* exported constants --------------------------------------------------------*/
/* add user code begin exported constants */

/* add user code end exported constants */

/* exported macro ------------------------------------------------------------*/
/* add user code begin exported macro */
/* value slots in the on-flash record. this is a format constant: slot i always
   means the same parameter, so the set of settings can grow or shrink without
   moving a single byte in the page. never change it. */
#define APP_PARAM_SLOTS   16u
/* add user code end exported macro */

/* exported functions ------------------------------------------------------- */
/* read the stored record into the caller's array. returns 1 and overwrites
   values[0 .. min(count, stored)-1] when the record is good, leaving any slots
   the caller knows about but the record does not at their current contents.
   returns 0 and touches nothing when it is not - an erased page, a foreign
   magic, a version this build does not know, a count out of range or a bad crc.
   the caller's defaults then stand. never writes flash.
   call it once, early, before anything pushes values out to hardware. */
uint8_t app_param_load(int16_t *values, uint8_t count);

/* erase the parameter page and write the values back - but only if they differ
   from the last record that was loaded or saved, because an erase wears the
   page and stalls the whole chip.

   main loop only. this blocks for the length of a sector erase and the flash is
   unreadable while it runs, so an interrupt taken in that window cannot even
   fetch its handler. that is the whole reason it is called from the power-down
   path and from nowhere else. */
void app_param_save(void);

/* whether the caller's values differ from the last record that was loaded or
   saved. this is what gates the write, and it is public so the rule can be seen
   working on the serial trace. */
uint8_t app_param_changed(void);

/* add user code begin exported functions */

/* add user code end exported functions */

#ifdef __cplusplus
}
#endif

#endif
