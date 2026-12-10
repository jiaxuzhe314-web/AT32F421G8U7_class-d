/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_font.h
  * @brief    glyphs, read out of the font rom that shares the panel's bus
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
#ifndef __APP_FONT_H
#define __APP_FONT_H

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
/* the glyph size everything here asks the rom for. it carries 12, 16, 24 and 32;
   at 16 an ascii character comes back 8 wide and a gbk one 16, both 16 tall. */
#define APP_FONT_HEIGHT     16u
/* the two cell widths at that size */
#define APP_FONT_NARROW     8u      /* ascii */
#define APP_FONT_WIDE       16u     /* gbk */

/* how many characters one call can lay out. the lyric line is 128 bytes of
   utf-8, which is 42 hanzi, so this covers a full one. a longer line is
   truncated rather than overrunning the buffer. */
#define APP_FONT_MAX_GLYPHS 44u
/* add user code end exported macro */

/* exported functions ------------------------------------------------------- */
/* how wide a string will come out, in pixels. useful for centring it. */
uint16_t app_font_width(const char *text);

/* draw one line of utf-8 text with its top left corner at (x, y).

   the background is filled as it goes, so this is also how a line is erased.

   x may be negative and the line may run past the right edge: only the part
   that lands on the glass is pushed. callers that wrap rather than clip bound
   the line themselves - see app_display_lyric_take().

   the string is utf-8; the font layer maps each code point through the gbk
   table. characters the rom does not carry come out as '?'.

   this talks to the rom over the panel's bus, so it takes a few hundred
   microseconds per character and blocks while it does. */
void app_font_draw(int16_t x, uint16_t y, const char *text, uint16_t fg, uint16_t bg);

/* add user code begin exported functions */

/* add user code end exported functions */

#ifdef __cplusplus
}
#endif

#endif
