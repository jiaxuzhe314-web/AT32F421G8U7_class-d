/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_display.c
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

/* Includes ------------------------------------------------------------------*/
#include "app_display.h"
#include "app_lcd.h"
#include "app_font.h"
#include "app_ui.h"

/* add user code begin 0 */
/* every frame goes out to the panel over spi1. the same text can also go to
   usart1, but that is a bring-up aid and it is off by default - see the switch
   below for why it had to become one.

   the panel is a Z280IT010: 240x320, ili9341, 4 wire spi, driven by app_lcd.c
   over the spi1 peripheral. cs and d/c are plain gpio - LCD_CS (PA4), LCD_DC
   (PB0) - and the backlight is the pwm on LCD_BLK (PA8, see app_backend.c).

   the panel bus is polled, not pushed through dma1 channel 3. that channel is
   still set up in main() with its 2048 byte buffer (dma1_channel3_tx_buf), but
   nothing feeds it and its request is switched off in wk_spi1_init(): the panel
   driver writes SPI1->dt by hand. moving whole frames by dma means turning that
   request back on and rewriting the driver's byte exchange together - see the
   notes in wk_spi.c and app_lcd.c.

   a fast spin queues one menu frame per event, which is why the event handlers
   mark the frame and app_ui_poll() paints at most one per pass. the panel can
   take about five thousand pixels a millisecond at the bus speed, so a menu
   line is a few milliseconds; a whole frame would not be. */
/* add user code end 0 */

/* private typedef -----------------------------------------------------------*/
/* add user code begin private typedef */

/* add user code end private typedef */

/* private define ------------------------------------------------------------*/
/* add user code begin private define */
/* the longest line the menu can put together is the book name, the page name and
   the value: one digit, a slash, two digits, then six characters of name,
   " = ", and four more of value - about 42 bytes as utf-8, so this leaves room
   to spare. no non-ascii appears in this file, not even in a comment, and it
   should stay that way: armcc reads the source in the host code page, and a
   chinese character in a comment is enough to swallow the byte after it. */
#define APP_DISPLAY_LINE_BYTES   64u
/* the value part on its own - either a name or a number */
#define APP_DISPLAY_VALUE_BYTES  24u

/* the now-playing layout. the glass is 320 by 240 and a glyph is 16 tall, so
   each band below is exactly one glyph row.

   the top and bottom bands are fixed and the middle is left alone: the lyrics
   get the middle two rows and everything else is deliberate empty space, which
   is what keeps the two bands from appearing to move as the text in them
   changes length. */
#define APP_DISPLAY_PLAYER_TOP_Y       0u
/* the track title, one glyph row of its own above the lyrics. the space
   between the bluetooth line and the lyrics is otherwise empty. */
#define APP_DISPLAY_PLAYER_TITLE_Y    64u
/* the lyric rows. a line the module sends can be wider than the glass, and it is
   wrapped across these two rather than slid through one of them: a line that
   fits sits in the lower row, which is where a single line has always sat, and
   one that does not puts its head in the row above. */
#define APP_DISPLAY_LYRIC_Y1          88u
#define APP_DISPLAY_LYRIC_Y2         104u
#define APP_DISPLAY_LYRIC_H          (2u * APP_FONT_HEIGHT)
#define APP_DISPLAY_PLAYER_BOTTOM_Y  224u
/* the bluetooth state line sits directly under the top band. nothing else uses
   that row, so the empty space between the top band and the lyrics pays for it
   without moving anything. */
#define APP_DISPLAY_PLAYER_BT_Y      (APP_DISPLAY_PLAYER_TOP_Y + APP_FONT_HEIGHT)

/* the volume bar in the bottom band: after the label, before the number */
#define APP_DISPLAY_PLAYER_BAR_X      52u
#define APP_DISPLAY_PLAYER_BAR_W     224u
#define APP_DISPLAY_PLAYER_BAR_H       8u
/* the bar is thinner than the band, so it sits centred in it */
#define APP_DISPLAY_PLAYER_BAR_Y      (APP_DISPLAY_PLAYER_BOTTOM_Y + 4u)

/* the window the number lives in, right aligned. it is cleared on its own
   rather than with the whole band - the label and the empty row around the
   bar never change, and on a volume detent they were most of the pixels. the
   window is wide enough for the three digits of "100". */
#define APP_DISPLAY_PLAYER_NUM_W      32u
#define APP_DISPLAY_PLAYER_NUM_X      ((uint16_t)APP_LCD_WIDTH - 4u - APP_DISPLAY_PLAYER_NUM_W)

/* the track progress bar, one row above the volume band: x 4..315, y 208..215 */
#define APP_DISPLAY_PLAYER_PROG_X      4u
#define APP_DISPLAY_PLAYER_PROG_Y    208u
#define APP_DISPLAY_PLAYER_PROG_W    312u
#define APP_DISPLAY_PLAYER_PROG_H      8u

/* the top band carries three groups: the input mode, the two equalisers, and
   the pack. the pack group is two pieces of its own: a level bar and the
   percentage text beside it. the text keeps the slot cache it always had and
   the bar keeps a percentage cache, so neither paints over the other.

   the widths are the widest each piece can be asked to show: four hanzi for a
   mode label (68), "EQ:" plus a two-hanzi bluetooth curve, a plus sign and a
   four-hanzi amplifier preset with a digit (136), the pack bar (64), and
   "100%" for the pack text (32), which ends four pixels short of the right
   edge. */
#define APP_DISPLAY_PLAYER_MODE_X     4u
#define APP_DISPLAY_PLAYER_MODE_W    68u
#define APP_DISPLAY_PLAYER_EQ_X      76u
#define APP_DISPLAY_PLAYER_EQ_W     136u

/* the pack bar sits in the top band between the equalisers and the number.
   eight pixels tall inside a sixteen pixel row, like the volume bar in the
   bottom band. the whole lit run is one colour chosen from the level - red at
   empty, through amber, to green at full - over a dim track inside a one pixel
   frame. the run length shows the level as well. */
#define APP_DISPLAY_PLAYER_BATT_X   216u
#define APP_DISPLAY_PLAYER_BATT_Y     4u
#define APP_DISPLAY_PLAYER_BATT_W    64u
#define APP_DISPLAY_PLAYER_BATT_H     8u
/* the unfilled track, the same dim grey the progress bar uses */
#define APP_DISPLAY_PLAYER_BATT_TRACK 0x4208u
/* the one pixel outline around the bar */
#define APP_DISPLAY_PLAYER_BATT_FRAME APP_LCD_WHITE

#define APP_DISPLAY_PLAYER_PACK_X   284u
#define APP_DISPLAY_PLAYER_PACK_W    32u

/* the bluetooth row is two slots for the same reason: the module's own state
   with its signal strength on the left, and the knob's track marker on the
   right. the marker does not depend on the bluetooth state, so leaving the
   bluetooth input wipes the state slot and leaves the marker where it is. */
#define APP_DISPLAY_PLAYER_BTS_X      4u
#define APP_DISPLAY_PLAYER_BTS_W    164u
#define APP_DISPLAY_PLAYER_TRK_X    284u
#define APP_DISPLAY_PLAYER_TRK_W     32u

/* how much text each of those slots can hold. utf-8 is three bytes per hanzi
   against gbk's two, which is why a four hanzi label needs more than four. */
