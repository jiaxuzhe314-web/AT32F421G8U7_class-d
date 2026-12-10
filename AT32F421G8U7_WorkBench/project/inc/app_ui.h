/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_ui.h
  * @brief    the book/page menu: tables, navigation and the key/encoder hooks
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
#ifndef __APP_UI_H
#define __APP_UI_H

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

/* add user code end exported macro */

/* exported functions ------------------------------------------------------- */
/* bring the menu up: park the cursor on the first book and push every stored
   value out to its backend once. it prints and it writes the backlight pwm, so
   it has to run after wk_usart1_init() and after wk_tmr1_init() - main() calls
   it from user code begin 2 for that reason, not up with the other app inits.

   this module also provides the four callbacks the input layer expects:
   app_key_short_press(), app_key_long_press(), app_key_double_click() and
   app_encoder_step(). they are declared in app_input.h and app_encoder.h and
   defined here for real, taking over from the printf stand-ins that used to sit
   in main.c. they are not redeclared here so there is only ever one declaration
   of each. */
void app_ui_init(void);

/* add user code begin exported functions */
/* this module owns the top level: which of the two screens is on the glass, and
   it is the only thing that knows. the input callbacks above land here, get
   routed to the menu or to app_player, and the routing is the whole of the
   decision - neither screen can reach the other.

   the two screens are switched with a long press, in both directions, so the
   gesture that leaves one is the gesture that leaves the other. */

/* the running redraw of both screens. call from the main loop.

   the playing screen changes on its own as the pack reading and the lyrics
   come in, and paints at a fixed frame rate. the menu only changes when an
   event says so, but its events arrive in bursts - a spin can deliver several
   detents between two passes - so the handlers mark the frame and this paints
   at most one of it per pass, the last state rather than every step. */
void app_ui_poll(void);

/* the pieces of the menu the playing screen needs to show.

   these exist because the mode labels, the EQ labels and the stored settings
   all live behind tables private to app_ui.c, and the playing screen has to
   name the mode, name the equalisers and drive the amplifier volume - the one
   volume with no page of its own, since the menu's volume book is the bluetooth
   module's output level. a few narrow questions are a better answer than
   publishing the tables, which would hand every one of those rows a second
   place that can write it. */
const char *app_ui_text_mode(void);
const char *app_ui_text_bt_eq(void);
const char *app_ui_text_amp_eq(void);

/* the amplifier's volume, as the playing screen's knob and its bar mean it. a
   percentage on the glass and a gain in db on the wire - the mapping between
   the two is the amplifier driver's business, and so is the quiet end of it: 0
   percent is not silence, it is APP_AMP_VOL_MIN_DB, which is quiet rather than
   nothing. so the range is the whole 0..100, and making the bottom of the knob
   audible is a change to that gain floor, not a floor on this number.

   the menu's bluetooth volume is a different scale again and is not floored -
   see APP_BT_VOL_MAX in app_bt.h. */
#define APP_UI_VOLUME_MIN   0
#define APP_UI_VOLUME_MAX   100

int16_t     app_ui_volume_get(void);
void        app_ui_volume_set(int16_t v);

/* the source the unit is actually playing, as APP_BT_SOURCE_*: 0 bluetooth,
   1 aux, 2 usb, 3 sd. the two automatic sources are the module's answer, not a
   stored setting - only bluetooth and aux can be chosen from the menu. the
   playing screen needs this rather than the label to decide whether the
   bluetooth status line belongs under the mode label. */
int16_t     app_ui_mode_get(void);

/* add user code end exported functions */

#ifdef __cplusplus
}
#endif

#endif
