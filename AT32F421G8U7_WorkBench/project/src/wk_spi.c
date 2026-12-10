/* add user code begin Header */
/**
  **************************************************************************
  * @file     wk_spi.c
  * @brief    work bench config program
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
#include "wk_spi.h"

/* add user code begin 0 */

/* add user code end 0 */

/**
  * @brief  init spi1 function
  * @param  none
  * @retval none
  */
void wk_spi1_init(void)
{
  /* add user code begin spi1_init 0 */

  /* add user code end spi1_init 0 */

  gpio_init_type gpio_init_struct;
  spi_init_type spi_init_struct;

  gpio_default_para_init(&gpio_init_struct);
  spi_default_para_init(&spi_init_struct);

  /* add user code begin spi1_init 1 */
  /* the mclk divider further down is the one number on this bus worth arguing
     about, because it is the one the panel has an opinion on.

     apb2 is 120mhz here, so /2 is 60mhz - the experiment currently in force.
     the panel is an ili9341, and its datasheet asks for a 100ns write cycle and
     a 150ns read cycle, which is 10mhz for writes and 6.7mhz for reads. 60mhz is
     six times the write limit and three times the 18mhz the vendor's own
     reference code gets away with, so this is a bench experiment and not a
     setting to ship on. read the failure modes below before blaming the driver.

     why anyone would: a whole 240x320 frame is about 165ms of wire time at /16,
     82ms at /8, 41ms at /4 and 20ms at /2. that is the time the screen is
     unavailable on every redraw, and it is what a knob being turned waits on.

     what goes wrong, in the order to look for it:
       - the WRITE side is first and most visible: a garbled or blank panel on
         the very first frame rather than later. at this clock the SCK/MOSI drive
         strength below matters as much as the divider, which is why both pins
         are now on the stronger setting - if it still fails, the edge rate is
         the limit rather than the divider;
       - the READ side has two victims. app_lcd_read_id() at boot reads the
         panel itself, and that one only costs a wrong line in the trace because
         nothing depends on it. the font chip's glyph bytes come back over this
         same bus and its clock limit is not written down anywhere, so a picture
         that is right with broken or missing glyphs is the font chip failing
         rather than the panel;
       - reads that mostly work with the occasional garbage byte are the same
         story: the slaves, not the mcu.

     backing off is this one line: /4 is 30mhz and is the setting this bus is
     known to hold, /8 is 15mhz and /16 is 7.5mhz. note it is generated, and the
     generator's own value is /8 - so a work bench regeneration drops the bus
     back to 15mhz and this has to be re-applied afterwards. */
  /* add user code end spi1_init 1 */

  /* configure the SCK pin */
  gpio_pin_mux_config(GPIOA, GPIO_PINS_SOURCE5, GPIO_MUX_0);
  gpio_init_struct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
  gpio_init_struct.gpio_out_type = GPIO_OUTPUT_PUSH_PULL;
  gpio_init_struct.gpio_mode = GPIO_MODE_MUX;
  gpio_init_struct.gpio_pins = GPIO_PINS_5;
  gpio_init_struct.gpio_pull = GPIO_PULL_NONE;
  gpio_init(GPIOA, &gpio_init_struct);

  /* configure the MISO pin */
  gpio_pin_mux_config(GPIOA, GPIO_PINS_SOURCE6, GPIO_MUX_0);
  gpio_init_struct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_MODERATE;
  gpio_init_struct.gpio_out_type = GPIO_OUTPUT_PUSH_PULL;
  gpio_init_struct.gpio_mode = GPIO_MODE_MUX;
  gpio_init_struct.gpio_pins = GPIO_PINS_6;
  gpio_init_struct.gpio_pull = GPIO_PULL_NONE;
  gpio_init(GPIOA, &gpio_init_struct);

  /* configure the MOSI pin */
  gpio_pin_mux_config(GPIOA, GPIO_PINS_SOURCE7, GPIO_MUX_0);
  gpio_init_struct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
  gpio_init_struct.gpio_out_type = GPIO_OUTPUT_PUSH_PULL;
  gpio_init_struct.gpio_mode = GPIO_MODE_MUX;
  gpio_init_struct.gpio_pins = GPIO_PINS_7;
  gpio_init_struct.gpio_pull = GPIO_PULL_NONE;
  gpio_init(GPIOA, &gpio_init_struct);

  /* configure param */
  spi_init_struct.transmission_mode = SPI_TRANSMIT_FULL_DUPLEX;
  spi_init_struct.master_slave_mode = SPI_MODE_MASTER;
  spi_init_struct.frame_bit_num = SPI_FRAME_8BIT;
  spi_init_struct.first_bit_transmission = SPI_FIRST_BIT_MSB;
  spi_init_struct.mclk_freq_division = SPI_MCLK_DIV_2;
  spi_init_struct.clock_polarity = SPI_CLOCK_POLARITY_LOW;
  spi_init_struct.clock_phase = SPI_CLOCK_PHASE_1EDGE;
  spi_init_struct.cs_mode_selection = SPI_CS_SOFTWARE_MODE;
  spi_init(SPI1, &spi_init_struct);

  spi_i2s_dma_transmitter_enable(SPI1, TRUE);

  /* add user code begin spi1_init 2 */
  /* the generated line just above asks for spi-transmit dma, and main() then
     arms dma1 channel 3 with a buffer of two thousand zeroes - so a burst would
     go out onto the bus during startup, clocked into whichever slave the shared
     chip select is pointing at. 0x00 is a no-op command and the board's data
     lines are no longer crossed, so that burst would be harmless rather than the
     short it used to be - but two thousand clocked bytes nobody asked for is
     still not a thing to leave running.

     app_lcd.c polls the peripheral rather than driving it from dma, so nothing
     needs the request. it goes back off here, before main() arms the channel,
     and app_lcd_init() parks the channel as well. both halves go back together
     the day the panel driver moves to dma. */
  spi_i2s_dma_transmitter_enable(SPI1, FALSE);
  /* add user code end spi1_init 2 */
  
  spi_enable(SPI1, TRUE);

  /* add user code begin spi1_init 3 */

  /* add user code end spi1_init 3 */
}

/* add user code begin 1 */

/* add user code end 1 */