#define APP_DISPLAY_PLAYER_MODE_BYTES  16u   /* 4 hanzi + terminator        */
#define APP_DISPLAY_PLAYER_EQ_BYTES    32u   /* "EQ:" + 2 preset names      */
#define APP_DISPLAY_PLAYER_PACK_BYTES   8u   /* "100%"                      */
#define APP_DISPLAY_PLAYER_BTS_BYTES   40u   /* 4 hanzi + " -127 dBm"       */
#define APP_DISPLAY_PLAYER_TRK_BYTES    8u   /* 2 hanzi + terminator        */
#define APP_DISPLAY_PLAYER_NUM_BYTES     8u

/* how much of a lyric row one line may use: four pixels short of either edge,
   the margin the rest of the screen keeps. */
#define APP_DISPLAY_LYRIC_MAX_W        312u
/* one wrapped line's worth of utf-8. the module's own buffer is 128 bytes and a
   full row is twenty hanzi, so 64 bytes is a row and a half - the second line of
   a wrapped pair is bounded by this and by the width, whichever comes first. */
#define APP_DISPLAY_LYRIC_BYTES         64u

/* echo every frame to usart1 as text.

   this is the bring-up aid that lets the menu be read without a working
   display, and it is off now that the panel is up. at 115200 a menu line is
   about 2.6 ms of blocking uart - more than the line itself costs to draw - and
   the volume line would print on every detent, so leaving it in puts a floor
   under the refresh rate that has nothing to do with the panel. set this to 1
   when the glass and the trace have to be compared again. */
#define APP_DISPLAY_TRACE   0

/* the labels only this screen says. the mode and the EQ labels arrive in the
   frame - these are the words that belong to the layout itself.

   same rule as the rest of the file: written as gbk byte escapes so no
   non-ascii ever reaches the source, and each run of escapes is ended by the
   closing quote or the next backslash so the greedy \x escape cannot swallow
   what follows. read the comment beside each one for what it says. */
/* xuan qu : picking tracks */
#define APP_DISPLAY_TEXT_TRACK    "\xe9\x80\x89\xe6\x9b\xb2"
/* yin liang : volume */
#define APP_DISPLAY_TEXT_VOLUME   "\xe9\x9f\xb3\xe9\x87\x8f"
/* the label in front of the bluetooth curve. ascii on purpose: it is a symbol
   rather than a word, and it keeps the line narrow. */
#define APP_DISPLAY_TEXT_EQ       "EQ"

/* the bluetooth link states, one per code app_bt_status() reports. these are
   the words the screen says, so they are kept here rather than in the driver -
   app_bt.c deals in numbers. */
/* wei jiu xu : not ready */
#define APP_DISPLAY_TEXT_BT_NOT_READY     "\xe6\x9c\xaa\xe5\xb0\xb1\xe7\xbb\xaa"
/* yi guan bi : off */
#define APP_DISPLAY_TEXT_BT_OFF           "\xe5\xb7\xb2\xe5\x85\xb3\xe9\x97\xad"
/* chu shi hua : initialising */
#define APP_DISPLAY_TEXT_BT_INIT          "\xe5\x88\x9d\xe5\xa7\x8b\xe5\x8c\x96"
/* wei lian jie : disconnected */
#define APP_DISPLAY_TEXT_BT_DISCONNECTED  "\xe6\x9c\xaa\xe8\xbf\x9e\xe6\x8e\xa5"
/* sao miao zhong : scanning */
#define APP_DISPLAY_TEXT_BT_SCANNING      "\xe6\x89\xab\xe6\x8f\x8f\xe4\xb8\xad"
/* duan kai zhong : disconnecting */
#define APP_DISPLAY_TEXT_BT_DISCONNECTING "\xe6\x96\xad\xe5\xbc\x80\xe4\xb8\xad"
/* lian jie zhong : connecting */
#define APP_DISPLAY_TEXT_BT_CONNECTING    "\xe8\xbf\x9e\xe6\x8e\xa5\xe4\xb8\xad"
/* yi lian jie : connected */
#define APP_DISPLAY_TEXT_BT_CONNECTED     "\xe5\xb7\xb2\xe8\xbf\x9e\xe6\x8e\xa5"
/* bo fang zhong : playing */
#define APP_DISPLAY_TEXT_BT_PLAYING       "\xe6\x92\xad\xe6\x94\xbe\xe4\xb8\xad"
/* lai dian : incoming call */
#define APP_DISPLAY_TEXT_BT_INCOMING      "\xe6\x9d\xa5\xe7\x94\xb5"
/* hu chu : outgoing call */
#define APP_DISPLAY_TEXT_BT_OUTGOING      "\xe5\x91\xbc\xe5\x87\xba"
/* tong hua zhong : in call */
#define APP_DISPLAY_TEXT_BT_IN_CALL       "\xe9\x80\x9a\xe8\xaf\x9d\xe4\xb8\xad"
/* wei zhi : unknown */
#define APP_DISPLAY_TEXT_BT_UNKNOWN       "\xe6\x9c\xaa\xe7\x9f\xa5"
/* add user code end private define */

/* private macro -------------------------------------------------------------*/
/* add user code begin private macro */

/* add user code end private macro */

/* private variables ---------------------------------------------------------*/
/* add user code begin private variables */

/* where the last line landed and how wide it was, so that the band only has to
   be wiped when that moves - see the note in app_display_refresh(). the width
   starts at the whole screen, which makes the first frame wipe the lot and so
   clear whatever the boot or the initialisation left on the glass. */
static uint16_t line_x = 0u;
static uint16_t line_w = (uint16_t)APP_LCD_WIDTH;

/* the line the menu last put on the glass, and whether it is still there.

   the same line comes back for two reasons: the knob is turned on a book with
   one page, and the value it is showing is set to what it already holds.
   redrawing it costs a full glyph row for no change, and on a fast spin that is
   most of what the detents spend their time on. the comparison is by text, not
   by view fields, because the text is exactly what reaches the glass. */
static char    menu_line[APP_DISPLAY_LINE_BYTES];
static uint8_t menu_line_valid;

/* which of the two screens is on the glass. the panel is one surface shared by
   two screens and each keeps its own idea of what is already drawn, so a
   switch has to be noticed by both - see the clear at the top of each of them.
   0 = the menu, 1 = the now-playing screen. */
static uint8_t screen_is_player = 0u;

/* what each slot of the two upper rows last showed, as the text that went on
   the glass. a slot whose text has not moved is not repainted at all, which is
   what makes the five things on these rows independent of each other.

   an empty string means "nothing is on the glass", which is what forces the
   first paint of a visit - the same trick the menu's line cache uses, and the
   reason there is no separate valid flag to keep in step with the clear. */
static char player_top_mode[APP_DISPLAY_PLAYER_MODE_BYTES];
static char player_top_eq[APP_DISPLAY_PLAYER_EQ_BYTES];
static char player_top_pack[APP_DISPLAY_PLAYER_PACK_BYTES];
static char player_bt_state[APP_DISPLAY_PLAYER_BTS_BYTES];
static char player_bt_track[APP_DISPLAY_PLAYER_TRK_BYTES];

/* the lyric generation and the volume last painted. the lyric number starts
   somewhere the counter can never be, so the first frame always draws. */
static uint32_t player_lyric_version = 0xFFFFFFFFu;
static int16_t  player_volume = -1;

