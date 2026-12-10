/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_player.c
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

/* Includes ------------------------------------------------------------------*/
#include "app_player.h"
#include "app_ui.h"
#include "app_input.h"
#include "app_display.h"
#include "app_backend.h"
#include "app_battery.h"
#include "app_lyric.h"
#include "app_bt.h"

/* add user code begin 0 */
/* the screen the unit sits on by default, and the one where a single key has to
   carry four gestures. this module owns what those gestures mean; the ui owns
   which layer is showing and hands them over. that split is why there is no
   "enter" or "leave" in the header: this layer has no idea it can be left.

   the gestures, and where each of them is really implemented:

     short press    read the module's play state and send the opposite
                    action. reaches the module over usart2 and the amplifier
                    over i2c2, through app_backend.c
     double click   swap the knob between volume and track selection
     knob           volume, or the previous/next track, depending on that
     knob + held    seek. the hold is a modifier on the turn, not a gesture of
                    its own, so it is read here rather than delivered as an
                    event - and the press is then spent, which is what stops
                    the release from also reading as a menu press and what
                    restarts the shutdown hold under a long seek

   nothing here paints from an interrupt: every entry point is called from
   app_input_poll() or app_encoder_poll(), which mark the frame dirty, and the
   blocking font reads and pixel pushes happen in app_player_poll() on the main
   loop, at most once per APP_PLAYER_FRAME_MS. */
/* add user code end 0 */

/* private function prototypes --------------------------------------------*/
/* add user code begin function prototypes */
static void app_player_render(void);
static void app_player_seek_note(uint8_t forward);
static uint8_t app_player_status(void);
/* add user code end function prototypes */

/* private define ------------------------------------------------------------*/
/* add user code begin private define */

/* the two things the knob can be pointed at */
#define APP_PLAYER_MODE_VOLUME   0u
#define APP_PLAYER_MODE_TRACK    1u

/* the frame period, in milliseconds. 20 is 50 frames a second, which is what
   the panel bus holds now that a pixel byte costs one flag wait instead of
   three: a full width band is 10240 bytes, about 2.7 ms of wire time at 30mhz
   and half that at the /2 divider wk_spi1_init() is currently trying, and a
   frame that repaints all three plus the font rom reads still fits.

   the period is a floor, not a promise. a frame that takes longer simply starts
   the next one as soon as it is finished, because the clock is stamped before
   the paint - a busy screen degrades to the rate the bus can take instead of
   missing slots.

   the screen runs on this clock whether or not anything asked it to, so a lyric
   or a bluetooth status change is picked up within one frame. a gesture pulls
   the next frame forward through app_player_refresh() rather than painting from
   the callback, which is what keeps drawing out of the input path. */
#define APP_PLAYER_FRAME_MS      20u

/* how far one detent of a held knob is taken to move the track. the module
   documents no seek amount and reports no position, so this is a local best
   guess; the bar is an indicator, not a timecode. */
#define APP_PLAYER_SEEK_STEP_MS  5000u

/* how long the status line may show the state a key press is aiming at before
   the module's own +BTSTAT has to agree. the module can take a couple of
   seconds to update it, and a pause that reads as playing for that long looks
   broken. */
#define APP_PLAYER_STATUS_OVERRIDE_MS  2500u

/* add user code end private define */

/* private variables ---------------------------------------------------------*/
/* add user code begin private variables */

/* the whole of this layer's state. the volume it shows is not here - that is a
   setting and lives with the other settings in app_ui.c, because it has to
   survive a power cycle and be the same number whichever screen set it.

   THERE IS NO PAUSED FLAG HERE. the module owns the play state, the status
   poll reports it, and the key acts on what it hears - a key that toggled its
   own copy would drift the first time the phone was operated directly. */
static uint8_t player_knob_mode;

/* the last 6/7 status the amplifier was matched to. the amplifier is muted by
   the pause half of the key, and a play started from the phone has to lift
   that mute or the unit stays silent with the screen saying playing. */
static uint8_t player_amp_status_seen;

/* the progress the playing screen draws. the module reports the total length
   but not the position, so the position is a local clock: it runs only while
   +BTSTAT says playing, restarts when the track changes, and is nudged by the
   seek steps. */
static uint32_t player_pos_ms;
static uint32_t player_pos_tick;
static uint32_t player_duration_ms;
static uint32_t player_track_seen;
static uint32_t player_pos_version_seen;

/* the status line is predicted for a moment after a key press: the module's
   own +BTSTAT can lag the command by a couple of seconds. 0xff means none. */
static uint8_t  player_status_override;
static uint32_t player_status_override_tick;

