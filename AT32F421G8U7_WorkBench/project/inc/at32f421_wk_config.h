/* add user code begin Header */
/**
  **************************************************************************
  * @file     at32f421_wk_config.h
  * @brief    header file of work bench config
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

/* define to prevent recursive inclusion -----------------------------------*/
#ifndef __AT32F421_WK_CONFIG_H
#define __AT32F421_WK_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

/* includes -----------------------------------------------------------------------*/
#include "stdio.h"
#include "at32f421.h"

/* private includes -------------------------------------------------------------*/
/* add user code begin private includes */

/* add user code end private includes */

/* exported types -------------------------------------------------------------*/
/* add user code begin exported types */

/* add user code end exported types */

/* exported constants --------------------------------------------------------*/
/* add user code begin exported constants */

/* add user code end exported constants */

/* exported macro ------------------------------------------------------------*/
/* add user code begin exported macro */
/* dma buffer size, in byte */
#define DMA1_CHANNEL3_BUF_BYTES   2048   /* spi1_tx -> lcd */
#define DMA1_CHANNEL5_BUF_BYTES   512    /* usart2_rx */

/* dma buffer, defined in wk_dma.c */
extern uint8_t dma1_channel3_tx_buf[DMA1_CHANNEL3_BUF_BYTES];
extern uint8_t dma1_channel5_rx_buf[DMA1_CHANNEL5_BUF_BYTES];
/* add user code end exported macro */

/* add user code begin dma define */
/* user can only modify the dma define value */
//#define DMA1_CHANNEL1_BUFFER_SIZE   0
//#define DMA1_CHANNEL1_MEMORY_BASE_ADDR   0
//#define DMA1_CHANNEL1_PERIPHERAL_BASE_ADDR  0

//#define DMA1_CHANNEL2_BUFFER_SIZE   0
//#define DMA1_CHANNEL2_MEMORY_BASE_ADDR   0
//#define DMA1_CHANNEL2_PERIPHERAL_BASE_ADDR   0

#define DMA1_CHANNEL3_BUFFER_SIZE   DMA1_CHANNEL3_BUF_BYTES
#define DMA1_CHANNEL3_MEMORY_BASE_ADDR   ((uint32_t)dma1_channel3_tx_buf)
//#define DMA1_CHANNEL3_PERIPHERAL_BASE_ADDR   0

//#define DMA1_CHANNEL4_BUFFER_SIZE   0
//#define DMA1_CHANNEL4_MEMORY_BASE_ADDR   0
//#define DMA1_CHANNEL4_PERIPHERAL_BASE_ADDR   0

#define DMA1_CHANNEL5_BUFFER_SIZE   DMA1_CHANNEL5_BUF_BYTES
#define DMA1_CHANNEL5_MEMORY_BASE_ADDR   ((uint32_t)dma1_channel5_rx_buf)
//#define DMA1_CHANNEL5_PERIPHERAL_BASE_ADDR   0
/* add user code end dma define */

/* Private defines -------------------------------------------------------------*/
#define LCD_CS_PIN    GPIO_PINS_4
#define LCD_CS_GPIO_PORT    GPIOA
#define LCD_DC_PIN    GPIO_PINS_0
#define LCD_DC_GPIO_PORT    GPIOB
#define ADC_PIN    GPIO_PINS_1
#define ADC_GPIO_PORT    GPIOB
#define LCD_BLK_PIN    GPIO_PINS_8
#define LCD_BLK_GPIO_PORT    GPIOA
#define POWER_PIN    GPIO_PINS_10
#define POWER_GPIO_PORT    GPIOA
#define ADC_CTRL_PIN    GPIO_PINS_15
#define ADC_CTRL_GPIO_PORT    GPIOA
#define PDN0_PIN    GPIO_PINS_3
#define PDN0_GPIO_PORT    GPIOB
#define RESTBT_PIN    GPIO_PINS_4
#define RESTBT_GPIO_PORT    GPIOB
#define KEY_PIN    GPIO_PINS_5
#define KEY_GPIO_PORT    GPIOB
#define B1_PIN    GPIO_PINS_6
#define B1_GPIO_PORT    GPIOB
#define A1_PIN    GPIO_PINS_7
#define A1_GPIO_PORT    GPIOB

/* exported functions ------------------------------------------------------- */
  /* system clock config. */
  void wk_system_clock_config(void);

  /* config periph clock. */
  void wk_periph_clock_config(void);

  /* nvic config. */
  void wk_nvic_config(void);

/* add user code begin exported functions */

/* add user code end exported functions */

#ifdef __cplusplus
}
#endif

#endif