/* the digits of that volume as they are on the glass. the number is right
   aligned, so a detent that leaves the leading digits alone only has to
   repaint from the first digit that moved - and it moves one digit width, not
   the whole row. an empty string means "nothing is on the glass", which is
   what forces the full repaint the first time. */
static char     player_volume_num[APP_DISPLAY_PLAYER_NUM_BYTES];

/* the progress bar's last painted second, and the total it was drawn against.
   0xffff starts force the first frame to paint or clear the band. */
static uint16_t player_position_s = 0xFFFFu;
static uint16_t player_duration_s = 0xFFFFu;

/* the pack bar's last painted percentage and whether the reading behind it
   was known. 0xFF means the bar is not on the glass yet (first frame of a
   visit), which forces the dim track to be laid down. */
static uint8_t player_battery = 0xFFu;
static uint8_t player_battery_known = 0u;

/* the two lyric lines, wrapped out of whatever the module sent. built here
   rather than on the stack: the player frame is already the deepest call in the
   main loop, and the source line is 128 bytes of utf-8 that has to come apart on
   character boundaries.

   there is no offset, hold or rewind any more. the marquee that used to slide a
   long line through one row is gone - a lyric that moves is a lyric the reader
   has to wait for, and the wrap below shows the whole line at once instead. */
static char player_lyric_line1[APP_DISPLAY_LYRIC_BYTES];
static char player_lyric_line2[APP_DISPLAY_LYRIC_BYTES];

/* the title's own version. the text lives in the bluetooth driver and is
   rewritten in place, so the number is the only thing worth comparing. */
static uint32_t player_title_version = 0xFFFFFFFFu;

/* the bluetooth row's slots are cached as text as well - see the note above.
   the state slot's text carries the signal strength, so a strength that moves
   without the state changing is still a change, and one that moves while the
   state is not showing a number is not. */

/* add user code end private variables */

/* private function prototypes --------------------------------------------*/
/* add user code begin function prototypes */
static uint8_t app_display_text_eq(const char *a, const char *b);
static void app_display_player_leave(void);
static void app_display_player_paint_slot(uint16_t x, uint16_t y, uint16_t w,
                                          uint8_t right, const char *text,
                                          char *cache, uint16_t size);
static void app_display_player_paint_top(const app_display_player_type *view);
static void     app_display_player_clear_lyric(void);
static uint8_t app_display_lyric_char(const char *text, uint8_t *wide);
static uint16_t app_display_lyric_take(const char *text, char *out,
                                       uint16_t size, uint16_t width);
static void app_display_player_paint_lyric(const char *text);
static void app_display_player_paint_volume(const app_display_player_type *view);
static void app_display_player_paint_bt(const app_display_player_type *view);
static void app_display_player_paint_title(const app_display_player_type *view);
static void app_display_player_paint_progress(const app_display_player_type *view);
static void app_display_player_paint_battery(const app_display_player_type *view);
static uint16_t app_display_player_batt_color(uint8_t percent);
/* add user code end function prototypes */

/* private user code ---------------------------------------------------------*/
/* add user code begin 1 */

/**
  * @brief  compare two strings
  * @param  a, b: the strings
  * @retval 1 when they are equal
  * @note   this file does not include <string.h>, for the same reason app_bt.c
  *         does not: one comparison does not justify dragging the library in.
  */
static uint8_t app_display_text_eq(const char *a, const char *b)
{
  while((*a != '\0') && (*a == *b))
  {
    a++;
    b++;
  }

  return (*a == *b) ? 1u : 0u;
}

/**
  * @brief  take the panel back from the now-playing screen
  * @param  none
  * @retval none
  * @note   the two screens share one panel and each keeps its own idea of what
  *         is already drawn, so a switch has to be noticed by both of them or
  *         the one arriving draws over stale assumptions.
  *
  *         the menu's assumption is the sharp one. it keeps the geometry of the
  *         single line it drew last, and repaints only when that moves - so if
  *         the now-playing screen has been on the glass and the cache is left
  *         alone, the first menu frame after the switch will match, skip its
  *         wipe, and draw its one line on top of bands that are still there.
  *
  *         the cost is one whole panel paint, and it is paid once per switch of
  *         layers - a key press, never a knob detent. */
static void app_display_player_leave(void)
{
  if(screen_is_player == 0u) return;

  app_lcd_clear(APP_LCD_BLACK);

  /* the width deliberately starts back at the whole screen, which is the same
     state a fresh boot leaves it in - the first frame then wipes the lot, which
     is exactly what is wanted here */
  line_x = 0u;
  line_w = (uint16_t)APP_LCD_WIDTH;

  /* the panel was just wiped, so the line the menu thinks is on it is gone */
  menu_line_valid = 0u;

  screen_is_player = 0u;
}

/**
  * @brief  paint one slot of a band, and only if its text has moved
  * @param  x, y: the slot's top left corner
  * @param  w: the slot's width, which is also how much gets cleared
  * @param  right: 1 to right align the text inside the slot, 0 to left align
  * @param  text: what the slot should say, "" to clear it
  * @param  cache: what the slot said last, updated here
  * @param  size: the cache's size, terminator included
  * @retval none
  * @note   the slot is cleared over its whole width and then the text is drawn,
  *         so a text that got shorter leaves nothing behind and a slot that
  *         goes empty is wiped rather than left showing the last thing.
  *
  *         the compare is against the text that went on the glass, not against
  *         the fields it came from. that is what makes a field that moves
  *         without changing the words - a signal strength in a state that does
  *         not show one, say - cost nothing.
  */
static void app_display_player_paint_slot(uint16_t x, uint16_t y, uint16_t w,
                                          uint8_t right, const char *text,
                                          char *cache, uint16_t size)
{
  uint16_t i;
  uint16_t tx;
  uint16_t tw;

  if(app_display_text_eq(cache, text) != 0u) return;

  app_lcd_fill_rect(x, y, w, APP_FONT_HEIGHT, APP_LCD_BLACK);

  if(text[0] != '\0')
  {
    tw = app_font_width(text);
    if(tw > w) tw = w;

    tx = (right != 0u) ? (uint16_t)(x + w - tw) : x;

    app_font_draw(tx, y, text, APP_LCD_WHITE, APP_LCD_BLACK);
  }

  for(i = 0u; (i < (uint16_t)(size - 1u)) && (text[i] != '\0'); i++)
  {
    cache[i] = text[i];
  }
  cache[i] = '\0';
}

/**
  * @brief  paint the top band: mode, equalisers, pack - each on its own
  * @param  view: the frame
  * @retval none
  * @note   three slots, three caches, three decisions. the pack reading arrives
  *         once a second and the equalisers change on a key press or when the
  *         phone moves its own curve, so wiping the row for any of them meant
  *         repainting the others for nothing. the mode label used to sit
  *         immediately before the equalisers; it now has a slot of its own, so
  *         the equalisers start at a fixed place whatever the label's length.
  */
