/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_display.h
  * @brief    the screen seam: one whole frame in, no panel knowledge out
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
#ifndef __APP_DISPLAY_H
#define __APP_DISPLAY_H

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

/* which level the ui is sitting on. the ui hands this over rather than letting
   the display guess from a null page name. */
typedef enum
{
  APP_DISPLAY_BOOK = 0,   /* the book list is showing */
  APP_DISPLAY_PAGE,       /* browsing the pages of a book */
  APP_DISPLAY_EDIT,       /* adjusting the value of the current page */
  APP_DISPLAY_ACTION      /* one of the pages is a button, not a value. the
                             only thing worth showing about it is whether it is
                             the one in force. */
} app_display_level_type;

/* one whole frame, assembled by app_ui.c. the display never learns what a book
   or a setting means beyond what is in here, which is what keeps a panel swap
   from reaching back into the navigation. */
typedef struct
{
  app_display_level_type level;

  const char            *book;         /* current book name */
  uint8_t                book_index;   /* 0 based */
  uint8_t                book_count;

  const char            *page;         /* current page name, NULL at book level */
  uint8_t                page_index;   /* 0 based */
  uint8_t                page_count;

  int16_t                value;        /* current page value */
  const char            *value_text;   /* enum label, NULL to show the number */
} app_display_view_type;

/* one whole frame of the now-playing screen. it is a second frame type rather
   than more fields on the one above because the two screens have nothing in
   common: the menu shows a cursor and a setting, this shows what is playing.

   keep it flat and dumb. the display decides where each field goes and knows
   nothing about what a mode is, exactly as it does for the menu. */
typedef struct
{
  const char *mode;          /* input mode label, utf-8. may be NULL */
  const char *eq;            /* bluetooth EQ label, utf-8. may be NULL */
  const char *amp_eq;        /* amplifier EQ label, utf-8. may be NULL */

  /* the pack. battery_known rides along instead of a sentinel value inside
     battery, so an empty pack at 0 percent cannot be mistaken for "no
     reading" - which is the one confusion this screen cannot afford. */
  uint8_t     battery_known; /* 1 once a reading has landed */
  uint8_t     battery;       /* 0..100, only meaningful when battery_known */

  uint8_t     track_mode;    /* 1 while the knob picks tracks instead of volume */

  /* the bluetooth link, shown on a line of its own under the mode label.
     bt_show is 0 when the selected input is not bluetooth, and the line is
     cleared then - a bluetooth state means nothing in usb, sd or aux.

     bt_ready is separate from bt_status because a module that has never
     answered and a module that is ready and merely disconnected are different
     things on the glass. bt_rssi is only meaningful when bt_rssi_valid is 1;
     the player layer knows the module's sentinel, the display does not. */
  uint8_t     bt_show;
  uint8_t     bt_ready;
  uint8_t     bt_status;     /* the module's own state, 0..10 */
  uint8_t     bt_rssi_valid;
  int16_t     bt_rssi;       /* dbm, negative */

  const char *lyric[2];      /* the older line, then the newer one. NULL is fine */

  /* bumped whenever the lyrics change, and the only thing the display needs to
     know about them. it exists because the lyric text is held in a buffer that
     is rewritten in place - the pointer never moves, so comparing pointers says
     nothing and comparing the text would drag <string.h> in for a job a counter
     does better. the display remembers the number it last drew. */
  uint32_t    lyric_version;

  /* the track title from <QM>, drawn one row above the lyrics. the driver
     rewrites its buffer in place, so title_version is what says it changed. */
  const char *title;
  uint32_t    title_version;

  /* the amplifier volume, APP_UI_VOLUME_MIN..APP_UI_VOLUME_MAX. the bar is
     drawn against that whole range, and a detent moves it one percent of the
     track - see app_display_player_paint_volume(). */
  int16_t     volume;

  /* how far into the track, and how long it is. the position is the player's
     local clock, because the module reports only the total (+TIME); duration 0
     means the bar has nothing to draw against yet. */
  uint16_t    position_s;
  uint16_t    duration_s;
} app_display_player_type;

/* add user code end exported types */

/* exported constants --------------------------------------------------------*/
/* add user code begin exported constants */

/* add user code end exported constants */

/* exported macro ------------------------------------------------------------*/
/* add user code begin exported macro */

/* add user code end exported macro */

/* exported functions ------------------------------------------------------- */
/* one time screen bring-up. empty today - see the note in app_display.c. */
void app_display_init(void);

/* redraw the whole frame. takes a complete view on purpose: a real panel can
   then repaint atomically instead of the ui drawing field by field. */
void app_display_refresh(const app_display_view_type *view);

/* redraw the now-playing frame.

   unlike the menu this one is laid out in bands, and only the bands that
   actually changed are repainted. that is not a refinement, it is the
   difference between usable and not: a whole 320x240 frame is 153600 bytes,
   which is most of the frame time of a volume knob being turned. see the note
   in app_display.c. */
void app_display_show_player(const app_display_player_type *view);

/* add user code begin exported functions */

/* add user code end exported functions */

#ifdef __cplusplus
}
#endif

#endif
