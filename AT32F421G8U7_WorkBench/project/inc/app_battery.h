/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_battery.h
  * @brief    the pack, read through one adc pin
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
#ifndef __APP_BATTERY_H
#define __APP_BATTERY_H

#ifdef __cplusplus
extern "C" {
#endif

/* includes ------------------------------------------------------------------*/
#include "at32f421_wk_config.h"

/* exported constants --------------------------------------------------------*/
/* what app_battery_percent() answers before the first conversion has landed, and
   what it goes back to if a conversion fails. a real reading is 0..100, so this
   has to be a value the percentage can never take - 0 is a perfectly ordinary
   battery, and it must not be mistaken for "no idea". */
#define APP_BATTERY_UNKNOWN     0xFFu

/* the protection thresholds, as a percentage of the pack. below 10 percent
   the amplifier is forced silent, below 5 percent the rail is dropped. the
   boot check needs strictly more than 10 percent before the power latch is
   allowed to close. */
#define APP_BATTERY_MUTE_PERCENT   10u
#define APP_BATTERY_CUT_PERCENT     5u
#define APP_BATTERY_BOOT_PERCENT   10u

/* exported functions ------------------------------------------------------- */
/* the adc side of this is already up: wk_adc1_init() configured channel 9 on
   pb1 and calibrated it. this only starts the tick.

   pb1 carries the pack divider and nothing else. it used to be shared with a
   charging-rail divider through an analog switch; that half of the board is
   gone, and with it the switch, the settle wait and the charge flag. */
void app_battery_init(void);

/* the millisecond tick. called from the tmr16 overflow interrupt, alongside the
   key scan and the encoder scan, so it must stay a counter and nothing more. */
void app_battery_tick_1ms(void);

/* run one step of the sampling sequence. call from the main loop.

   the sequence is spread over several calls on purpose: a reading is eight
   conversions averaged, and doing that as a blocking burst once a second would
   cost the main loop a few hundred microseconds for nothing. one step per call
   keeps the conversions moving without ever holding the loop up. */
void app_battery_poll(void);

/* the pack, as a percentage. APP_BATTERY_UNKNOWN until the first good reading. */
uint8_t app_battery_percent(void);

/* the pack voltage the percentage was derived from, in millivolts, for the
   trace. 0 before the first reading. */
uint16_t app_battery_pack_mv(void);

/* the boot gate. 1 only once a filtered reading has landed and the pack is
   strictly above APP_BATTERY_BOOT_PERCENT. a pass also clears the
   undervoltage latch left by a previous forced shutdown, so the key isr may
   call this (it is two byte reads and a store, never blocking). until a
   reading exists the answer is 0, which keeps a pack that cannot be measured
   from latching the rail. */
uint8_t app_battery_boot_ok(void);

#ifdef __cplusplus
}
#endif

#endif
