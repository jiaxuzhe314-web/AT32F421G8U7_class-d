/* add user code begin Header */
/**
 **************************************************************************
 * @file     main.c
 * @brief    main program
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
#include "at32f421_wk_config.h"
#include "wk_adc.h"
#include "wk_ertc.h"
#include "wk_exint.h"
#include "wk_i2c.h"
#include "wk_spi.h"
#include "wk_tmr.h"
#include "wk_usart.h"
#include "wk_dma.h"
#include "wk_gpio.h"
#include "wk_system.h"

/* private includes ----------------------------------------------------------*/
/* add user code begin private includes */
#include "app_input.h"
#include "app_encoder.h"
#include "app_ui.h"
#include "app_battery.h"
#include "app_lyric.h"
#include "app_bt.h"
#include "app_amp.h"
/* add user code end private includes */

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

/* add user code end private variables */

/* private function prototypes --------------------------------------------*/
/* add user code begin function prototypes */

/* add user code end function prototypes */

/* private user code ---------------------------------------------------------*/
/* add user code begin 0 */

/* add user code end 0 */

/**
 * @brief main function.
 * @param  none
 * @retval none
 */
int main(void)
{
   /* add user code begin 1 */
   /* both have to run before wk_tmr16_init() turns on the 1ms overflow
      interrupt. each only clears ram, so neither needs a clock or a pin. */
   app_input_init();
   app_encoder_init();
   /* add user code end 1 */

   /* system clock config. */
   wk_system_clock_config();

   /* config periph clock. */
   wk_periph_clock_config();

   /* nvic config. */
   wk_nvic_config();

   /* timebase config for
      void wk_delay_us(uint32_t delay);
      void wk_delay_ms(uint32_t delay); */
   wk_timebase_init();

   /* init gpio function. */
   wk_gpio_config();

   /* init adc1 function. */
   wk_adc1_init();

   /* usart1 already supports printf. */
   /* init usart1 function. */
   wk_usart1_init();

   /* init usart2 function. */
   wk_usart2_init();

   /* init spi1 function. */
   wk_spi1_init();

   /* init i2c2 function. */
   wk_i2c2_init();

   /* init ertc function. */
   wk_ertc_init();

   /* init exint function. */
   wk_exint_config();

   /* init tmr1 function. */
   wk_tmr1_init();

   /* init dma1 channel3 */
   wk_dma1_channel3_init();
   /* config dma channel transfer parameter */
   /* user need to modify define values DMAx_CHANNELy_XXX_BASE_ADDR
      and DMAx_CHANNELy_BUFFER_SIZE in at32xxx_wk_config.h */
   wk_dma_channel_config(DMA1_CHANNEL3,
                         (uint32_t)&SPI1->dt,
                         DMA1_CHANNEL3_MEMORY_BASE_ADDR,
                         DMA1_CHANNEL3_BUFFER_SIZE);
   dma_channel_enable(DMA1_CHANNEL3, TRUE);

   /* init dma1 channel5 */
   wk_dma1_channel5_init();
   /* config dma channel transfer parameter */
   /* user need to modify define values DMAx_CHANNELy_XXX_BASE_ADDR
      and DMAx_CHANNELy_BUFFER_SIZE in at32xxx_wk_config.h */
   wk_dma_channel_config(DMA1_CHANNEL5,
                         (uint32_t)&USART2->dt,
                         DMA1_CHANNEL5_MEMORY_BASE_ADDR,
                         DMA1_CHANNEL5_BUFFER_SIZE);
   dma_channel_enable(DMA1_CHANNEL5, TRUE);

   /* init tmr16 function. */
   wk_tmr16_init();

   /* init tmr17 function. */
   wk_tmr17_init();

   /* add user code begin 2 */
   /* dma1 channel 5 is armed by now, so the receiver dma request can go back on.
      wk_usart2_init() held it off because the channel did not exist yet. */
   usart_dma_receiver_enable(USART2, TRUE);

   /* both of these have to be up before app_ui_init() below, because that builds
      the first frame of the playing screen and reaches for the pack voltage and
      the lyric generation to do it. the battery one matters most: without it the
      screen would print a percentage nothing has measured. */
   app_battery_init();
   app_lyric_init();

   /* the bluetooth driver comes up here rather than with app_ui_init() below,
      and it does NOT release the module. pb4 stays low, holding the module in
      reset, until the power latch completes and app_power_on() calls
      app_bt_start() - a tap that never latches must not have booted the radio.
      what this needs by now is dma1 channel 5, which is armed a few lines up -
      it reads the usart2 rx ring directly and picks up from wherever the writer
      happens to be. app_ui_init() then pushes the stored mode and volume at it,
      and those calls are safe before the module is listening: the driver holds
      them and delivers them once the module has answered. */
   app_bt_init();

   /* and the amplifier, which is the last device to come up and the only one
      that had to be enabled before it would talk at all - its enable pin reads
      low out of reset and this is the first thing in the firmware that raises
      it. it blocks for a few tens of milliseconds waiting the chip out of its
      own soft reset, which is why it sits here and not up with the pin setup.

      like the bluetooth driver it is safe to be asked for settings before it
      has answered: the preset the menu was left on needs an audio clock before
      the chip will take it, and something has to remember to come back for it
      once a track is playing. */
   app_amp_init();

   /* BRING-UP ONLY - a progress marker, delete when the board is stable.
      this line is the divider between two very different failures: if it does
      not appear, the firmware stopped somewhere in the initialisation above and
      the ui is not even in the picture yet. */
   printf("[boot] peripherals up, starting the ui\r\n");

   /* the ui comes up last, and deliberately not up with app_input_init() and
      app_encoder_init(). it prints over usart1 and it pushes the stored
      brightness into the tmr1 backlight pwm, so it needs wk_usart1_init() and
      in particular wk_tmr1_init() to have run - that one leaves the channel
      compare at 0, and anything later would have been overwritten if the ui had
      set it first. */
   app_ui_init();
   /* add user code end 2 */

   while (1)
   {
      /* add user code begin 3 */
      /* hands over key and encoder events. the ui callbacks run from here and not
         from the timer isr, so they may talk to the lcd over spi - a whole
         refresh, blocking, is fine in this context and would not be in an isr.
         the encoder hands over one detent per call, so a fast spin comes out as
         that many events rather than one lump. */
      app_input_poll();
      app_encoder_poll();

      /* and the two things that move on their own: the pack reading, which is
         taken on a timer, and everything the bluetooth module sends, which
         arrives whenever it feels like it. neither is allowed to do its work
         from an interrupt, so both are drained here.

         app_bt_poll() is where the whole serial stream is taken apart - the at
         answers, the lyric blocks and the connection status - and where the
         lyric lines are handed on to the screen. it is one call, in front of
         the ui, because a frame built from a lyric that landed after the draw
         would simply be a frame late. */
      app_battery_poll();
      app_bt_poll();
      app_amp_poll();

      /* then let the ui redraw if any of that moved anything. the menu ignores
         this - it only changes in response to an event - while the playing
         screen uses it to pick up the battery and the lyrics. */
      app_ui_poll();
      /* add user code end 3 */
   }
}

/* add user code begin 4 */
/* the printf stand-ins that used to live here are gone. the real ui layer took
   them over: app_ui.c defines app_key_short_press(), app_key_long_press() and
   app_encoder_step() as plain functions, overriding the weak defaults in
   app_input.c and app_encoder.c. defining them here as well would be a
   duplicate symbol at link time. */
/* add user code end 4 */
