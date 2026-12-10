/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_font.c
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

/* Includes ------------------------------------------------------------------*/
#include "app_font.h"
#include "app_lcd.h"
#include "app_gbk_table.h"

/* add user code begin 0 */
/* the glyphs come out of the font chip: a plain spi rom sitting on the panel's
   own bus, selected when the shared chip select is HIGH. the protocol and the
   addresses are the vendor's, taken from the header that ships with their
   stm32f103c8 reference project:

     command 0x03, a 24 bit address, then read.

   glyphs are stored column by column, most significant bit at the top of each
   column, two bytes per column because they are sixteen rows tall. so a 16x16
   gbk cell is 32 bytes and an 8x16 ascii cell is 16. both are sixteen rows -
   which is why the drawing loop can treat the two the same and only differ in
   how many columns it walks. */
#define APP_FONT_READ_CMD    0x03u

#define APP_FONT_ASCII8x16   0x00080800u   /* 16 bytes per character */
#define APP_FONT_GBK16x16    0x0011DD00u   /* 32 bytes per character */

/* the gbk table is 190 cells across, and the vendor's own code walks it that way */
#define APP_FONT_GBK_ROW     190u

/* bytes behind one glyph cell, sized for the wider of the two */
#define APP_FONT_CELL_BYTES  32u
/* add user code end 0 */

/* private typedef -----------------------------------------------------------*/
/* add user code begin private typedef */

/* add user code end private typedef */

/* private define ------------------------------------------------------------*/
/* add user code begin private define */

/* add user code end private define */

/* private macro -------------------------------------------------------------*/
/* add user code begin private macro */

/* add user code end private macro */

/* private variables ---------------------------------------------------------*/
/* add user code begin private variables */

/* one line's worth of glyphs, kept here rather than on the stack: a full line is
   nearly a kilobyte and the stack is not sized for that. one line at a time is
   all that is ever in flight, so a single buffer does. */
static uint8_t  font_cells[APP_FONT_MAX_GLYPHS * APP_FONT_CELL_BYTES];
static uint16_t font_widths[APP_FONT_MAX_GLYPHS];

/* add user code end private variables */

/* private function prototypes -----------------------------------------------*/
/* add user code begin function prototypes */
static void app_font_read(uint32_t addr, uint8_t *dst, uint8_t count);
static void app_font_blank(uint8_t *dst, uint8_t count);
static uint8_t app_font_utf8_next(const char *p, uint32_t *cp);
static uint32_t app_font_varint(const unsigned char **p);
static uint16_t app_font_gbk_lookup(uint32_t cp);
/* add user code end function prototypes */

/* private user code ---------------------------------------------------------*/
/* add user code begin 1 */

/**
  * @brief  read a run of bytes out of the font rom
  * @param  addr: 24 bit rom address
  * @param  dst: where the bytes go
  * @param  count: how many
  * @retval none
  * @note   the rom shares the panel's bus and answers to the opposite chip
  *         select, so this goes through the bus interface in app_lcd.c.
  */
static void app_font_read(uint32_t addr, uint8_t *dst, uint8_t count)
{
  uint8_t i;

  app_lcd_bus_select_font();

  app_lcd_bus_write8(APP_FONT_READ_CMD);
  app_lcd_bus_write8((uint8_t)((addr >> 16) & 0xFFu));   /* address, high first */
  app_lcd_bus_write8((uint8_t)((addr >> 8) & 0xFFu));
  app_lcd_bus_write8((uint8_t)(addr & 0xFFu));

  for(i = 0u; i < count; i++) dst[i] = app_lcd_bus_read8();

  /* end the transaction by LOWERING cs - see app_lcd_bus_deselect_font(). raising
     it, which is what the panel wants, leaves this chip selected, and the next
     read then carries on from where this one stopped instead of starting at its
     own address. the first read of a session would look fine and every one after
     it would be wrong. */
  app_lcd_bus_deselect_font();
}

/**
  * @brief  clear a run of bytes
  * @param  dst: the bytes
  * @param  count: how many
  * @retval none
  */
static void app_font_blank(uint8_t *dst, uint8_t count)
{
  uint8_t i;

  for(i = 0u; i < count; i++) dst[i] = 0x00u;
}

/**
  * @brief  why there is no bring-up probe left in this file
  * @param  none
  * @retval none
  * @note   REMOVED, kept here as a note because the two of them were what
  *         settled the question. both are gone: in a working build they only
  *         cost half a second of boot and a few hundred lines of trace.
  *
  *         the sweep read the whole rom a 4k block at a time, counting zero
  *         bytes: a font table is a few strokes in a lot of nothing, so its
  *         blocks are mostly zero, while text and code are dense and nearly
  *         zero-free.
  *
  *         it found that the chip really is a large font rom - the ascii tables
  *         from around 0x080000 and an enormous gbk block from about 0x11e000,
  *         which agrees with the vendor's own 0x0011dd00 to within the 4k the
  *         sweep could resolve. so the addresses in the vendor's header were
  *         right all along, and what had looked like a wrong table address was
  *         the chip select bug in app_lcd_bus_deselect_font().
  *
  *         the probe was what proved it. it read one address at two lengths and
  *         the two agreed byte for byte, which is the result the chip select
  *         bug could not produce - and it is why the note on the field tables
  *         at the top of this file can be trusted as it stands. */