static void app_display_player_paint_top(const app_display_player_type *view)
{
  char mode[APP_DISPLAY_PLAYER_MODE_BYTES];
  char eq[APP_DISPLAY_PLAYER_EQ_BYTES];
  char pack[APP_DISPLAY_PLAYER_PACK_BYTES];

  /* the input mode. a missing label is "--" rather than a gap, so the slot
     never looks like it failed to draw. */
  sprintf(mode, "%s", (view->mode != NULL) ? view->mode : "--");

  /* both equalisers, bluetooth first: they act on different chips and the menu
     presents them as siblings, so the screen shows them the same way. a missing
     side is still printed, as "--", so the "+" never drifts. */
  sprintf(eq, "%s:%s+%s", APP_DISPLAY_TEXT_EQ,
          (view->eq != NULL) ? view->eq : "--",
          (view->amp_eq != NULL) ? view->amp_eq : "--");

  /* an unread pack and an empty one are different things, and on this screen
     the difference matters: one means the reading has not landed yet, the other
     means the unit is about to stop. they must not both come out as 0. */
  if(view->battery_known == 0u)
  {
    sprintf(pack, "--%%");
  }
  else
  {
    sprintf(pack, "%u%%", (unsigned int)view->battery);
  }

  app_display_player_paint_slot(APP_DISPLAY_PLAYER_MODE_X,
                                APP_DISPLAY_PLAYER_TOP_Y,
                                APP_DISPLAY_PLAYER_MODE_W, 0u, mode,
                                player_top_mode, APP_DISPLAY_PLAYER_MODE_BYTES);

  app_display_player_paint_slot(APP_DISPLAY_PLAYER_EQ_X,
                                APP_DISPLAY_PLAYER_TOP_Y,
                                APP_DISPLAY_PLAYER_EQ_W, 0u, eq,
                                player_top_eq, APP_DISPLAY_PLAYER_EQ_BYTES);

  app_display_player_paint_slot(APP_DISPLAY_PLAYER_PACK_X,
                                APP_DISPLAY_PLAYER_TOP_Y,
                                APP_DISPLAY_PLAYER_PACK_W, 1u, pack,
                                player_top_pack, APP_DISPLAY_PLAYER_PACK_BYTES);
}

/**
  * @brief  the colour of the pack bar for a level
  * @param  percent: 0..100
  * @retval the rgb565 colour, red at empty through amber to green at full
  * @note   the whole lit run takes this one colour, so the colour moves with
  *         the level instead of being fixed to a position. the run length still
  *         shows the level as well.
  */
static uint16_t app_display_player_batt_color(uint8_t percent)
{
  uint32_t pos;
  uint32_t r;
  uint32_t g;

  if(percent > 100u) percent = 100u;

  pos = (uint32_t)percent * 10u;

  if(pos < 500u)
  {
    r = 255u;
    g = (pos * 510u) / 1000u;
  }
  else
  {
    r = ((1000u - pos) * 510u) / 1000u;
    g = 255u;
  }

  return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5));
}

/**
  * @brief  paint the pack bar in the top band
  * @param  view: the frame
  * @retval none
  * @note   the frame and the dim track are laid down on the first frame of a
  *         visit. the lit run is one solid colour for the whole run, chosen
  *         from the percentage; because the colour is part of the level, a
  *         move repaints the interior - the lit run in the new colour, the
  *         rest back to the track colour - while the frame is left alone. an
  *         unknown reading draws the empty track and nothing else; the number
  *         slot beside it says "--%" through its own cache.
  */
static void app_display_player_paint_battery(const app_display_player_type *view)
{
  uint16_t fill;
  uint8_t  pct;

  pct = view->battery;
  if(pct > 100u) pct = 100u;

  if(player_battery == 0xFFu)
  {
    /* first frame of the visit: the frame, one pixel around the bar, then
       the whole track dim inside it */
    app_lcd_fill_rect((uint16_t)(APP_DISPLAY_PLAYER_BATT_X - 1u),
                      (uint16_t)(APP_DISPLAY_PLAYER_BATT_Y - 1u),
                      (uint16_t)(APP_DISPLAY_PLAYER_BATT_W + 2u), 1u,
                      APP_DISPLAY_PLAYER_BATT_FRAME);
    app_lcd_fill_rect((uint16_t)(APP_DISPLAY_PLAYER_BATT_X - 1u),
                      (uint16_t)(APP_DISPLAY_PLAYER_BATT_Y + APP_DISPLAY_PLAYER_BATT_H),
                      (uint16_t)(APP_DISPLAY_PLAYER_BATT_W + 2u), 1u,
                      APP_DISPLAY_PLAYER_BATT_FRAME);
    app_lcd_fill_rect((uint16_t)(APP_DISPLAY_PLAYER_BATT_X - 1u),
                      APP_DISPLAY_PLAYER_BATT_Y, 1u,
                      APP_DISPLAY_PLAYER_BATT_H, APP_DISPLAY_PLAYER_BATT_FRAME);
    app_lcd_fill_rect((uint16_t)(APP_DISPLAY_PLAYER_BATT_X + APP_DISPLAY_PLAYER_BATT_W),
                      APP_DISPLAY_PLAYER_BATT_Y, 1u,
                      APP_DISPLAY_PLAYER_BATT_H, APP_DISPLAY_PLAYER_BATT_FRAME);

    app_lcd_fill_rect(APP_DISPLAY_PLAYER_BATT_X, APP_DISPLAY_PLAYER_BATT_Y,
                      APP_DISPLAY_PLAYER_BATT_W, APP_DISPLAY_PLAYER_BATT_H,
                      APP_DISPLAY_PLAYER_BATT_TRACK);
  }

  if(view->battery_known == 0u)
  {
    /* unknown: the empty track. if a real reading was on the glass before,
       wipe the run it left; on the first frame the track is already there. */
    if((player_battery != 0xFFu) && (player_battery_known != 0u))
    {
      app_lcd_fill_rect(APP_DISPLAY_PLAYER_BATT_X, APP_DISPLAY_PLAYER_BATT_Y,
                        APP_DISPLAY_PLAYER_BATT_W, APP_DISPLAY_PLAYER_BATT_H,
                        APP_DISPLAY_PLAYER_BATT_TRACK);
    }

    player_battery = 0u;
    player_battery_known = 0u;
    return;
  }

  fill = (uint16_t)(((uint32_t)pct * APP_DISPLAY_PLAYER_BATT_W) / 100u);

  if(fill != 0u)
  {
    app_lcd_fill_rect(APP_DISPLAY_PLAYER_BATT_X, APP_DISPLAY_PLAYER_BATT_Y,
                      fill, APP_DISPLAY_PLAYER_BATT_H,
                      app_display_player_batt_color(pct));
  }

  if(fill < (uint16_t)APP_DISPLAY_PLAYER_BATT_W)
  {
    app_lcd_fill_rect((uint16_t)(APP_DISPLAY_PLAYER_BATT_X + fill),
                      APP_DISPLAY_PLAYER_BATT_Y,
                      (uint16_t)(APP_DISPLAY_PLAYER_BATT_W - fill),
                      APP_DISPLAY_PLAYER_BATT_H, APP_DISPLAY_PLAYER_BATT_TRACK);
  }

  player_battery = pct;
  player_battery_known = 1u;
}

/**
  * @brief  paint the bluetooth row: state and signal on the left, knob marker
  *         on the right
  * @param  view: the frame
  * @retval none
  * @note   two slots, so the two move alone. the signal strength is polled every
  *         couple of seconds and used to take the whole row with it; it is now
  *         part of the state slot's text, so a strength that changes the number
  *         repaints the slot and nothing else does.
  *
  *         the state slot is only filled while the selected input is bluetooth.
  *         leaving that mode wipes the slot rather than leaving the last state
  *         frozen on the glass - a bluetooth state means nothing in usb, sd or
  *         aux - and the marker slot, which does not depend on it, is left
  *         alone.
  */
