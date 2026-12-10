/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_lcd.h
  * @brief    the panel itself: Z280IT010 module, 240x320, ili9341, 4 wire spi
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
#ifndef __APP_LCD_H
#define __APP_LCD_H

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
/* the glass is a 240 x 320 portrait part. this product mounts it turned a
   quarter turn, and the memory access control register in app_lcd.c swaps the
   axes to match - so the drawing code is handed the already swapped pair and
   never has to know which way round the glass sits.

   flip this switch, and the madctl value with it, to go back to portrait. */
#define APP_LCD_PANEL_SHORT     240u
#define APP_LCD_PANEL_LONG      320u
#define APP_LCD_LANDSCAPE       1

#if (APP_LCD_LANDSCAPE != 0)
#define APP_LCD_WIDTH   APP_LCD_PANEL_LONG
#define APP_LCD_HEIGHT  APP_LCD_PANEL_SHORT
#else
#define APP_LCD_WIDTH   APP_LCD_PANEL_SHORT
#define APP_LCD_HEIGHT  APP_LCD_PANEL_LONG
#endif

/* rgb565 */
#define APP_LCD_RED     0xF800u
#define APP_LCD_GREEN   0x07E0u
#define APP_LCD_BLUE    0x001Fu
#define APP_LCD_WHITE   0xFFFFu
#define APP_LCD_BLACK   0x0000u
/* add user code end exported macro */

/* exported functions ------------------------------------------------------- */
/* reset the controller and program it, then read its id back and print it.
   leaves the display on and the whole screen undefined - call one of the fills
   below if that matters.
   this talks over spi1, on the pins wk_spi1_init() has already muxed, and it
   blocks: a full screen write is 153600 bytes, which is about 20ms of wire time
   at the 60mhz the bus is currently set to, 41ms at 30mhz and 82ms at 15mhz.
   the clock arithmetic is the floor and the bench number is a little worse -
   see the note on the divider in wk_spi1_init(). main loop only. */
void app_lcd_init(void);

/* read the controller's identification. returns what came back as a 16 bit id;
   a healthy ili9341 answers 0x9341. this is the one check that proves the
   wiring, the spi mode and the clock without depending on a single one of the
   init values being right, so it is worth printing first when something is
   wrong. app_lcd_init() calls it on every boot. */
uint16_t app_lcd_read_id(void);

/* fill the whole screen */
void app_lcd_clear(uint16_t color);

/* fill a rectangle, clipped to the screen. x and y are the top left corner. */
void app_lcd_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);

/* add user code begin exported functions */
/* the bus, opened up because the font chip shares the same wires and because
   that makes the chip select a software one.

   the two slaves are wired to opposite chip select levels on purpose - low is
   the panel, high is the font chip - so one pin serves both with no inverter.
   there is therefore no state where neither is selected: releasing the bus
   leaves the FONT chip selected, which is harmless while nothing is clocked and
   is where the panel expects cs to sit when it is not being addressed.

   anything that talks to the second slave goes through these five. */
void app_lcd_bus_select_panel(void);
void app_lcd_bus_select_font(void);
void app_lcd_bus_release(void);

/* end a font chip transaction.

   the two slaves sit at opposite chip select levels, so "release" means opposite
   things to them: the panel's transaction ends when cs RISES, the font chip's
   when cs FALLS. app_lcd_bus_release() raises cs, which is right for the panel
   and useless for the font chip - it leaves that chip selected, and it then
   treats the next command as more data and streams on from wherever the last
   read stopped rather than starting at the address it was given.

   that is not a subtle failure: the first read of a session is correct and every
   one after it returns the bytes following the previous read, which is exactly
   what the trace showed. */
void app_lcd_bus_deselect_font(void);
void app_lcd_bus_write8(uint8_t data);
uint8_t app_lcd_bus_read8(void);

/* open a window and start writing pixels into it. these are the frame-memory
   primitives the rest of the drawing is built on: begin() addresses the
   rectangle, push() adds one pixel and walks on, end() closes the transaction.
   the pixel order is left to right, top to bottom, and the window wraps to its
   next row on its own - so the caller only has to push the right number. */
void app_lcd_begin(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
void app_lcd_push(uint16_t color);
void app_lcd_end(void);


/* add user code end exported functions */

#ifdef __cplusplus
}
#endif

#endif
