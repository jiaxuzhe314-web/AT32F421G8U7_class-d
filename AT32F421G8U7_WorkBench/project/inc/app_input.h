/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_input.h
  * @brief    power key input handling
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
#ifndef __APP_INPUT_H
#define __APP_INPUT_H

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
/* hold key this long at power-on to latch POWER high.
   boot and run thresholds are separate numbers on purpose: the boot hold and
   the run long-press serve different purposes and will be tuned apart. */
#define BOOT_LATCH_MS          2000

/* run mode, on release. see KEY_DEBOUNCE_MS below: press and release are each
   confirmed late by the same amount, so the debounce cancels out of the span
   and these numbers read as physical hold times. */
/* under half a second is a short press */
#define RUN_SHORT_MS           500
/* half a second up to two seconds is a long press.
   two seconds up to RUN_SHUTDOWN_MS is deliberately dropped as invalid, so
   resting a finger on the key is not mistaken for either event. */
#define RUN_LONG_MS            2000
/* hold this long in run mode to power off, triggers without waiting for release */
#define RUN_SHUTDOWN_MS        3000

/* how long a short release is held back to see whether a second click follows.
   two confirmed clicks closer together than this are one double click instead
   of two short presses.

   this is a ceiling, not the value in force - the ui sets the real one with
   app_input_click_window_set() and hands it 0 wherever a short press has to
   land at once. see the note on that function. */
#define DOUBLE_CLICK_MS        300

/* contact bounce filter. the same count is used for press and release, so the
   "confirmed press -> confirmed release" span still matches the real hold time */
#define KEY_DEBOUNCE_MS        20
/* add user code end exported macro */

/* exported functions ------------------------------------------------------- */
void app_input_init(void);
void app_input_tick_1ms(void);
void app_input_poll(void);

/* override these in the ui layer.
   they are called from app_input_poll(), which runs in the main loop and not
   in the timer isr, so they are free to use dma, spi and blocking waits. */
void app_key_short_press(void);
void app_key_long_press(void);

/* raised once for a confirmed double click, i.e. two short presses whose gap is
   inside the click window. a double click never also raises a short press: the
   first click is spent on the pair rather than sent on its own. */
void app_key_double_click(void);

/* raised once when the run mode shutdown hold fires.
   it is delivered from app_input_poll(), so it runs in the main loop and it is
   allowed to block - and it should, because writing the settings to flash
   freezes the whole chip for tens of milliseconds. the shutdown itself is
   spotted in the timer isr; that is the only reason this is queued and handed
   over here rather than done on the spot.

   do not confuse it with app_backend_backlight_off(), which app_input calls
   straight from the isr. that one is a single register write and has to happen
   immediately; this one has to be allowed to take its time. */
void app_power_down(void);

/* override this in the ui layer. raised once, when the boot hold reaches the
   latch time and POWER is driven high.

   it is delivered from app_input_poll(), so it runs in the main loop and is
   free to block. this is where devices that were deliberately kept off until
   the rail was real are started - the bluetooth module's reset is released
   from here. a tap that never latches never reaches this. */
void app_power_on(void);

/* drop the power latch from the main loop, for an undervoltage shutdown. the
   caller has already silenced the amplifier, put the module to sleep and
   saved the settings; the rail may disappear as soon as this returns unless
   the key is still held down. */
void app_input_power_cut(void);

/* add user code begin exported functions */
/* the debounced key level: 1 while the key is down. this is the level the state
   machine has already filtered, not a raw pin read, so contact bounce cannot
   arm a half-finished hold.

   the ui reads it from app_encoder_step(), where it is how a plain turn is told
   apart from a turn made with the key held down. safe to call from the main
   loop: one byte load, and it cannot tear. */
uint8_t app_key_is_down(void);

/* the ui has just spent this press on the knob - it turned one detent into a
   seek. two things follow, and they are the whole reason this crosses the
   module line:

     - the release of this press makes neither a short nor a long, so a hold
       used for seeking is not mistaken for a menu press and does not throw the
       ui back out of the screen it is on;
     - the shutdown hold restarts from now, so a seek that runs long cannot
       reach RUN_SHUTDOWN_MS and power the unit off in the middle of itself.

   call it once for every detent treated as a seek. a call made with the key
   already up does nothing. */
void app_key_seek_note(void);

/* how long to hold a short release back waiting for a second click, in ms.
   0 means a short press is sent the moment it is released, which is the
   behaviour before double clicks existed.

   this is a knob rather than a constant because the wait costs every short
   press that delay, and not every screen wants a double click. the ui sets 0
   where a press has to land immediately and the window where it does not;
   this module never learns why. */
void app_input_click_window_set(uint16_t ms);

/* add user code end exported functions */

#ifdef __cplusplus
}
#endif

#endif