static void app_display_player_paint_bt(const app_display_player_type *view)
{
  const char *text = APP_DISPLAY_TEXT_BT_UNKNOWN;
  char        state[APP_DISPLAY_PLAYER_BTS_BYTES];
  char        track[APP_DISPLAY_PLAYER_TRK_BYTES];

  if(view->bt_show == 0u)
  {
    state[0] = '\0';
  }
  else if(view->bt_ready == 0u)
  {
    sprintf(state, "%s", APP_DISPLAY_TEXT_BT_NOT_READY);
  }
  else
  {
    switch(view->bt_status)
    {
      case 0u:  text = APP_DISPLAY_TEXT_BT_OFF;           break;
      case 1u:  text = APP_DISPLAY_TEXT_BT_INIT;          break;
      case 2u:  text = APP_DISPLAY_TEXT_BT_DISCONNECTED;  break;
      case 3u:  text = APP_DISPLAY_TEXT_BT_SCANNING;      break;
      case 4u:  text = APP_DISPLAY_TEXT_BT_DISCONNECTING; break;
      case 5u:  text = APP_DISPLAY_TEXT_BT_CONNECTING;    break;
      case 6u:  text = APP_DISPLAY_TEXT_BT_CONNECTED;     break;
      case 7u:  text = APP_DISPLAY_TEXT_BT_PLAYING;       break;
      case 8u:  text = APP_DISPLAY_TEXT_BT_INCOMING;      break;
      case 9u:  text = APP_DISPLAY_TEXT_BT_OUTGOING;      break;
      case 10u: text = APP_DISPLAY_TEXT_BT_IN_CALL;       break;
      default:  text = APP_DISPLAY_TEXT_BT_UNKNOWN;       break;
    }

    /* the strength rides along only in the two states where it means something.
       in the others the module's answer is its "no link" sentinel, which is not
       worth a number on the glass. */
    if((view->bt_rssi_valid != 0u) &&
       ((view->bt_status == 6u) || (view->bt_status == 7u)))
    {
      sprintf(state, "%s %d dBm", text, (int)view->bt_rssi);
    }
    else
    {
      sprintf(state, "%s", text);
    }
  }

  /* the track marker, right aligned under the battery: one row for each of the
     two things the user changes without looking away. */
  sprintf(track, "%s", (view->track_mode != 0u) ? APP_DISPLAY_TEXT_TRACK : "");

  app_display_player_paint_slot(APP_DISPLAY_PLAYER_BTS_X,
                                APP_DISPLAY_PLAYER_BT_Y,
                                APP_DISPLAY_PLAYER_BTS_W, 0u, state,
                                player_bt_state, APP_DISPLAY_PLAYER_BTS_BYTES);

  app_display_player_paint_slot(APP_DISPLAY_PLAYER_TRK_X,
                                APP_DISPLAY_PLAYER_BT_Y,
                                APP_DISPLAY_PLAYER_TRK_W, 1u, track,
                                player_bt_track, APP_DISPLAY_PLAYER_TRK_BYTES);
}

/**
  * @brief  paint the track title
  * @param  view: the frame
  * @retval none
  * @note   one row, centred, in the empty space above the lyrics. nothing is
  *         drawn when there is no title - the band is cleared, which is the
  *         state before the first <QM> block arrives.
  *
  *         the version is what says a new track started. the text itself is
  *         rewritten in place in the bluetooth driver, so its pointer cannot
  *         be compared and comparing the string would drag <string.h> in.
  */
static void app_display_player_paint_title(const app_display_player_type *view)
{
  uint16_t w;
  uint16_t x;

  app_lcd_fill_rect(0u, APP_DISPLAY_PLAYER_TITLE_Y, (uint16_t)APP_LCD_WIDTH,
                    APP_FONT_HEIGHT, APP_LCD_BLACK);

  if(view->title == NULL) return;

  w = app_font_width(view->title);
  if(w > (uint16_t)APP_LCD_WIDTH) w = (uint16_t)APP_LCD_WIDTH;

  x = (uint16_t)(((uint16_t)APP_LCD_WIDTH - w) / 2u);

  app_font_draw(x, APP_DISPLAY_PLAYER_TITLE_Y, view->title,
                APP_LCD_WHITE, APP_LCD_BLACK);
}

/**
  * @brief  both lyric rows, black
  * @param  none
  * @retval none
  * @note   two rows, always together. a line that shrinks from two rows to one
  *         has to leave nothing behind in the upper one, and a line that goes
  *         away entirely has to clear both.
  */
static void app_display_player_clear_lyric(void)
{
  app_lcd_fill_rect(0u, APP_DISPLAY_LYRIC_Y1, (uint16_t)APP_LCD_WIDTH,
                    APP_DISPLAY_LYRIC_H, APP_LCD_BLACK);
}

/**
  * @brief  one utf-8 character: how many bytes it is and how wide it draws
  * @param  text: the character, at least one byte of it
  * @param  wide: its width in pixels, written here
  * @retval its length in bytes
  * @note   the same rule app_font_width() and app_font_draw() lay a line out
  *         with - one byte is ascii and narrow, anything longer is a hanzi and
  *         wide. the two have to agree, or a line cut for one row would not
  *         actually fit the row it was cut for.
  */
static uint8_t app_display_lyric_char(const char *text, uint8_t *wide)
{
  uint8_t len = 1u;
  uint8_t b   = (uint8_t)text[0];

  if((b & 0xE0u) == 0xC0u)      len = 2u;
  else if((b & 0xF0u) == 0xE0u) len = 3u;
  else if((b & 0xF8u) == 0xF0u) len = 4u;

  *wide = (len == 1u) ? APP_FONT_NARROW : APP_FONT_WIDE;

  return len;
}

/**
  * @brief  take as much of a lyric as fits one row
  * @param  text: what is left of the line
  * @param  out: built here, terminated
  * @param  size: out's size, terminator included
  * @param  width: the row's usable width, in pixels
  * @retval how many bytes of text were taken
  * @note   the cut lands on a character boundary, so no half a hanzi is ever
  *         left at the end of a row, and it stops at the width or at the buffer
  *         - whichever comes first.
  */
static uint16_t app_display_lyric_take(const char *text, char *out,
                                       uint16_t size, uint16_t width)
{
  uint16_t used = 0u;
  uint16_t i    = 0u;
  uint16_t n    = 0u;
  uint8_t  j;
  uint8_t  wide;
  uint8_t  len;

  while(text[i] != '\0')
  {
    len = app_display_lyric_char(&text[i], &wide);

    if((uint16_t)(used + wide) > width) break;
    if((uint16_t)(n + len) >= size)     break;

    for(j = 0u; j < len; j++)
    {
      out[n] = text[i];
      n++;
      i++;
    }

    used = (uint16_t)(used + wide);
  }

  out[n] = '\0';

  return i;
}

