/* add user code begin Header */
/**
  **************************************************************************
  * @file     wk_ertc.c
  * @brief    work bench config program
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
#include "wk_ertc.h"

/* add user code begin 0 */

/* add user code end 0 */

/**
  * @brief  init ertc function.
  * @param  none
  * @retval none
  */
void wk_ertc_init(void)
{
  /* add user code begin ertc_init 0 */

  /* add user code end ertc_init 0 */

  /* add user code begin ertc_init 1 */

  /* add user code end ertc_init 1 */

  pwc_battery_powered_domain_access(TRUE);

  crm_ertc_clock_select(CRM_ERTC_CLOCK_HEXT_DIV);
  crm_ertc_clock_enable(TRUE);
  ertc_reset();
  ertc_wait_update();
  /* ertc clock = hext / 128 = 8mhz / 128 = 62500hz
     (124 + 1) * (499 + 1) = 62500 -> 1hz */
  ertc_divider_set(124, 499);
  ertc_hour_mode_set(ERTC_HOUR_MODE_24);

  ertc_time_set(0, 0, 0, ERTC_24H);

  ertc_date_set(0, 1, 1, 1);

  /* add user code begin ertc_init 2 */
  /* BRING-UP ONLY - a progress marker, delete when the board is stable. the
     ertc setup here waits on a clock source, which is a fine place to stop
     dead if that clock never comes. */
  printf("[boot] spi, i2c and ertc up\r\n");
  /* add user code end ertc_init 2 */
}

/* add user code begin 1 */

/* add user code end 1 */
