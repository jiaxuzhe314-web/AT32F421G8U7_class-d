/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_lyric.c
  * @brief    the two lyric lines on the playing screen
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
#include "app_lyric.h"

/* add user code begin 0 */
/* the display end of the lyric stream, and nothing else.

   THIS MODULE USED TO READ USART2 ITSELF. it owned the rx ring, the idle
   interrupt recorded where the dma writer had got to, and app_lyric_poll()
   walked the ring treating every byte as text. that was survivable while the
   lyrics were the only thing on the wire, and wrong the moment they were not:
   the port also carries the module's at answers and its <QM> track data, and a
   reader that cannot tell those from a lyric line corrupts both.

   app_bt.c reads the ring now. it recognises the <GC> block a lyric arrives
   in, and calls app_lyric_push() with what was inside. so this file kept the
   part that is actually about lyrics - two lines, the older above the newer -
   and lost the part that was about a serial port.

   THE TEXT IS UTF-8, ALL THE WAY TO THE FONT LAYER. bluetooth carries id3 text
   as utf-8 and the module passes the lyric through unchanged, so that is what
   is stored here and what every screen above this file reads. the font rom is
   indexed by gbk, and app_font_draw() is the single place that bridges the two.

   this file no longer converts anything. it used to, and that put the same
   encoding rule in two places - the lyric path here and the label tables in
   app_ui.c - which is exactly how one of them ends up wrong. */
/* add user code end 0 */

/* private define ------------------------------------------------------------*/
/* add user code begin private define */

/* bytes held for one line. the module's <GC> block is 128 bytes, so this is
   sized to keep all of it: a full screen width is twenty hanzi (sixty bytes),
   and the two lyric rows together hold forty. running out is not an error - the
   tail is dropped, which needs a line of more than forty hanzi to happen. */
#define APP_LYRIC_LINE_BYTES   128u

/* add user code end private define */

/* private variables ---------------------------------------------------------*/
/* add user code begin private variables */

/* the two lines, newest in [1] so the screen reads downward through time, and
   whether each has ever been filled. */
static char    lyric_show[2][APP_LYRIC_LINE_BYTES];
static uint8_t lyric_show_valid[2];

/* bumped every time the visible lines change, including a clear. the text
   above is rewritten in place, so its address never changes and a viewer
   cannot tell new from old by comparing pointers - this is the thing they
   compare instead. */
static uint32_t lyric_version;

/* add user code end private variables */

/* private user code ---------------------------------------------------------*/
/* add user code begin 1 */

/* add user code end 1 */

/**
  * @brief  clear the lines without waiting for another track
  * @param  none
  * @retval none
  * @note   the version changes only when something was actually cleared. this
  *         keeps the periodic stopped reports from repainting an empty area.
  */
void app_lyric_clear(void)
{
  uint8_t i;
  uint8_t had_lines = 0u;

  for(i = 0u; i < 2u; i++)
  {
    if(lyric_show_valid[i] != 0u) had_lines = 1u;

    lyric_show[i][0] = '\0';
    lyric_show_valid[i] = 0u;
  }

  if(had_lines != 0u) lyric_version++;
}

/**
  * @brief  clear the lines
  * @param  none
  * @retval none
  * @note   nothing here touches the port, the dma channel or the idle
  *         interrupt. they belong to app_bt.c now, and they are already
  *         running by the time boot reaches this.
  */
void app_lyric_init(void)
{
  app_lyric_clear();
  lyric_version = 0u;
}

/**
  * @brief  a lyric line has arrived
  * @param  text: the line, without the <GC> wrapper it came in
  * @param  len: how many bytes of it there are
  * @retval none
  * @note   main loop only. the roll is the whole of what this module does: what
  *         was newest becomes the line above, and the screen shows one line of
  *         context behind the one being sung.
  *
  *         an empty line is the module saying nothing rather than a blank
  *         lyric, so the screen keeps what it has.
  *
  *         the bytes are utf-8 and are kept that way. truncation is by byte;
  *         a cut that lands mid character leaves a partial sequence, which the
  *         font layer draws as '?' rather than misreading the rest.
  */
void app_lyric_push(const char *text, uint16_t len)
{
  uint16_t i;

  if(len == 0u) return;
  if(text == NULL) return;

  for(i = 0u; i < APP_LYRIC_LINE_BYTES; i++)
  {
    lyric_show[0][i] = lyric_show[1][i];
  }
  lyric_show_valid[0] = lyric_show_valid[1];

  for(i = 0u; (i < len) && (i < (APP_LYRIC_LINE_BYTES - 1u)); i++)
  {
    uint8_t c = (uint8_t)text[i];

    /* a control byte would be looked up as a glyph by the font layer. a lyric
       line has no use for one, so it becomes a space. */
    lyric_show[1][i] = (c < 0x20u) ? ' ' : text[i];
  }
  lyric_show[1][i] = '\0';
  lyric_show_valid[1] = 1u;

  /* and say that something changed. wrapping is fine: a viewer that kept the
     number from four billion lines ago is not a case worth carrying code for. */
  lyric_version++;
}

/**
  * @brief  one of the two lines on screen
  * @param  which: 0 for the older line, 1 for the newer
  * @retval the line, or NULL when there is nothing to show
  */
const char *app_lyric_line(uint8_t which)
{
  if(which > 1u) return NULL;
  if(lyric_show_valid[which] == 0u) return NULL;

  return lyric_show[which];
}

/**
  * @brief  version of the two lines on screen
  * @param  none
  * @retval a number that changes whenever the lines above do
  * @note   the address app_lyric_line() hands back never changes - the text is
  *         rewritten in place - so a viewer that wants to know whether there is
  *         anything new compares this number rather than the strings.
  */
uint32_t app_lyric_version(void)
{
  return lyric_version;
}