/**
  * @brief  paint the lyric rows
  * @param  text: the line the module sent, or NULL for nothing
  * @retval none
  * @note   TWO ROWS, NO SCROLLING. the module pushes the line being sung and the
  *         line before it is not shown, so a row is never behind the music - but
  *         a line can be wider than the glass, and cutting it at the edge loses
  *         the end of the sentence while sliding it through made the reader wait
  *         for the words to arrive. so it is wrapped instead.
  *
  *         a line that fits sits in the lower row, which is where a single line
  *         has always sat, and one that does not puts its head in the row above
  *         and the rest in the lower one. both rows are cleared first, so a line
  *         that shrinks back to one leaves nothing behind.
  *
  *         a line longer than two rows is cut at the second. the module sends one
  *         sung line at a time and its buffer is 128 bytes, so this needs a line
  *         of more than forty hanzi to happen at all.
  */
static void app_display_player_paint_lyric(const char *text)
{
  uint16_t taken;
  uint16_t w;
  uint16_t x;

  app_display_player_clear_lyric();

  if(text == NULL) return;

  taken = app_display_lyric_take(text, player_lyric_line1,
                                 APP_DISPLAY_LYRIC_BYTES,
                                 APP_DISPLAY_LYRIC_MAX_W);

  if(text[taken] == '\0')
  {
    /* it all fit: the lower row, centred, exactly where it has always been */
    w = app_font_width(player_lyric_line1);
    if(w > APP_DISPLAY_LYRIC_MAX_W) w = APP_DISPLAY_LYRIC_MAX_W;
    x = (uint16_t)(((uint16_t)APP_LCD_WIDTH - w) / 2u);

    app_font_draw((int16_t)x, APP_DISPLAY_LYRIC_Y2, player_lyric_line1,
                  APP_LCD_WHITE, APP_LCD_BLACK);

    return;
  }

  /* wrapped: head above, tail below, each centred in its own row */
  w = app_font_width(player_lyric_line1);
  if(w > APP_DISPLAY_LYRIC_MAX_W) w = APP_DISPLAY_LYRIC_MAX_W;
  x = (uint16_t)(((uint16_t)APP_LCD_WIDTH - w) / 2u);

  app_font_draw((int16_t)x, APP_DISPLAY_LYRIC_Y1, player_lyric_line1,
                APP_LCD_WHITE, APP_LCD_BLACK);

  (void)app_display_lyric_take(&text[taken], player_lyric_line2,
                               APP_DISPLAY_LYRIC_BYTES,
                               APP_DISPLAY_LYRIC_MAX_W);

  w = app_font_width(player_lyric_line2);
  if(w > APP_DISPLAY_LYRIC_MAX_W) w = APP_DISPLAY_LYRIC_MAX_W;
  x = (uint16_t)(((uint16_t)APP_LCD_WIDTH - w) / 2u);

  app_font_draw((int16_t)x, APP_DISPLAY_LYRIC_Y2, player_lyric_line2,
                APP_LCD_WHITE, APP_LCD_BLACK);
}

/**
  * @brief  paint the bottom band
  * @param  view: the frame
  * @retval none
  * @note   a bar rather than a number alone, because this is the one number on
  *         the screen that is turned rather than read - the point of it is to
  *         see it move under the fingers, and that reads better as length than
  *         as digits. the number is kept beside it for when it is read.
  *
  *         only the first paint of a visit covers the whole band. after that a
  *         detent touches two things and nothing else:
  *           - the bar grows or shrinks by the run of pixels the new level adds
  *             or drops, which is two or three of them - one detent is one
  *             percent of a 224 pixel track. turning up extends the white run to
  *             the right, turning down blacks the run it gave back on the left;
  *           - the number repaints from the first digit that moved, because it
  *             is right aligned and the digits before that one have not gone
  *             anywhere. the digit count itself changing - 9 to 10, 99 to 100 -
  *             moves every digit, so that one case repaints the window.
  */
static void app_display_player_paint_volume(const app_display_player_type *view)
{
  char     num[APP_DISPLAY_PLAYER_NUM_BYTES];
  uint16_t w;
  uint16_t fill;
  uint16_t old_fill;
  uint16_t k;
  uint16_t x0;      /* where the clear starts */
  uint16_t x_draw;  /* where the digits start, which is not the same place */
  int16_t  v = view->volume;
  int16_t  old = player_volume;

  if(v < 0)                 v = 0;
  if(v > APP_UI_VOLUME_MAX) v = APP_UI_VOLUME_MAX;

  if(old < 0)
  {
    /* the player caches -1 for "this band is not on the glass yet", so this is
       the frame that has to put the label there as well */
    app_lcd_fill_rect(0u, APP_DISPLAY_PLAYER_BOTTOM_Y,
                      (uint16_t)APP_LCD_WIDTH, APP_FONT_HEIGHT, APP_LCD_BLACK);

    app_font_draw(4u, APP_DISPLAY_PLAYER_BOTTOM_Y,
                  APP_DISPLAY_TEXT_VOLUME, APP_LCD_WHITE, APP_LCD_BLACK);
  }

  /* the bar: the run between where it was and where it is now. on the first
     paint that run is the whole fill, because the band started black. */
  fill = (uint16_t)(((uint32_t)v * APP_DISPLAY_PLAYER_BAR_W) /
                    (uint32_t)APP_UI_VOLUME_MAX);
  old_fill = (old < 0) ? 0u
                       : (uint16_t)(((uint32_t)old * APP_DISPLAY_PLAYER_BAR_W) /
                                    (uint32_t)APP_UI_VOLUME_MAX);

  if(fill > old_fill)
  {
    app_lcd_fill_rect((uint16_t)(APP_DISPLAY_PLAYER_BAR_X + old_fill),
                      APP_DISPLAY_PLAYER_BAR_Y,
                      (uint16_t)(fill - old_fill),
                      APP_DISPLAY_PLAYER_BAR_H, APP_LCD_WHITE);
  }
  else if(fill < old_fill)
  {
    app_lcd_fill_rect((uint16_t)(APP_DISPLAY_PLAYER_BAR_X + fill),
                      APP_DISPLAY_PLAYER_BAR_Y,
                      (uint16_t)(old_fill - fill),
                      APP_DISPLAY_PLAYER_BAR_H, APP_LCD_BLACK);
  }

  sprintf(num, "%d", (int)v);
  w = app_font_width(num);

  /* two different origins, and they are not the same number. the clear has to
     start at the left edge of the window, because the widest number that can
     have been there starts eight pixels to the right of it; the draw has to
     start where the digits themselves sit, which is right aligned. using the
     clear origin for the draw puts the whole number that many pixels left and
     leaves a stray digit in front of it on the next detent - which is exactly
     what this split is here to prevent. */
  if((old < 0) || (app_font_width(player_volume_num) != w))
  {
    /* first paint, or the digit count moved - so every digit moved. clear the
       window and draw the whole number where it belongs. */
    k        = 0u;
    x0       = APP_DISPLAY_PLAYER_NUM_X;
    x_draw   = (uint16_t)(((uint16_t)APP_LCD_WIDTH - 4u) - w);
  }
  else
  {
    /* same digit count: the leading digits are still on the glass in place, so
       the clear and the draw both start at the first digit that moved. */
    k = 0u;
    while((num[k] != '\0') && (num[k] == player_volume_num[k])) k++;

    x_draw = (uint16_t)(((uint16_t)APP_LCD_WIDTH - 4u) - w +
                        (uint16_t)(k * APP_FONT_NARROW));
    x0     = x_draw;
  }

  app_lcd_fill_rect(x0, APP_DISPLAY_PLAYER_BOTTOM_Y,
                    (uint16_t)((APP_DISPLAY_PLAYER_NUM_X +
                                APP_DISPLAY_PLAYER_NUM_W) - x0),
                    APP_FONT_HEIGHT, APP_LCD_BLACK);

  app_font_draw(x_draw, APP_DISPLAY_PLAYER_BOTTOM_Y, &num[k],
                APP_LCD_WHITE, APP_LCD_BLACK);

  /* remember the digits that are on the glass now, so the next detent can tell
     which of them have moved */
  for(w = 0u; w < (uint16_t)APP_DISPLAY_PLAYER_NUM_BYTES; w++)
  {
    player_volume_num[w] = num[w];
    if(num[w] == '\0') break;
  }
}

