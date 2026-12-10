/* add user code begin Header */
/**
  **************************************************************************
  * @file     wk_gpio.c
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
#include "wk_gpio.h"

/* add user code begin 0 */

/* add user code end 0 */

/**
  * @brief  init gpio_input/gpio_output/gpio_analog/eventout function.
  * @param  none
  * @retval none
  */
void wk_gpio_config(void)
{
  /* add user code begin gpio_config 0 */

  /* add user code end gpio_config 0 */

  gpio_init_type gpio_init_struct;
  gpio_default_para_init(&gpio_init_struct);

  /* add user code begin gpio_config 1 */
  /* pb5 idles high on the board's own 10k pull-up, so the internal one stays
     off: in parallel it would only burn extra current for the whole of every
     hold, and this key is held for seconds at a time to latch power and to
     shut down.
     set here as well as in wk_exint_config(): this copy survives a work bench
     regeneration that drops the exint setup.
     the encoder phases are the same story - a1/b1 ride the board's own
     pull-ups too, which is why that generated block below says no pull. it is
     outside a user section, so keep it on "no pull" on the gpio page as well,
     or the next regeneration quietly adds current back. */
  gpio_default_para_init(&gpio_init_struct);
  gpio_init_struct.gpio_mode = GPIO_MODE_INPUT;
  gpio_init_struct.gpio_pins = KEY_PIN;
  gpio_init_struct.gpio_pull = GPIO_PULL_NONE;
  gpio_init(KEY_GPIO_PORT, &gpio_init_struct);

  /* hold the backlight line down from the first moment the firmware can touch
     it.

     wk_tmr1_init() turns pa8 into the tmr1 channel 1 output, but that runs
     after the adc calibration and the ertc setup - milliseconds during which
     the pin would otherwise sit as a floating input, and a backlight driver
     that reads a float as "on" flashes the panel on every reset. doing it here
     is as early as it gets: the gpioa clock only comes up a few lines above
     this function.

     once the timer is driving the pin the pull stops mattering, the output
     stage wins. and it is only a weak pull: if the driver board has its own
     pull-up on this line, no internal setting will beat it and only a resistor
     on that board will do. */
  gpio_init_struct.gpio_mode = GPIO_MODE_INPUT;
  gpio_init_struct.gpio_pins = LCD_BLK_PIN;
  gpio_init_struct.gpio_pull = GPIO_PULL_DOWN;
  gpio_init(LCD_BLK_GPIO_PORT, &gpio_init_struct);
  /* add user code end gpio_config 1 */

  /* gpio input config */
  gpio_init_struct.gpio_mode = GPIO_MODE_INPUT;
  gpio_init_struct.gpio_pins = B1_PIN | A1_PIN;
  gpio_init_struct.gpio_pull = GPIO_PULL_NONE;
  gpio_init(GPIOB, &gpio_init_struct);

  /* gpio output config */
  gpio_bits_reset(GPIOA, LCD_CS_PIN | POWER_PIN | ADC_CTRL_PIN);
  gpio_bits_reset(GPIOB, LCD_DC_PIN | PDN0_PIN | RESTBT_PIN);

  gpio_init_struct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_MODERATE;
  gpio_init_struct.gpio_out_type = GPIO_OUTPUT_PUSH_PULL;
  gpio_init_struct.gpio_mode = GPIO_MODE_OUTPUT;
  gpio_init_struct.gpio_pins = LCD_CS_PIN | POWER_PIN | ADC_CTRL_PIN;
  gpio_init_struct.gpio_pull = GPIO_PULL_NONE;
  gpio_init(GPIOA, &gpio_init_struct);

  gpio_init_struct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_MODERATE;
  gpio_init_struct.gpio_out_type = GPIO_OUTPUT_PUSH_PULL;
  gpio_init_struct.gpio_mode = GPIO_MODE_OUTPUT;
  gpio_init_struct.gpio_pins = LCD_DC_PIN | PDN0_PIN | RESTBT_PIN;
  gpio_init_struct.gpio_pull = GPIO_PULL_NONE;
  gpio_init(GPIOB, &gpio_init_struct);

  /* add user code begin gpio_config 2 */

  /* add user code end gpio_config 2 */
}

/* add user code begin 1 */

/* add user code end 1 */