/* add user code end 1 */

/**
  * @brief  how wide a string will come out
  * @param  text: a utf-8 string
  * @retval the width in pixels
  * @note   every non-ascii code point is one wide cell. that is right for the
  *         hanzi and full-width punctuation the font carries, which is the
  *         whole repertoire this display uses.
  */
uint16_t app_font_width(const char *text)
{
  uint16_t w = 0u;
  uint32_t cp;
  uint8_t  adv;

  while(*text != '\0')
  {
    adv = app_font_utf8_next(text, &cp);

    w = (uint16_t)(w + ((cp < 0x80u) ? APP_FONT_NARROW : APP_FONT_WIDE));
    text += adv;
  }

  return w;
}

/**
  * @brief  draw one line of text
  * @param  x, y: top left corner
  * @param  text: a utf-8 string
  * @param  fg: colour of the set pixels
  * @param  bg: colour of the rest, which is what erases the line
  * @retval none
  * @note   this is the one place the two encodings meet. everything above the
  *         font layer - labels, lyrics, the serial trace - is utf-8; the rom is
  *         indexed by gbk byte pair. each code point is mapped through
  *         app_gbk_table.h and turned into the vendor's address here.
  *
  *         a code point outside the table draws as '?'. a blank cell would
  *         look like a layout bug; a question mark says the character is not
  *         in this rom.
  */
void app_font_draw(int16_t x, uint16_t y, const char *text, uint16_t fg, uint16_t bg)
{
  /* add user code begin app_font_draw 0 */

  /* add user code end app_font_draw 0 */

  const char *p = text;
  uint8_t  cells = 0u;
  uint8_t  row;
  uint8_t  g;
  uint8_t  col;
  uint16_t total = 0u;
  uint16_t bits;
  int16_t  x0;
  int16_t  x1;
  int16_t  sx;

  /* nothing to do off the screen. x may be negative and the line may run past
     the right edge; the push below clips both. */
  if((x >= (int16_t)APP_LCD_WIDTH) || (y >= (uint16_t)APP_LCD_HEIGHT)) return;

  /* gather every glyph for the line first. the rom hands them over column by
     column, so producing one row of pixels needs a bit from every column - and
     reading the glyphs once and keeping them is far cheaper than going back to
     the rom for each of the sixteen rows.

     there is no right edge check here any more: the line is gathered whole and
     the push below clips it to the glass. that is what lets a line wider than
     the panel be scrolled instead of cut at the first character that would
     cross the edge. */
  while((*p != '\0') && (cells < APP_FONT_MAX_GLYPHS))
  {
    uint32_t cp;
    uint8_t  adv;

    adv = app_font_utf8_next(p, &cp);

    if(cp < 0x80u)
    {
      app_font_read(APP_FONT_ASCII8x16 + (cp * 16u),
                    &font_cells[cells * APP_FONT_CELL_BYTES], 16u);
      app_font_blank(&font_cells[(cells * APP_FONT_CELL_BYTES) + 16u], 16u);

      font_widths[cells] = APP_FONT_NARROW;
    }
    else
    {
      uint16_t gbk;
      uint8_t  hi;
      uint8_t  lo;
      uint32_t addr;

      gbk = app_font_gbk_lookup(cp);

      if(gbk == 0u)
      {
        app_font_read(APP_FONT_ASCII8x16 + ((uint32_t)'?' * 16u),
                      &font_cells[cells * APP_FONT_CELL_BYTES], 16u);
        app_font_blank(&font_cells[(cells * APP_FONT_CELL_BYTES) + 16u], 16u);
      }
      else
      {
        hi = (uint8_t)((gbk >> 8) & 0xFFu);
        lo = (uint8_t)(gbk & 0xFFu);

        /* the vendor's index into the gbk table */
        if(lo < 0x7Fu) lo = (uint8_t)(lo - 0x40u);
        else           lo = (uint8_t)(lo - 0x41u);
        hi = (uint8_t)(hi - 0x81u);

        addr = ((((uint32_t)APP_FONT_GBK_ROW * (uint32_t)hi) + (uint32_t)lo)
                * APP_FONT_CELL_BYTES) + APP_FONT_GBK16x16;

        app_font_read(addr, &font_cells[cells * APP_FONT_CELL_BYTES], APP_FONT_CELL_BYTES);
      }

      font_widths[cells] = APP_FONT_WIDE;
    }

    total = (uint16_t)(total + font_widths[cells]);
    cells++;
    p += adv;
  }

  if(cells == 0u) return;

  /* clip the line to the glass. everything outside this span is simply not
     pushed, which is what makes a negative x and an over-long line work. */
  x0 = x;
  x1 = (int16_t)(x + (int16_t)total - 1);

  if(x0 < 0) x0 = 0;
  if(x1 >= (int16_t)APP_LCD_WIDTH) x1 = (int16_t)APP_LCD_WIDTH - 1;
  if(x0 > x1) return;

  /* now push it, a row at a time, through one open window */
  app_lcd_begin((uint16_t)x0, y, (uint16_t)x1, (uint16_t)(y + APP_FONT_HEIGHT - 1u));

  for(row = 0u; row < APP_FONT_HEIGHT; row++)
  {
    sx = x;

    for(g = 0u; g < cells; g++)
    {
      for(col = 0u; col < (uint8_t)font_widths[g]; col++)
      {
        if((sx >= x0) && (sx <= x1))
        {
          bits = font_cells[(g * APP_FONT_CELL_BYTES) + (col * 2u) + (row / 8u)];

          if((bits & (0x80u >> (row % 8u))) != 0u) app_lcd_push(fg);
          else                                     app_lcd_push(bg);
        }

        sx++;
      }
    }
  }

  app_lcd_end();

  /* add user code begin app_font_draw 1 */

  /* add user code end app_font_draw 1 */
}