/* the frame clock. player_ms is the millisecond tick from the timer isr; the
   other two turn it into one paint per APP_PLAYER_FRAME_MS.

   frame_valid is separate because the first frame has no previous slot to wait
   for and must go out at once - the unit would otherwise come up with a black
   glass for one frame period. app_player_refresh() clears it to pull one frame
   forward, which is how a gesture is answered without waiting for the slot. */
static volatile uint32_t player_ms;
static uint32_t          player_frame_ms;
static uint8_t           player_frame_valid;

/* add user code end private variables */

/* add user code begin 1 */

/* add user code end 1 */

/**
  * @brief  put the layer into its starting state
  * @param  none
  * @retval none
  * @note   playing, and the knob on the volume. nothing is sent to anyone: the
  *         module is still coming up at this point, and both transports behind
  *         the short press are stubs in any case.
  */
void app_player_init(void)
{
  player_knob_mode = APP_PLAYER_MODE_VOLUME;
  player_amp_status_seen = 0xFFu;

  player_pos_ms = 0u;
  player_pos_tick = 0u;
  player_duration_ms = 0u;
  player_track_seen = 0xFFFFFFFFu;
  player_pos_version_seen = 0xFFFFFFFFu;

  player_status_override = 0xFFu;
  player_status_override_tick = 0u;

  /* the clock is not running yet - app_ui_init() brings the first frame up
     before the timer has ticked many times - so the first poll must not wait
     for a slot that has never happened. */
  player_ms          = 0u;
  player_frame_ms    = 0u;
  player_frame_valid = 0u;
}

/**
  * @brief  short press: send the opposite of the module's current play state
  * @param  none
  * @retval none
  * @note   the key carries no state of its own. it reads +BTSTAT - 7 is
  *         playing, everything else is treated as "not playing" - and sends
  *         the opposite action, so the phone and the key cannot disagree.
  *
  *         both halves of the pair go out together and neither is optional.
  *         the module is told to stop decoding, and the amplifier is muted on
  *         top of that - not instead of it. a module that takes its time over
  *         the command would otherwise keep playing for as long as it felt
  *         like, and muting is the part the user actually hears.
  *
  *         the module's own +BTSTAT can lag the command by a couple of
  *         seconds. the status line is therefore shown optimistically from the
  *         moment of the press, and the prediction is dropped as soon as the
  *         module agrees or the window above runs out - so the line never
  *         stays ahead of the hardware for long.
  */
void app_player_short_press(void)
{
  uint8_t playing;
  uint8_t target;

  /* a prediction already in flight is the better answer for a second press:
     the module has not caught up yet, and asking it twice would send the same
     command twice. */
  if(player_status_override != 0xFFu)
  {
    playing = (player_status_override == 7u) ? 1u : 0u;
  }
  else
  {
    playing = app_bt_is_playing();
  }

  if(playing != 0u)
  {
    app_backend_bt_pause();
    app_backend_amp_mute(1u);
    target = 6u;   /* connected, not playing */
  }
  else
  {
    app_backend_bt_play();
    app_backend_amp_mute(0u);
    target = 7u;   /* playing */
  }

  player_status_override = target;
  player_status_override_tick = player_ms;

  app_player_refresh();
}

/**
  * @brief  double click: point the knob at something else
  * @param  none
  * @retval none
  * @note   nothing is sent anywhere - this changes what the knob means, not what
  *         is playing. the marker in the top band is the only feedback and it is
  *         the reason the mode is worth drawing at all.
  */
void app_player_double_click(void)
{
  player_knob_mode = (player_knob_mode == APP_PLAYER_MODE_VOLUME) ?
                     APP_PLAYER_MODE_TRACK : APP_PLAYER_MODE_VOLUME;

  app_player_refresh();
}

/**
  * @brief  one detent of the knob
  * @param  delta: always +1 or -1
  * @retval none
  * @note   the held case is checked first and wins over the mode: a held turn is
  *         a seek whatever the knob was pointed at, which is the point of it -
  *         the gesture should not depend on remembering which mode you left it
  *         in.
  */