/**
  * @brief  paint the track progress bar
  * @param  view: the frame
  * @retval none
  * @note   one row above the volume band. nothing is drawn until the module has
  *         reported the total (+TIME); the band is still cleared, so a track
  *         change wipes the previous bar even when the new length is not in yet.
  *
  *         the bar is 312 pixels for a whole track, so a second of a three
  *         minute song is under two pixels. that is why the cache is a second
  *         and not a frame: repainting it at the frame rate would buy nothing.
  */
static void app_display_player_paint_progress(const app_display_player_type *view)
{
  uint32_t fill;

  /* a dim track, always. an empty black band is invisible, which reads as
     "there is no progress bar" rather than "there is no length yet". */
  app_lcd_fill_rect(APP_DISPLAY_PLAYER_PROG_X, APP_DISPLAY_PLAYER_PROG_Y,
                    APP_DISPLAY_PLAYER_PROG_W, APP_DISPLAY_PLAYER_PROG_H,
                    0x4208u);

  if(view->duration_s == 0u) return;

  if(view->position_s >= view->duration_s)
  {
    fill = APP_DISPLAY_PLAYER_PROG_W;
  }
  else
  {
    fill = ((uint32_t)view->position_s * APP_DISPLAY_PLAYER_PROG_W) /
           (uint32_t)view->duration_s;
  }

  if(fill != 0u)
  {
    app_lcd_fill_rect(APP_DISPLAY_PLAYER_PROG_X, APP_DISPLAY_PLAYER_PROG_Y,
                      (uint16_t)fill, APP_DISPLAY_PLAYER_PROG_H, APP_LCD_WHITE);
  }
}

/* add user code end 1 */

/**
  * @brief  bring the screen up
  * @param  none
  * @retval none
  * @note   empty on purpose. this is where a panel reset and init sequence
  *         goes once there is a panel; see the note at the top of this file.
  */
void app_display_init(void)
{
  /* add user code begin app_display_init 0 */

  /* bring the panel up. it is a Z280IT010: 240x320, ili9341, 4 wire spi - see
     app_lcd.c for the sequence and for the note about the crossed data lines. */
  app_lcd_init();

  /* the frame memory holds whatever it powered up with, and everything drawn
     from here on is black on black until something writes to it - so start
     from a known screen. */
  app_lcd_clear(APP_LCD_BLACK);

  /* and the lyric rows on their own, once. the panel clear above has already
     wiped them, so this is not repairing anything: it is the one part of the
     screen the module writes into whenever it feels like it, and starting it
     from a known black pair of rows is worth saying out loud rather than
     inheriting from whatever the panel-wide clear happens to do. */
  app_display_player_clear_lyric();

  /* no probe follows the clear: app_lcd_init() already read the panel's id and
     printed it, and that read is the proof the bus works. the font rom probe
     stays retired, having settled what it was there to settle - the rom's tables
     are where the vendor's header says, and the wrong readings that started all
     this were the chip select bug. */

  /* the playing screen is what comes up next, and the panel has just been wiped
     for it - so say the glass is already its, or its first frame would pay for
     a second full clear and boot is slow enough already. if the layer ever comes
     up the other way round this is still safe: the menu would clear once and
     correct the flag on its way past. */
  screen_is_player = 1u;

  /* add user code end app_display_init 0 */

  /* add user code begin app_display_init 1 */

  /* add user code end app_display_init 1 */
}

/**
  * @brief  turn a frame into the one line the panel shows
  * @param  view: the frame
  * @param  line: where to build it, APP_DISPLAY_LINE_BYTES big
  * @retval none
  * @note   the same string goes to the serial trace, so what the screen says and
  *         what the trace says cannot drift apart while the display is being
  *         brought up.
  *
  *         the markers: a leading ">" means the value is being adjusted rather
  *         than merely shown, and a trailing "*" on a button row means that is
  *         the mode in force. they sit at opposite ends so the two cannot be
  *         confused for each other.
  */
static void app_display_build_line(const app_display_view_type *view, char *line)
{
  char value[APP_DISPLAY_VALUE_BYTES];

  if(view->level == APP_DISPLAY_BOOK)
  {
    sprintf(line, "%u/%u %s",
            (unsigned int)view->book_index + 1U,
            (unsigned int)view->book_count,
            view->book);
    return;
  }

  if(view->value_text != NULL) sprintf(value, "%s", view->value_text);
  else                         sprintf(value, "%d", (int)view->value);

  if(view->level == APP_DISPLAY_ACTION)
  {
    /* a button has no value, only whether it is the one in force */
    sprintf(line, "%u/%u %s%s",
            (unsigned int)view->page_index + 1U,
            (unsigned int)view->page_count,
            view->page,
            (view->value_text != NULL) ? " *" : "");
    return;
  }

  sprintf(line, "%s%u/%u %s = %s",
          (view->level == APP_DISPLAY_EDIT) ? ">" : "",
          (unsigned int)view->page_index + 1U,
          (unsigned int)view->page_count,
          view->page,
          value);
}

/**
  * @brief  draw one whole frame
  * @param  view: the frame, assembled by the ui layer
  * @retval none
  * @note   called from the main loop only - it is never reached from the 1ms
  *         timer isr, which is what makes the blocking printf, the blocking
  *         font reads and the blocking pixel push all acceptable here.
  *
  *         one line, centred, black behind and white in front. that is the whole
  *         display for now: the menu state, on the screen. a real panel layout
  *         replaces the middle of this function, not its shape.
  */
