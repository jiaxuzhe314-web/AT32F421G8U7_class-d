/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_bt.h
  * @brief    the ans-bt301m bluetooth module on usart2: commands out, answers
  *           and lyrics back in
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
#ifndef __APP_BT_H
#define __APP_BT_H

#ifdef __cplusplus
extern "C" {
#endif

/* includes ------------------------------------------------------------------*/
#include "at32f421_wk_config.h"

/* exported constants --------------------------------------------------------*/
/* add user code begin exported constants */

/* the module's own volume scale, and it is not a percentage.

   AT+SPKVOL=<n> takes an absolute level 0..16, the module ships at 8, and the
   abridged command list floating around only documents the query and the +/-
   steps - the absolute form is in the full programming guide. that is why the
   menu row shows the module's real level rather than a 0..100 dial: there is
   nothing to scale, and a number that is not the module's own would be a
   number the user cannot check against anything.

   if a different firmware turns out to have a different ceiling, this is the
   one place it changes - the menu row and every range check read it. */
#define APP_BT_VOL_MAX       16
/* what the module itself comes up at, so the ram default agrees with the
   hardware before the boot read-back has landed. */
#define APP_BT_VOL_DEFAULT    8

/* the module's music equaliser. AT+EQ takes 0..5 and the command list does not
   name the six curves, so the names shown on screen live in app_ui.c where the
   rest of the words are - these are only the numbers. */
#define APP_BT_EQ_COUNT       6u
/* +EQ has not been read back yet. 0xff cannot collide with 0..5. */
#define APP_BT_EQ_UNKNOWN     0xFFu

/* +BTSTAT has not been asked for yet, or the answer has not come back. the
   module's own values are 0..10, so 0xff cannot collide with one. */
#define APP_BT_STATUS_UNKNOWN 0xff
/* +RSSI reports this when nothing is connected - the module's sentinel, not
   ours, which is why it is spelled out here. */
#define APP_BT_RSSI_NONE      127

/* what +MODE says the module is currently playing. the numbers are the order
   the playing screen names them, so the display does not need a second table. */
#define APP_BT_SOURCE_UNKNOWN 0xFFu
#define APP_BT_SOURCE_BT      0u
#define APP_BT_SOURCE_AUX     1u
#define APP_BT_SOURCE_USB     2u
#define APP_BT_SOURCE_SD      3u

/* add user code end exported constants */

/* exported macro ------------------------------------------------------------*/
/* add user code begin exported macro */

/* add user code end exported macro */

/* exported functions ------------------------------------------------------- */
/* bring the module up.

   it sends nothing. the module is not listening for the first second and a
   half after the rail comes up, and boot order here puts app_ui_init() - which
   pushes the stored mode and volume at the module - only a few milliseconds
   after main() reaches this. everything the ui asks for in that window is held
   and sent once the module has answered, which is what app_bt_set_mode() and
   app_bt_set_volume() below mean by "ask": they record, and the state machine
   delivers.

   call after the dma channel for usart2 rx exists, up with the other app
   inits in main()'s user code begin 2. */
void app_bt_init(void);

/* release the module's reset and start its boot state machine.

   the module is held in reset from power-up until the power latch completes -
   a tap that never latches must not have booted the radio. call this from the
   power-on hook, in the main loop. it pulses the reset, starts the quiet
   period and sends nothing else; everything the ui asked for before this was
   recorded by the driver and is delivered once the module answers. */
void app_bt_start(void);

/* put the module to sleep on the way down.

   call from the power-down hook, before the settings are written: the module
   answers AT+MODE=SLEEP (deep sleep) while the held key keeps the rail alive,
   so it is not left playing into a dying rail. safe to call even if the latch
   never completed - it does nothing when the module was never released. */
void app_bt_power_down(void);

/* pull the module's reset line low and park the driver. unlike the sleep
   command above this does not depend on the module answering: it is the hard
   off used by the undervoltage cutoff before the rail is dropped. */
void app_bt_hold_reset(void);

/* one millisecond. hangs off the tmr16 handler beside the key scan, the encoder
   and the battery clock - it is the same shape as those three and for the same
   reason: the boot state machine needs a clock and it is not allowed to run
   from an interrupt. */
void app_bt_tick_1ms(void);

/* a burst on usart2 rx has gone quiet. interrupt context.

   this is the only thing the driver does from an interrupt, and it does one
   register read: the dma cannot see silence, and silence is the only delimiter
   the module gives us. the bytes stay in the ring and are parsed from the main
   loop. */
void app_bt_idle_handler(void);

/* drain the ring, run the boot state machine, and keep the status fresh. call
   from the main loop, once per pass. */
void app_bt_poll(void);

/* put one at command on the wire. ascii only, no parameters embedded - the
   carriage return and line feed the module wants are appended here. blocks per
   byte on the transmit register, which at 115200 is about 87us a character;
   nothing calls this from an interrupt. */
void app_bt_send_cmd(const char *cmd);

/* ---- what the ui and the backend ask for ---- */

/* which input the unit listens to, 0 bluetooth or 1 aux. usb and sd are not
   settable: the module selects them when something is inserted, and the source
   read-back below is how the rest of the firmware finds out. */
void app_bt_set_mode(uint8_t index);

/* the source the module last reported with +MODE, as APP_BT_SOURCE_*, or
   APP_BT_SOURCE_UNKNOWN before the first answer. */
uint8_t app_bt_source(void);

/* the module's output level, 0..APP_BT_VOL_MAX. absolute, and it is what the
   module's own query reports back. */
void app_bt_set_volume(int16_t level);

/* ask the module what its output level is right now. the answer updates
   app_bt_volume(), which is what the menu displays. does nothing before the
   module has answered its first AT. */
void app_bt_query_volume(void);

/* the module's own music equaliser, 0..APP_BT_EQ_COUNT-1, sent as AT+EQ.
   held if the module is not listening yet, like the mode and the volume. */
void app_bt_set_eq(uint8_t index);

/* total length of the current track, in milliseconds. comes from +TIME when the
   module sends it, or from the BT301-scheme MT report (seconds) when it sends
   that instead. zero until one of them arrives. */
uint32_t app_bt_duration_ms(void);

/* the playback position the module last reported, in milliseconds, with a
   version that moves on every report.

   +BTINFO carries both the length and the position, so this is the real thing
   whenever the module answers it. the BT301 MT/MK reports fill the same fields
   when they arrive instead; either way the playing screen has one source. */
uint8_t app_bt_position(uint32_t *ms, uint32_t *version);

/* 1 while the module says it is playing. +BTINFO's state is used when it has
   arrived (state 1), with the older +BTSTAT 7 as the fallback. */
uint8_t app_bt_is_playing(void);

/* the curve the module last reported, or APP_BT_EQ_UNKNOWN before the first
   +EQ answer. */
uint8_t app_bt_eq_get(void);

/* the transport, one call per gesture. nothing is queued: a play pressed
   before the module was listening is dropped rather than replayed, because a
   command that arrives two seconds late is not the command that was asked for.
   the settings above are the other case and are held. */
void app_bt_play(void);
void app_bt_pause(void);
void app_bt_next(void);
void app_bt_prev(void);

/* one detent of a held knob. 1 sends the module's fast forward, 0 its rewind.
   the module has no relative jump and no documented stop, so this is one
   command per detent and whatever it walks is the module's business - if the
   hardware turns out to run away instead of nudging, this is the function that
   grows a stop. */
void app_bt_seek(uint8_t forward);

/* ---- what the screen can read back ---- */

/* 1 once the module has answered an AT at all. before that nothing above has
   reached it, only been remembered. */
uint8_t app_bt_ready(void);

/* the module's level as it last reported it, which is not the same number the
   menu holds until the two have been introduced at boot. */
int16_t app_bt_volume(void);

/* the raw +BTSTAT value, APP_BT_STATUS_UNKNOWN until one arrives. 0 off, 1
   initialising, 2 disconnected, 3 scanning, 4 disconnecting, 5 connecting,
   6 connected, 7 playing, 8 incoming call, 9 outgoing call, 10 in call. */
uint8_t app_bt_status(void);

/* +RSSI, in dbm, or APP_BT_RSSI_NONE when nothing is connected. */
int16_t app_bt_rssi(void);

/* the <QM> block the module pushes with the lyrics: the track and the artist,
   or NULL before one has arrived. the playing screen draws it above the lyric
   lines. the text is utf-8, like everything else above the font layer. */
const char *app_bt_media_title(void);

/* bumped when the title above changes, which is how the playing screen knows to
   repaint that band. the buffer is rewritten in place, so its address says
   nothing. */
uint32_t app_bt_title_version(void);

/* the module's own version string from +VER, or NULL. */
const char *app_bt_version(void);

/* add user code begin exported functions */

/* add user code end exported functions */

#ifdef __cplusplus
}
#endif

#endif
