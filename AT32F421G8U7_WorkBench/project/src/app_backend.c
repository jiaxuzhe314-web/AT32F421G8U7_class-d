/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_backend.c
  * @brief    where the ui settings land: i2c devices, a serial link and the
  *           backlight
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
#include "app_backend.h"
#include "app_bt.h"
#include "app_amp.h"

/* add user code begin 0 */
/* NOTHING HERE IS A STUB ANY MORE. both far ends have been identified, and
   every function below is a single forward to whichever driver owns the wire
   it travels on:

     usart2, an ans-bt301m    app_bt.c   - the input mode, the module's volume,
                                         and the transport controls
     i2c2, a tas5825m         app_amp.c  - the amplifier's gain, the five tone
                                         presets, and its mute

   this file stayed the right place for the seam even after it stopped being
   mostly empty. the ui asks for a setting and does not learn which device is
   behind it, which is what kept the split worth having - the bluetooth driver
   landed without touching the menu, and so did this one.

   note which way round the serial port is used. usart2 tx carries commands out
   and is polled from app_bt.c; usart2 rx carries the module's answers and its
   lyric blocks, and it is a dma ring that app_bt.c reads from the main loop.
   one port, two directions, two unrelated jobs, and now one owner.

   EVERY CALL BELOW IS SAFE BEFORE ITS DEVICE HAS COME UP, and two of them are
   made that way: app_ui_init() pushes the stored settings out within
   milliseconds of boot, which is a second and a half before the bluetooth
   module will hear anything and well before the amplifier has an audio clock
   for its tone presets. both drivers remember what they were asked for and
   deliver it later. see the notes at the top of app_bt.c and app_amp.c. */
/* add user code end 0 */

/* private typedef -----------------------------------------------------------*/
/* add user code begin private typedef */

/* add user code end private typedef */

/* private define ------------------------------------------------------------*/
/* add user code begin private define */
/* matches tmr_base_init(TMR1, 999, 119) in wk_tmr1_init(): the counter runs
   0..999, so this is one full period and the compare has to stay below it. */
#define BACKLIGHT_PERIOD           999
/* (999 + 1) / 100, i.e. ten counts per percent */
#define BACKLIGHT_DUTY_PER_PERCENT 10
/* add user code end private define */

/* private macro -------------------------------------------------------------*/
/* add user code begin private macro */

/* add user code end private macro */

/* private variables ---------------------------------------------------------*/
/* add user code begin private variables */

/* the brightness last pushed, so the panel can come back to the right level
   after a power down that never turned into a real reset. this is the only
   piece of state in an otherwise stateless file. */
static int16_t backlight_level;

/* amplifier mute is asked for by two sources: the player (pause, a call) and
   the undervoltage protection. the wire only ever carries their OR, so one
   can never clear what the other is holding. */
static uint8_t amp_mute_user;
static uint8_t amp_mute_battery;

/* add user code end private variables */

/* private function prototypes --------------------------------------------*/
/* add user code begin function prototypes */
static void app_backend_amp_mute_apply(void);
/* add user code end function prototypes */

/* private user code ---------------------------------------------------------*/
/* add user code begin 1 */

/* push the resolved mute state at the amplifier. app_amp_mute() compares
   against what it last wrote, so an unchanged request costs nothing. */
static void app_backend_amp_mute_apply(void)
{
  app_amp_mute(((amp_mute_user != 0u) || (amp_mute_battery != 0u)) ? 1u : 0u);
}

/* add user code end 1 */

/**
  * @brief  set the bluetooth module's output volume
  * @param  value: 0..APP_BT_VOL_MAX, the module's own scale
  * @retval none
  * @note   the module's scale, not a percentage. AT+SPKVOL= takes an absolute
  *         level and the module ships at 8, so a 0..100 dial would only ever
  *         be a number the user cannot check against anything - see the note
  *         on APP_BT_VOL_MAX in app_bt.h.
  */
void app_backend_set_bt_volume(int16_t value)
{
  if(value < 0 || value > APP_BT_VOL_MAX) return;

  app_bt_set_volume(value);
}