void app_player_encoder(int8_t delta)
{
  int16_t v;
  uint8_t moved = 0u;

  /* held: seek. and spend the press - see the note in app_input.h for what
     app_key_seek_note() is holding together. */
  if(app_key_is_down() != 0u)
  {
    app_backend_bt_seek((delta > 0) ? 1u : 0u);
    app_player_seek_note((delta > 0) ? 1u : 0u);
    app_key_seek_note();
    return;
  }

  if(player_knob_mode == APP_PLAYER_MODE_TRACK)
  {
    if(delta > 0) app_backend_bt_next();
    else          app_backend_bt_prev();
    return;
  }

  v = (int16_t)(app_ui_volume_get() + (int16_t)delta);
  if(v < APP_UI_VOLUME_MIN) v = APP_UI_VOLUME_MIN;
  if(v > APP_UI_VOLUME_MAX) v = APP_UI_VOLUME_MAX;

  /* only redraw on a real change, so a detent that lands on the end of the
     range and stays there does not repaint the band for nothing. 0 is the end
     of the range, not silence: it is the quietest gain the amplifier can be
     asked for, see APP_AMP_VOL_MIN_DB. */
  if(v != app_ui_volume_get())
  {
    app_ui_volume_set(v);
    moved = 1u;
  }

  if(moved != 0u) app_player_refresh();
}

/**
  * @brief  account for one seek detent on the local progress clock
  * @param  forward: 1 for a step forward, 0 for a step back
  * @retval none
  * @note   the module has no position read-back, so the screen's clock has to
  *         be moved by the same gesture that moves the audio. the step is a
  *         guess (see APP_PLAYER_SEEK_STEP_MS); the module's real seek amount
  *         is its own business.
  */
static void app_player_seek_note(uint8_t forward)
{
  if(forward != 0u)
  {
    player_pos_ms += APP_PLAYER_SEEK_STEP_MS;

    if((player_duration_ms != 0u) && (player_pos_ms > player_duration_ms))
    {
      player_pos_ms = player_duration_ms;
    }
  }
  else if(player_pos_ms > APP_PLAYER_SEEK_STEP_MS)
  {
    player_pos_ms -= APP_PLAYER_SEEK_STEP_MS;
  }
  else
  {
    player_pos_ms = 0u;
  }

  /* the clock restarts here, so the time spent turning is not counted again */
  player_pos_tick = player_ms;
}

/**
  * @brief  the status the line should show
  * @param  none
  * @retval the +BTSTAT value, possibly the one a key press is aiming at
  * @note   a prediction is used only while the module still reports one of the
  *         two connected/playing values. anything else - a disconnect, a call -
  *         wins immediately, because hiding a real state behind a prediction is
  *         exactly the kind of lie this screen must not tell.
  */
static uint8_t app_player_status(void)
{
  uint8_t status = app_bt_status();

  if(player_status_override == 0xFFu) return status;

  if((status != 6u) && (status != 7u))
  {
    player_status_override = 0xFFu;
    return status;
  }

  if(status == player_status_override)
  {
    player_status_override = 0xFFu;
    return status;
  }

  if((uint32_t)(player_ms - player_status_override_tick) >=
     APP_PLAYER_STATUS_OVERRIDE_MS)
  {
    player_status_override = 0xFFu;
    return status;
  }

  return player_status_override;
}

/**
  * @brief  one millisecond
  * @param  none
  * @retval none
  * @note   interrupt context, a counter increment and nothing else. the same
  *         shape as the other tick hooks in the timer handler, and for the same
  *         reason: no drawing is allowed to start from an interrupt.
  */
void app_player_tick_1ms(void)
{
  player_ms++;
}

/**
  * @brief  answer a gesture at once rather than on the next slot
  * @param  none
  * @retval none
  * @note   a gesture, a lyric line or a pack reading calls this after it has
  *         changed something. it does not paint here - it clears the slot flag,
  *         so the next app_player_poll() runs a frame immediately and the
  *         frame clock restarts from that point.
  *
  *         the playing screen also refreshes itself on its own clock, so a
  *         lyric or a status change that arrives between gestures is still
  *         picked up within one frame without anything calling this.
  */
void app_player_refresh(void)
{
  player_frame_valid = 0u;
}

/**
  * @brief  run one frame if its slot has come
  * @param  none
  * @retval none
  * @note   main loop only. one frame per APP_PLAYER_FRAME_MS, which is the
  *         fifty frames a second the band layout was budgeted for. everything
  *         under app_player_render() compares before it draws, so a slot in
  *         which nothing moved costs a handful of instructions and no bus
  *         traffic.
  *
  *         the first frame is deliberately not gated: at boot there has been no
  *         previous slot to wait for, and holding the glass black for one frame
  *         period would be the one frame where the delay is visible.
  */
void app_player_poll(void)
{
  uint32_t now;

  now = player_ms;

  if((player_frame_valid != 0u) &&
     ((uint32_t)(now - player_frame_ms) < APP_PLAYER_FRAME_MS))
  {
    return;
  }

  player_frame_ms    = now;
  player_frame_valid = 1u;

  app_player_render();
}