/* add user code begin 2 */

/**
  * @brief  decode one utf-8 character
  * @param  p: the string
  * @param  cp: the code point, set here
  * @retval how many bytes it took - always at least 1
  * @note   an invalid byte is returned as its own code point and one byte, so a
  *         damaged line still advances and the caller can keep going. the
  *         continuation tests read the terminating NUL at worst, which fails
  *         the test and falls back to the invalid-byte path; nothing walks off
  *         the end of the string.
  */
static uint8_t app_font_utf8_next(const char *p, uint32_t *cp)
{
  const uint8_t *s = (const uint8_t *)p;
  uint8_t  need;
  uint8_t  i;
  uint32_t value;

  if(s[0] < 0x80u)
  {
    *cp = s[0];
    return 1u;
  }

  if((s[0] & 0xE0u) == 0xC0u)      { need = 1u; value = (uint32_t)(s[0] & 0x1Fu); }
  else if((s[0] & 0xF0u) == 0xE0u) { need = 2u; value = (uint32_t)(s[0] & 0x0Fu); }
  else if((s[0] & 0xF8u) == 0xF0u) { need = 3u; value = (uint32_t)(s[0] & 0x07u); }
  else
  {
    *cp = s[0];
    return 1u;
  }

  for(i = 1u; i <= need; i++)
  {
    if((s[i] & 0xC0u) != 0x80u)
    {
      *cp = s[0];
      return 1u;
    }

    value = (value << 6) | (uint32_t)(s[i] & 0x3Fu);
  }

  *cp = value;
  return (uint8_t)(need + 1u);
}

/**
  * @brief  one varint out of the gbk table
  * @param  p: pointer into the table, advanced past the number
  * @retval the number
  * @note   7 bits per byte, high bit means another byte follows. the deltas
  *         between consecutive gb2312 code points are small, which is why this
  *         saves the better part of ten kilobytes against fixed-width entries.
  */
static uint32_t app_font_varint(const unsigned char **p)
{
  uint32_t value = 0u;
  uint8_t  shift = 0u;
  uint8_t  b;

  do
  {
    b = **p;
    (*p)++;

    value |= (uint32_t)(b & 0x7Fu) << shift;
    shift = (uint8_t)(shift + 7u);
  } while((b & 0x80u) != 0u);

  return value;
}

/**
  * @brief  gb2312 bytes for one unicode code point
  * @param  cp: the code point
  * @retval the gbk pair, high byte first, or 0 when it is not in the table
  * @note   the table is sorted by code point and split into blocks. the block
  *         starts are binary-searched, then one block is walked - the whole
  *         table is never scanned for a single glyph.
  *
  *         each block starts with an absolute code point (the generator resets
  *         its delta there), so a block can be entered without knowing what
  *         came before it.
  */
static uint16_t app_font_gbk_lookup(uint32_t cp)
{
  uint16_t lo = 0u;
  uint16_t hi = APP_GBK_BLOCK_COUNT;
  uint16_t block;
  uint16_t i;
  uint32_t uni;
  const unsigned char *p;
  const unsigned char *end;

  if(cp > 0xFFFFu) return 0u;

  end = &app_gbk_data[sizeof(app_gbk_data)];

  /* last block whose first code point is at or below the one we want */
  while(lo < hi)
  {
    uint16_t mid = (uint16_t)(lo + ((uint16_t)(hi - lo) >> 1));

    if((uint32_t)app_gbk_block_uni[mid] <= cp)
    {
      lo = (uint16_t)(mid + 1u);
    }
    else
    {
      hi = mid;
    }
  }

  if(lo == 0u) return 0u;

  block = (uint16_t)(lo - 1u);
  p = &app_gbk_data[app_gbk_block_off[block]];
  uni = 0u;

  for(i = 0u; i < (uint16_t)APP_GBK_BLOCK_SIZE; i++)
  {
    /* the last block is short. a code point past its last entry would walk off
       the data without this. */
    if((uint32_t)(end - p) < 3u) return 0u;

    uni += app_font_varint(&p);

    if(uni == cp)
    {
      return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
    }

    if(uni > cp) return 0u;

    p += 2u;
  }

  return 0u;
}

/* add user code end 2 */