/**
  * @brief  set the amplifier volume
  * @param  value: 0..100
  * @retval none
  * @note   a percentage on the glass and a gain in db on the wire; the mapping
  *         between them lives in app_amp.c, along with the headroom decisions
  *         behind it. this one is the volume the playing screen's knob drives,
  *         so unlike every other setting here it is called on every detent.
  */
void app_backend_set_amp_volume(int16_t value)
{
  if(value < 0 || value > 100) return;

  app_amp_set_volume(value);
}

/**
  * @brief  set the bluetooth module's own EQ curve
  * @param  value: 0..APP_BT_EQ_COUNT-1, the module's AT+EQ scale
  * @retval none
  * @note   the other half of the EQ book. this one goes out on usart2 and acts
  *         on the module's decoder, while app_backend_set_mix() writes the
  *         amplifier's dsp - two equalisers on two different chips, which is
  *         exactly why the menu now presents them as siblings.
  */
void app_backend_set_bt_eq(int16_t value)
{
  if(value < 0 || value >= (int16_t)APP_BT_EQ_COUNT) return;

  app_bt_set_eq((uint8_t)value);
}

/**
  * @brief  set the mix mode
  * @param  value: index into the mix list held in app_ui.c
  * @retval none
  * @note   "mix" is the menu's word for what the amplifier would call a tone
  *         preset, and the five rows are five pairs of shelf gains it writes
  *         into its own dsp. the index is the page's position within the book,
  *         so the upper bound has to track app_mix_pages[] - and the order of
  *         that table is the order of the gain table in app_amp.c, which is
  *         why neither of them is allowed to be sorted.
  */
void app_backend_set_mix(int16_t value)
{
  if(value < 0 || value > 4) return;

  app_amp_set_preset(value);
}

/**
  * @brief  select the input the unit listens to
  * @param  value: 0 bluetooth, 1 aux
  * @retval none
  * @note   only the two sources a user can choose are here. usb and sd are
  *         selected by the module on insertion and reported back through
  *         +MODE; nothing in the ui asks for them.
  *
  *         this is also called once from app_ui_init(), to put the unit back
  *         into the mode it was left in - which is half a second before the
  *         module can hear it. the driver holds the request and sends it when
  *         the module answers.
  */
void app_backend_set_mode(int16_t value)
{
  if(value < 0 || value > 1) return;

  app_bt_set_mode((uint8_t)value);
}

/**
  * @brief  set the panel brightness
  * @param  value: 0..100
  * @retval none
  * @note   the one real backend: it writes the tmr1 channel 1 compare, which
  *         is the backlight pwm on LCD_BLK.
  */
void app_backend_set_backlight(int16_t value)
{
  uint32_t duty;

  /* clamp before the conversion to unsigned, or a negative value would wrap
     into an enormous compare value */
  if(value < 0) value = 0;
  if(value > 100) value = 100;

  duty = (uint32_t)value * (uint32_t)BACKLIGHT_DUTY_PER_PERCENT;

  /* 100 percent would land on 1000, one past the period. stopping at 999 keeps
     the output at essentially full brightness while leaving a compare event to
     fire, which is what the pwm mode needs. */
  if(duty > BACKLIGHT_PERIOD) duty = BACKLIGHT_PERIOD;

  /* remember it before applying, so a later restore knows what to come back to */
  backlight_level = value;

  tmr_channel_value_set(TMR1, TMR_SELECT_CHANNEL_1, duty);
}

/**
  * @brief  put the backlight out without forgetting the brightness
  * @param  none
  * @retval none
  * @note   a single register write, so it is safe from the 1ms isr. called when
  *         power is on its way down.
  */
void app_backend_backlight_off(void)
{
  tmr_channel_value_set(TMR1, TMR_SELECT_CHANNEL_1, 0);
}

