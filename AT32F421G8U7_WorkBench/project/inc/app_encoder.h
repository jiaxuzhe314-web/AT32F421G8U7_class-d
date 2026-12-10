/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_encoder.h
  * @brief    rotary encoder (ec11) input handling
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
#ifndef __APP_ENCODER_H
#define __APP_ENCODER_H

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
/* quarter-state transitions per detent, i.e. 4 * ppr / dpr.
   4 = a full quadrature cycle per detent (ec11 style) - what this board's part
   does, 2 = half cycle per detent, 1 = one detent per state */
#define ENC_TRANS_PER_DETENT   4
/* add user code end exported macro */

/* exported functions ------------------------------------------------------- */
void app_encoder_init(void);
void app_encoder_tick_1ms(void);
void app_encoder_poll(void);

/* gate the detent output while the unit is not in run mode. the decode keeps
   running either way, so a turn made while powered down cannot surface as a
   detent the moment run mode starts. */
void app_encoder_enable(void);
void app_encoder_disable(void);

/* override this in the ui layer.
   called once per detent from app_encoder_poll(), which runs in the main loop
   and not in the timer isr, so it is free to use dma, spi and blocking waits.
   delta is always +1 or -1 - never 0, never a magnitude. */
void app_encoder_step(int8_t delta);

/* add user code begin exported functions */

/* add user code end exported functions */

#ifdef __cplusplus
}
#endif

#endif
