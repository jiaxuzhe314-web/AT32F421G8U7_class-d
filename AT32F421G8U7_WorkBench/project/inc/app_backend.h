/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_backend.h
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

/* define to prevent recursive inclusion -------------------------------------*/
#ifndef __APP_BACKEND_H
#define __APP_BACKEND_H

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
/* one function per setting. each is the single place that knows how its setting
   travels, so the ui layer can stay ignorant of i2c and serial entirely.
   they are called from app_ui.c - app_ui_init() walks its tables once, and the
   navigation calls the one that belongs to the page being changed.

   all four are real now, and they are not all one wire: two go out of usart2 to
   the bluetooth module and two are register writes on i2c2 to the amplifier.
   the ui never learns which, which is what this seam is for. */

/* every one of them is safe to call before its device has come up. that is not
   incidental - app_ui_init() pushes all of them out at boot, which is before
   the bluetooth module is listening and long before the amplifier has the
   audio clock a tone preset needs. both drivers remember and deliver later.
   see the notes in app_bt.c and app_amp.c. */

/* the two volumes are separate settings because they act on two different
   devices: the bluetooth module sets its own output level, and the amplifier
   sets its input level. neither of them is the other's master. the module's is
   the menu's volume book; the amplifier's is the playing screen's knob. */

/* bluetooth module volume, 0..APP_BT_VOL_MAX. goes out on usart2 as a command,
   and it is the module's own scale rather than a percentage - see app_bt.h. */
void app_backend_set_bt_volume(int16_t value);

/* amplifier volume, 0..100. goes out on i2c2 as a register write, and unlike
   the module's volume this one IS a percentage on the glass - the gain in db
   it maps onto is the driver's business. it is the volume the playing screen's
   knob drives and it has no page in the menu, so it is the one setting here
   that moves on every detent rather than on a press. */
void app_backend_set_amp_volume(int16_t value);

/* index into the mix list, 0..4. goes out on i2c2 as a pair of shelf gains in
   the amplifier's own dsp, so "mix" and "tone preset" are the same setting
   under two names. nothing is audible until a track is playing - see the note
   above. this is the 功放EQ row of the EQ book. */
void app_backend_set_mix(int16_t value);

/* the bluetooth module's own equaliser, 0..APP_BT_EQ_COUNT-1, sent as AT+EQ.
   this is the 蓝牙EQ row, and it is a different equaliser on a different chip
   from the one above - the menu keeps them apart for that reason. safe before
   the module is up: the driver records the request and sends it on boot. */
void app_backend_set_bt_eq(int16_t value);

/* which input the unit listens to, 0 bluetooth or 1 aux. goes out on usart2 as
   a command, and is sent once at boot as well, so the unit comes back in the
   mode it was left in rather than whatever the module defaulted to.

   usb and sd are deliberately not here: the module selects them when something
   is inserted and reports the change, which is a read-back rather than a
   setting.

   that boot call lands roughly a second and a half before the module will
   answer anything. it is safe anyway: the driver records the request and sends
   it once the module is up. */
void app_backend_set_mode(int16_t value);

/* panel brightness, 0..100. this one drives real hardware: the tmr1 channel 1
   pwm on LCD_BLK, set up by wk_tmr1_init(). */
void app_backend_set_backlight(int16_t value);

/* the backlight is the one setting that also has a power state. both of these
   are a single compare register write, so unlike the set_* functions above they
   are safe to call from the 1ms isr - and they are called from there, because
   the panel has to go dark the instant power starts dropping rather than after
   the next main loop pass. off() does not forget the brightness; restore() puts
   it back, which matters when the rail never actually collapsed and the mcu
   never reset. */
void app_backend_backlight_off(void);
void app_backend_backlight_restore(void);

/* add user code begin exported functions */
/* transport controls, and they are not settings.

   the ones above are values: they persist, they come back at boot, and the menu
   shows them. these are one-shot actions the now-playing screen fires as the
   user presses and turns, and nothing remembers them. they travel the same
   wire - a command out of usart2 tx, and for mute a register write on i2c2 -
   which is why they belong here rather than in the screen that calls them: the
   player, like the menu, never learns what a frame looks like.

    the four bluetooth ones go out of usart2; the mute is a register write on
   i2c2, and it is the one of the six that a pause actually depends on - the
   module takes its time over a command, and the amplifier going quiet is the
   part the user hears. see the comments in app_backend.c. */

void app_backend_bt_play(void);
void app_backend_bt_pause(void);
void app_backend_bt_next(void);
void app_backend_bt_prev(void);

/* 1 to fast forward, 0 to rewind. called once per detent while the key is held
   and the knob turns.

   the question this used to end with - what stops a seek - is still open, and
   it has turned out to be a question about the module rather than about us:
   the command set has a fast forward and a rewind and no matching stop. one
   command per detent is what goes out today. if the module turns out to seek
   continuously once started, this grows a partner that ends it. */
void app_backend_bt_seek(uint8_t forward);

/* silence the amplifier without forgetting the volume. separate from
   app_backend_set_amp_volume() on purpose: pausing has to quiet the unit while
   leaving the level the user set exactly where it was. */
void app_backend_amp_mute(uint8_t on);

/* the undervoltage protection's own mute, a force laid over the one above.
   while it is on the amplifier stays mute whatever the player asks for; when
   it is released the player's last request takes over again. the volume is
   never touched. */
void app_backend_amp_battery_mute(uint8_t on);

/* add user code end exported functions */

#ifdef __cplusplus
}
#endif

#endif