/**
  * @brief  light the backlight back up at the remembered brightness
  * @param  none
  * @retval none
  * @note   also isr safe. this is what covers a power down whose rail never
  *         collapsed: there was no reset, so app_ui_init() did not run again
  *         and nothing else would have put the panel back.
  */
void app_backend_backlight_restore(void)
{
  app_backend_set_backlight(backlight_level);
}

/* add user code begin 2 */

/* the transport controls.

   five of the six are one command out of usart2 tx, and all five go through
   app_bt.c. the sixth - the mute - is not, and it is the odd one out on
   purpose: it acts on the amplifier, over i2c2. two devices, two wires, and
   the caller above none the wiser.

   none of the five is queued. a play pressed before the module was listening
   is dropped rather than replayed, because a transport command that arrives
   two seconds late is not the command that was asked for - unlike the volume
   and the mode, which are settings and are held. */

/**
  * @brief  resume playback on the bluetooth module
  * @param  none
  * @retval none
  * @note   paired with app_backend_bt_pause() by the now-playing screen, which
  *         fires both it and the amplifier's unmute on one press.
  */
void app_backend_bt_play(void)
{
  app_bt_play();
}

/**
  * @brief  pause playback on the bluetooth module
  * @param  none
  * @retval none
  * @note   the module is only told to stop; the unit is actually silenced by
  *         app_backend_amp_mute(), because a module that keeps decoding into a
  *         muted amplifier is quieter than a race between the two.
  */
void app_backend_bt_pause(void)
{
  app_bt_pause();
}

/**
  * @brief  skip to the next track
  * @param  none
  * @retval none
  * @note   fired once per detent of the encoder while the now-playing screen is
  *         in its track mode, so a fast spin is several commands back to back.
  *         the module copes; if it ever does not, the pacing belongs in
  *         app_bt.c, not here.
  */
void app_backend_bt_next(void)
{
  app_bt_next();
}

/**
  * @brief  go back to the previous track
  * @param  none
  * @retval none
  */
void app_backend_bt_prev(void)
{
  app_bt_prev();
}

/**
  * @brief  seek forward or back inside the current track
  * @param  forward: 1 to fast forward, 0 to rewind
  * @retval none
  * @note   called once per detent while the key is held and the knob is
  *         turning, so this one fires in bursts.
  *
  *         the open question this used to carry - what stops a seek - is still
  *         open, and it is now a question about the module rather than about
  *         this file: the command set documents a fast forward and a rewind
  *         and no matching stop. one command per detent is the answer for now,
  *         and whether a single one is a nudge or the start of something
  *         continuous is the thing to watch on the bench. see app_bt_seek().
  */
void app_backend_bt_seek(uint8_t forward)
{
  app_bt_seek(forward);
}

/**
  * @brief  mute or unmute the amplifier
  * @param  on: 1 to mute, 0 to unmute
  * @retval none
  * @note   a different device from the bluetooth commands above, and the only
  *         one in this file that is: it is a bit in the amplifier's control
  *         register, not a command out of usart2.
  *
  *         the part does have a real mute bit rather than only a volume code
  *         for silence, which is what makes this cheap - the gain the user set
  *         is untouched and comes back exactly as it was, with nothing to
  *         remember here.
  */
void app_backend_amp_mute(uint8_t on)
{
  amp_mute_user = (on != 0u) ? 1u : 0u;
  app_backend_amp_mute_apply();
}

/**
  * @brief  mute the amplifier by force, for the undervoltage protection
  * @param  on: 1 to hold it silent, 0 to let the player's own mute decide
  * @retval none
  * @note   a second mute source laid over app_backend_amp_mute() rather than
  *         replacing it: the protection must survive a pause, a resume or a
  *         call state change, and must give the panel back to the player once
  *         the pack is healthy again. the volume is untouched either way.
  *         safe to call every reading - an unchanged effective state is a
  *         compare in the driver and no bus traffic.
  */
void app_backend_amp_battery_mute(uint8_t on)
{
  amp_mute_battery = (on != 0u) ? 1u : 0u;
  app_backend_amp_mute_apply();
}

/* add user code end 2 */