void app_display_refresh(const app_display_view_type *view)
{
  /* add user code begin app_display_refresh 0 */

  /* add user code end app_display_refresh 0 */

  char line[APP_DISPLAY_LINE_BYTES];
  uint16_t w;
  uint16_t x;
  uint16_t y;
  uint16_t x0;
  uint16_t x1;
  uint16_t x1_old;

  /* before anything is drawn, make sure the panel is not still showing the
    now-playing screen - see the note on the function */
  app_display_player_leave();

  app_display_build_line(view, line);

  /* the same line again is not worth a row of pixels. it happens on a knob
     turned against a one-page book, and on any frame that redraws the value it
     already shows; both used to cost a full glyph row for no change. */
  if((screen_is_player == 0u) && (menu_line_valid != 0u) &&
     (app_display_text_eq(menu_line, line) != 0u))
  {
    return;
  }

#if (APP_DISPLAY_TRACE != 0)
  printf("%s\r\n", line);
#endif

  w = app_font_width(line);
  if(w > (uint16_t)APP_LCD_WIDTH) w = (uint16_t)APP_LCD_WIDTH;

  x = (uint16_t)(((uint16_t)APP_LCD_WIDTH - w) / 2u);
  y = (uint16_t)(((uint16_t)APP_LCD_HEIGHT - APP_FONT_HEIGHT) / 2u);

  /* the line is centred, so it moves sideways whenever its width changes. the
     glyph window only ever repaints the pixels it is handed, though, so the
     ends of a wider previous frame would stay sitting in the margins, outside
     the new window and untouched by its background. wipe the band that the two
     frames span before drawing over it, which is the union of the old extent
     and the new one - both are centred on the same axis, so this is the wider
     of the two and covers the whole problem.

     the wipe is only worth doing when the geometry has actually moved: it is
     the full line wide and costs rather more than the text does, and a menu
     being walked up and down draws lines of the same width over and over. */
  if((x != line_x) || (w != line_w))
  {
    x0 = (x < line_x) ? x : line_x;
    x1 = (uint16_t)(x + w);
    x1_old = (uint16_t)(line_x + line_w);
    if(x1_old > x1) x1 = x1_old;

    app_lcd_fill_rect(x0, y, (uint16_t)(x1 - x0), APP_FONT_HEIGHT, APP_LCD_BLACK);

    line_x = x;
    line_w = w;
  }

  app_font_draw(x, y, line, APP_LCD_WHITE, APP_LCD_BLACK);

  /* remember what went out, so the next frame can tell whether it is looking
     at the same thing again */
  for(w = 0u; w < (uint16_t)APP_DISPLAY_LINE_BYTES; w++)
  {
    menu_line[w] = line[w];
    if(line[w] == '\0') break;
  }
  menu_line_valid = 1u;

  /* add user code begin app_display_refresh 1 */

  /* add user code end app_display_refresh 1 */
}

/**
  * @brief  draw one whole frame of the now-playing screen
  * @param  view: the frame, assembled by the player
  * @retval none
  * @note   BANDS, NOT THE WHOLE PANEL. a full 320x240 frame is 153600 bytes, and
  *         at the 30mhz this bus is known to hold that is about 41 milliseconds
  *         of wire time - about 20 if the /2 experiment in wk_spi1_init() holds.
  *         a volume knob that blocks the main loop for most of a tenth of a
  *         second per detent is not a volume knob - it is a queue. so the
  *         screen is cut into three bands and only the ones whose contents
  *         actually changed are repainted, which is why the frame carries enough
  *         state to tell that without reading the panel back.
  *
  *         the bands, in wire time at 30mhz - every one of them halves at /2 and
  *         doubles if the divider goes back to /8. the two upper rows are not
  *         painted whole: each is a set of slots that repaint on their own, so
  *         what a change costs is the slot it landed in.
  *           mode    top row,   68 px wide   on an input change
  *           eq      top row,  136 px wide   on a key press or a phone change
  *           bat bar top row,   64 px wide   the columns that moved, once a second
  *           pack    top row,   32 px wide   the percentage text, once a second
  *           bt      row two,  164 px wide   on a state or strength change
  *           track   row two,   32 px wide   on a double click
  *           title   320x16  10240 bytes  2.7 ms   on a track change
  *           lyric   2 rows  20480 bytes  5.4 ms   per lyric line, wrapped -
  *                                                  no scrolling, so it never
  *                                                  moves between lines
  *           prog     320x8   5120 bytes   1.4 ms   once a second while playing
  *           bottom  320x16  10240 bytes  2.7 ms   per detent - and only the
  *                                                  part of it that moved
  *
  *         the write figures are close to what the bench shows now: lcd_write8()
  *         waits for the transmit register and that wait is the wire time, so
  *         the loop overhead hides behind it. the font rom reads still pay a
  *         full round trip per byte and are the part to measure if a frame ever
  *         comes up short.
  *
  *         nothing on this screen moves on its own clock any more. the marquee
  *         that used to slide a long lyric through its row is gone - the line is
  *         wrapped across two rows instead - so every band here is painted once
  *         when its content changes and then left alone.
  *
  *         main loop only, like the menu above: it blocks on font reads and
  *         pixel pushes, and none of that is allowed anywhere near the timer
  *         interrupt.
  */
void app_display_show_player(const app_display_player_type *view)
{
  int16_t v = view->volume;

  if(v < APP_UI_VOLUME_MIN) v = APP_UI_VOLUME_MIN;
  if(v > APP_UI_VOLUME_MAX) v = APP_UI_VOLUME_MAX;

  /* arriving from the menu, or the very first frame. the menu's line cache
     describes a line that is about to be painted over, and this screen's own
     caches describe a frame that is not on the glass either - so clear once and
     make everything count as changed. */
  if(screen_is_player == 0u)
  {
    app_lcd_clear(APP_LCD_BLACK);

    /* the menu reads this the moment it comes back, and a stale band would be
       left showing through */
    line_x = 0u;
    line_w = (uint16_t)APP_LCD_WIDTH;
    screen_is_player = 1u;

    /* every slot is empty, which is what forces each of them to paint. an empty
       cache string is the same "nothing is on the glass" the menu's line cache
       uses, so there is no separate valid flag to keep in step with the clear. */
    player_top_mode[0]  = '\0';
    player_top_eq[0]    = '\0';
    player_top_pack[0]  = '\0';
    player_bt_state[0]  = '\0';
    player_bt_track[0] = '\0';

    player_lyric_version = 0xFFFFFFFFu;
    player_title_version = 0xFFFFFFFFu;
    player_volume = -1;
    /* and the digits that went with it. the band is about to be repainted from
       nothing, so nothing is on the glass - which is what an empty string
       means to app_display_player_paint_volume(). */
    player_volume_num[0] = '\0';
    player_position_s = 0xFFFFu;
    player_duration_s = 0xFFFFu;
    player_battery = 0xFFu;
    player_battery_known = 0u;
  }

  /* the two upper rows. each painter decides for itself which of its slots has
     moved, so a pack reading, a curve the phone changed and a status word all
     arrive without repainting each other. */
  app_display_player_paint_top(view);

  /* the pack bar beside the percentage. the text slot above has its own cache;
     the bar repaints only when the reading or its known flag moved, and then
     redraws its interior in the level's colour and run length. */
  if((player_battery == 0xFFu) ||
     (view->battery_known != player_battery_known) ||
     ((view->battery_known != 0u) && (view->battery != player_battery)))
  {
    app_display_player_paint_battery(view);
  }

  app_display_player_paint_bt(view);

  if(view->title_version != player_title_version)
  {
    app_display_player_paint_title(view);
    player_title_version = view->title_version;
  }

  if((view->position_s != player_position_s) ||
     (view->duration_s != player_duration_s))
  {
    app_display_player_paint_progress(view);
    player_position_s = view->position_s;
    player_duration_s = view->duration_s;
  }

  if(view->lyric_version != player_lyric_version)
  {
    player_lyric_version = view->lyric_version;

    /* the version is what says the line moved - the text itself is rewritten in
       place by the driver, so its pointer cannot be compared. the painter wraps
       it, so it takes the source line and not a cached copy of it. */
    app_display_player_paint_lyric(view->lyric[1]);

#if (APP_DISPLAY_TRACE != 0)
    printf("[np] lyric %s\r\n",
           (view->lyric[1] != NULL) ? view->lyric[1] : "");
#endif
  }

  if(v != player_volume)
  {
    app_display_player_paint_volume(view);

#if (APP_DISPLAY_TRACE != 0)
    printf("[np] vol %d\r\n", (int)v);
#endif

    player_volume = v;
  }
}