/**
  * @brief  rebuild the frame and hand it to the display
  * @param  none
  * @retval none
  * @note   everything under it is a compare until something has actually
  *         changed, so the screen only ever repaints the band that moved.
  */
static void app_player_render(void)
{
  app_display_player_type view;
  uint8_t  battery;
  uint8_t  bt_status;
  uint8_t  display_status;
  uint32_t duration;
  uint32_t title_version;
  uint32_t pos_s;
  uint32_t dur_s;
  uint32_t reported_ms;
  uint32_t reported_ver;

  battery = app_battery_percent();
  bt_status = app_bt_status();
  display_status = app_player_status();
  duration = app_bt_duration_ms();
  title_version = app_bt_title_version();

  /* the progress clock. the module sends the total but not the position, so
     the position is ours: it restarts on a new track, runs only while +BTSTAT
     says playing, and is stepped by the seek gesture. */
  if(title_version != player_track_seen)
  {
    player_track_seen = title_version;
    player_pos_ms = 0u;
    player_pos_tick = player_ms;
  }

  if(duration != player_duration_ms)
  {
    /* a new total is the other track change signal, for a module that does not
       send <QM>; it also picks up the first duration after boot. */
    player_duration_ms = duration;
    player_pos_ms = 0u;
    player_pos_tick = player_ms;
  }

  /* if the module reports MK, its position is better than our clock. take it
     when it moves, then keep counting from there. */
  if(app_bt_position(&reported_ms, &reported_ver) != 0u)
  {
    if(reported_ver != player_pos_version_seen)
    {
      player_pos_version_seen = reported_ver;
      player_pos_ms = reported_ms;
      player_pos_tick = player_ms;
    }
  }

  if(app_bt_is_playing() != 0u)
  {
    player_pos_ms += (uint32_t)(player_ms - player_pos_tick);
  }

  player_pos_tick = player_ms;

  if((player_duration_ms != 0u) && (player_pos_ms > player_duration_ms))
  {
    player_pos_ms = player_duration_ms;
  }

  /* keep the amplifier's mute in step with the module while bluetooth is the
     source in force. only on a change of 6/7: a call or a lost link says
     nothing about whether the mute should move. */
  if((app_ui_mode_get() == (int16_t)APP_BT_SOURCE_BT) &&
     ((bt_status == 6u) || (bt_status == 7u)) &&
     (bt_status != player_amp_status_seen))
  {
    player_amp_status_seen = bt_status;
    app_backend_amp_mute((bt_status == 6u) ? 1u : 0u);
  }

  view.mode     = app_ui_text_mode();
  view.eq       = app_ui_text_bt_eq();
  view.amp_eq   = app_ui_text_amp_eq();

  /* a pack that has not been read yet and a flat one are different things, and
     the screen is the only place that distinction can still be made - the
     percentage alone cannot carry it, because zero is a perfectly good
     reading. */
  view.battery_known = (battery != APP_BATTERY_UNKNOWN) ? 1u : 0u;
  view.battery       = (view.battery_known != 0u) ? battery : 0u;

  /* seconds, which is all the bar needs. the multiply and divide are in the
     display; this just keeps the frame small. */
  pos_s = player_pos_ms / 1000u;
  dur_s = player_duration_ms / 1000u;

  if(pos_s > 65535u) pos_s = 65535u;
  if(dur_s > 65535u) dur_s = 65535u;

  view.position_s = (uint16_t)pos_s;
  view.duration_s = (uint16_t)dur_s;

  /* no play/pause field in the frame: the bluetooth status line already says
     "playing" or "connected" from the module. this band only marks the knob
     mode. */
  view.track_mode = (player_knob_mode == APP_PLAYER_MODE_TRACK) ? 1u : 0u;

  /* the link state belongs under the mode label only while the unit is in
     bluetooth mode - in usb, sd or aux a bluetooth connection state would be
     describing a radio nothing is listening to. the display clears the line
     when bt_show is 0. */
  view.bt_show   = (app_ui_mode_get() == 0) ? 1u : 0u;
  view.bt_ready  = app_bt_ready();
  view.bt_status = display_status;
  view.bt_rssi_valid = (app_bt_rssi() != APP_BT_RSSI_NONE) ? 1u : 0u;
  view.bt_rssi   = app_bt_rssi();

  view.lyric[0]      = app_lyric_line(0u);
  view.lyric[1]      = app_lyric_line(1u);
  view.lyric_version = app_lyric_version();

  /* the track name, one row above the lyrics, refreshed when the module says
     a different track started */
  view.title         = app_bt_media_title();
  view.title_version = app_bt_title_version();

  view.volume = app_ui_volume_get();

  app_display_show_player(&view);
}
