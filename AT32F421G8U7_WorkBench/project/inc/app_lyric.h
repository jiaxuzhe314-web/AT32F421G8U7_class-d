/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_lyric.h
  * @brief    the lyric lines the bluetooth module pushes in over usart2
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

/* define to prevent recursive inclusion -------------------------------------*/
#ifndef __APP_LYRIC_H
#define __APP_LYRIC_H

#ifdef __cplusplus
extern "C" {
#endif

/* includes ------------------------------------------------------------------*/
#include "at32f421_wk_config.h"

/* exported functions ------------------------------------------------------- */
/* nothing to bring up beyond clearing the bookkeeping - the port, the dma
   channel and the idle interrupt are all already configured by the work bench
   files. this only exists so boot order is explicit. */
void app_lyric_init(void);

/* clear both rows immediately, for example when the module reports that
   playback has stopped. repeated calls with no lyric on screen do not bump the
   version, so a repeated stopped report does not cause needless repainting. */
void app_lyric_clear(void);

/* hand over one finished lyric line.

   this module no longer reads usart2. it used to own the rx ring outright, and
   it had to stop: the wire carries at answers and <QM> track data alongside
   the lyrics, and a reader that treated every byte as text was going to be
   wrong the first time an "OK" landed between two lines. app_bt.c reads the
   ring now, recognises the <GC> block a lyric arrives in, and calls this with
   what was inside it.

   text is not required to be terminated - the length is the truth. nothing
   here is kept by reference.

   the bytes are expected to be utf-8, which is what the module forwards from
   the phone's id3 data, and they are stored unchanged. the font chip's gbk
   indexing is bridged in app_font_draw(), which is the only place the two
   encodings meet. see app_gbk_table.h for what the lookup covers. */
void app_lyric_push(const char *text, uint16_t len);

/* one of the two lines on screen, 0 for the older and 1 for the newer, or NULL
   when there is nothing to show yet.

   two lines rather than one because that is how a lyric is read: the line you
   are in the middle of, with the one that just finished above it. */
const char *app_lyric_line(uint8_t which);

/* a number that changes when a line lands or the rows are cleared, so a viewer
   can tell whether there is anything new without comparing the text. the line
   pointers are stable - the text is rewritten in place - which is exactly why
   this counter exists. */
uint32_t app_lyric_version(void);

#ifdef __cplusplus
}
#endif

#endif
