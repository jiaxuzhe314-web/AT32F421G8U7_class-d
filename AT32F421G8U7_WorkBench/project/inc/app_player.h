/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_player.h
  * @brief    the now-playing layer: what is playing, and what the key does in it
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
  * TO THE FULLEST EXTENT PERMITTED BY LAW, ALL EXPRESS, IMPLIED,
  * STATUTORY OR OTHER WARRANTIES, GUARANTEES OR REPRESENTATIONS,
  * INCLUDING BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY,
  * FITNESS FOR A PARTICULAR PURPOSE, OR NON-INFRINGEMENT.
  *
  **************************************************************************
  */
/* add user code end Header */

/* define to prevent recursive inclusion -------------------------------------*/
#ifndef __APP_PLAYER_H
#define __APP_PLAYER_H

#ifdef __cplusplus
extern "C" {
#endif

/* includes ------------------------------------------------------------------*/
#include "at32f421_wk_config.h"

/* exported functions ------------------------------------------------------- */
/* put the layer into its starting state. the unit comes up playing, so there
   is nothing to send to anyone here - and nothing that could be sent anyway
   before the module has finished coming up. */
void app_player_init(void);

/* the four gestures, as the ui layer hands them over. the ui owns which layer
   is showing; this module only ever knows what the gestures mean inside it,
   which is why there is no "enter" and "leave" here. */
void app_player_short_press(void);
void app_player_double_click(void);
void app_player_encoder(int8_t delta);

/* one millisecond, called from the timer handler beside the other tick hooks.
   the interrupt does nothing but advance the frame clock. */
void app_player_tick_1ms(void);

/* pull the next frame forward instead of waiting for its slot. a gesture or a
   layer switch calls this; the paint itself still happens in app_player_poll(),
   on the main loop, never in the callback. */
void app_player_refresh(void);

/* run one frame every 20 ms - 50 frames a second - whether or not anything asked
  for it. call from the main loop. the display compares each band before it
  draws, so a quiet slot costs no bus traffic, and a lyric or a bluetooth status
  change is picked up within one frame.

   the first frame after boot is not gated. */
void app_player_poll(void);

#ifdef __cplusplus
}
#endif

#endif
