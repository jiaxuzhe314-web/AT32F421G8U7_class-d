/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_amp.h
  * @brief    the tas5825m amplifier on i2c2: volume, mute, and the five tone
  *           presets the mix menu offers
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
#ifndef __APP_AMP_H
#define __APP_AMP_H

#ifdef __cplusplus
extern "C" {
#endif

/* includes ------------------------------------------------------------------*/
#include "at32f421_wk_config.h"

/* exported constants --------------------------------------------------------*/
/* add user code begin exported constants */

/* the five tone presets, in the order app_mix_pages[] lists them. the index is
   the page's position within its book and is what app_backend_set_mix() is
   handed, so these must stay in step with that table. */
#define APP_AMP_PRESET_FLAT      0   /* mo ren          : flat        */
#define APP_AMP_PRESET_BASS_2    1   /* di yin 2        : bass up, top down */
#define APP_AMP_PRESET_BASS_1    2   /* di yin 1        : bass up only      */
#define APP_AMP_PRESET_TREBLE_1  3   /* gao yin 1       : top up only       */
#define APP_AMP_PRESET_TREBLE_2  4   /* gao yin 2       : top up, bass down */
#define APP_AMP_PRESET_COUNT     5

/* the shelf gains, in db, one pair per preset. these are the numbers to turn
   after listening on the bench - everything else about a preset is fixed.

   the treble ceiling is low on purpose. a high shelf lifts the hiss that the
   bluetooth decoder leaves behind along with the music - +6db is already a
   doubling of it, and the reference firmware this was ported from put its own
   ceiling here for that reason. bass is not the same problem: there is nothing
   below 600hz but what was recorded there, so it can go further. */
#define APP_AMP_BASS_1_DB        6   /* bass boost 1     */
#define APP_AMP_BASS_2_DB        9   /* bass boost 2     */
#define APP_AMP_TREBLE_1_DB      3   /* treble boost 1   */
#define APP_AMP_TREBLE_2_DB      6   /* treble boost 2   */
/* how much the paired preset takes off the other end. both "2" presets are
   the strong one of their pair and lean the whole balance, not just their own
   half of it. */
#define APP_AMP_CUT_DB          -3

/* the volume range the ui's 0..100 is mapped across, linear in db - which is
   the only scale a volume control makes sense on, because a linear-in-percent
   one spends most of its travel in the top few db and none of it where the ear
   actually notices.

   THE FLOOR IS THE GAIN AT 0 PERCENT, AND IT IS A FEEL DECISION. at -60db the
   bottom third of the knob is below what this speaker can be heard for, so
   turning it up from there looks broken; -40db is quiet rather than silent - a
   room with the music off in it - and every detent of the travel does something.
   the chip's own mute is 0xff and is not what this is: see AMP_VOL_REG_* in
   app_amp.c. raise it further (-35, -30) if the quiet end is still too quiet to
   find; the register maths in amp_db_to_reg() absorbs it without change.

   BOTH OF THESE ARE HEADROOM DECISIONS, NOT CHIP LIMITS. the part itself goes
   to +24db, and that is where the top of the range sits - but +24db with the
   bass preset's +9db stacked on top will clip in the digital domain before it
   ever reaches the speaker. if the unit distorts at high volume, THIS is the
   number to bring down, not the music. */
#define APP_AMP_VOL_MIN_DB      (-24)
#define APP_AMP_VOL_MAX_DB      (24)

/* add user code end exported constants */

/* exported macro ------------------------------------------------------------*/
/* add user code begin exported macro */

/* add user code end exported macro */

/* exported functions ------------------------------------------------------- */
/* bring the amplifier up: raise its enable, check it answers on i2c2, run its
   register sequence, and leave it playing.

   THIS MUST RUN AFTER wk_gpio_config(). the enable is pb3, which that function
   configures as an output and leaves low - see the note in app_amp.c for why
   nothing has ever answered on this bus before now.

   it blocks for a few tens of milliseconds: a soft reset has to be waited out
   before the chip takes commands again. */
void app_amp_init(void);

/* one millisecond. hangs off the tmr16 handler beside the key scan, the encoder
   and the battery clock - the same shape as those, for the same reason: the
   tone presets cannot always be written when they are asked for, and something
   has to remember to come back. */
void app_amp_tick_1ms(void);

/* retry whatever could not be written yet, and watch the source for a rate
   change. call from the main loop.

   this is not an idle call. a preset that could not be applied - because the
   chip has no audio clock until something is actually playing - is retried
   from here, and that is the difference between "the setting the unit was left
   in" and "the setting the unit was left in, once you press play". */
void app_amp_poll(void);

/* the amplifier's gain, 0..100, as the menu and the playing screen both mean
   it. maps onto APP_AMP_VOL_MIN_DB .. APP_AMP_VOL_MAX_DB and is written to
   both channels.

   safe before app_amp_init() has run: the request is kept and delivered if the
   chip turns up. */
void app_amp_set_volume(int16_t percent);

/* one of the five tone presets, by its index in app_mix_pages[]. */
void app_amp_set_preset(int16_t index);

/* silence the amplifier without forgetting the gain, which is not the same
   thing as turning the volume down to nothing - see app_backend.h. */
void app_amp_mute(uint8_t on);

/* 1 once the chip has answered on i2c2. before that nothing here has reached
   it, only been remembered. */
uint8_t app_amp_ready(void);

/* how many i2c transfers have failed since boot. zero on a healthy board, and
   the first thing to look at when it is not. */
uint16_t app_amp_errors(void);

/* add user code begin exported functions */

/* add user code end exported functions */

#ifdef __cplusplus
}
#endif

#endif
