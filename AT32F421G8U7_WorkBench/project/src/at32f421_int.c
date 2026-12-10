/* add user code begin Header */
/**
  **************************************************************************
  * @file     at32f421_int.c
  * @brief    main interrupt service routines.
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

/* includes ------------------------------------------------------------------*/
#include "at32f421_int.h"
/* private includes ----------------------------------------------------------*/
/* add user code begin private includes */
#include "app_input.h"
#include "app_encoder.h"
#include "app_battery.h"
#include "app_bt.h"
#include "app_amp.h"
#include "app_player.h"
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
/* BRING-UP ONLY. report a fault over usart1 instead of sitting in a silent
   while(1).

   a fault that says nothing looks exactly like a hang, and the two need
   completely different investigations - so silence here is the worst possible
   behaviour. this deliberately bypasses printf and the c library: nothing in
   here should be able to fault in turn. delete it once the board is stable. */
static void fault_char(const char c)
{
  while(usart_flag_get(USART1, USART_TDBE_FLAG) == RESET);
  usart_data_transmit(USART1, (uint16_t)c);
}

static void fault_text(const char *text)
{
  while(*text != '\0')
  {
    fault_char(*text);
    text++;
  }
}

static void fault_hex(uint32_t value)
{
  static const char digits[16] = "0123456789abcdef";
  int8_t shift;

  for(shift = 28; shift >= 0; shift -= 4)
  {
    fault_char(digits[(uint8_t)((value >> (uint8_t)shift) & 0x0Fu)]);
  }
}

static void fault_report(const char *who)
{
  fault_text("\r\n*** ");
  fault_text(who);
  fault_text(" ***\r\n");

  /* the status registers say what kind of fault it was, and the fault address
     registers say where. without them a fault report is just a cliff edge. */
  fault_text("cfsr="); fault_hex(SCB->CFSR);
  fault_text(" hfsr="); fault_hex(SCB->HFSR);
  fault_text(" mmfar="); fault_hex(SCB->MMFAR);
  fault_text(" bfar="); fault_hex(SCB->BFAR);
  fault_text("\r\n");

  /* busy faulting or not, the rail may still be up and the key still works, so
     keep the key scan alive rather than spinning in the dark */
  while(1)
  {
    app_input_tick_1ms();
  }
}

/* add user code end 0 */

/* external variables ---------------------------------------------------------*/
/* add user code begin external variables */

/* add user code end external variables */

/**
  * @brief  this function handles nmi exception.
  * @param  none
  * @retval none
  */
void NMI_Handler(void)
{
  /* add user code begin NonMaskableInt_IRQ 0 */

  /* add user code end NonMaskableInt_IRQ 0 */

  /* add user code begin NonMaskableInt_IRQ 1 */

  /* add user code end NonMaskableInt_IRQ 1 */
}

/**
  * @brief  this function handles hard fault exception.
  * @param  none
  * @retval none
  */
void HardFault_Handler(void)
{
  /* add user code begin HardFault_IRQ 0 */
  fault_report("hard fault");
  /* add user code end HardFault_IRQ 0 */
  /* go to infinite loop when hard fault exception occurs */
  while (1)
  {
    /* add user code begin W1_HardFault_IRQ 0 */

    /* add user code end W1_HardFault_IRQ 0 */
  }
}


/**
  * @brief  this function handles memory manage exception.
  * @param  none
  * @retval none
  */
void MemManage_Handler(void)
{
  /* add user code begin MemoryManagement_IRQ 0 */
  fault_report("memory management fault");
  /* add user code end MemoryManagement_IRQ 0 */
  /* go to infinite loop when memory manage exception occurs */
  while (1)
  {
    /* add user code begin W1_MemoryManagement_IRQ 0 */

    /* add user code end W1_MemoryManagement_IRQ 0 */
  }
}

/**
  * @brief  this function handles bus fault exception.
  * @param  none
  * @retval none
  */
void BusFault_Handler(void)
{
  /* add user code begin BusFault_IRQ 0 */
  fault_report("bus fault");
  /* add user code end BusFault_IRQ 0 */
  /* go to infinite loop when bus fault exception occurs */
  while (1)
  {
    /* add user code begin W1_BusFault_IRQ 0 */

    /* add user code end W1_BusFault_IRQ 0 */
  }
}

/**
  * @brief  this function handles usage fault exception.
  * @param  none
  * @retval none
  */
void UsageFault_Handler(void)
{
  /* add user code begin UsageFault_IRQ 0 */
  fault_report("usage fault");
  /* add user code end UsageFault_IRQ 0 */
  /* go to infinite loop when usage fault exception occurs */
  while (1)
  {
    /* add user code begin W1_UsageFault_IRQ 0 */

    /* add user code end W1_UsageFault_IRQ 0 */
  }
}

/**
  * @brief  this function handles svcall exception.
  * @param  none
  * @retval none
  */
void SVC_Handler(void)
{
  /* add user code begin SVCall_IRQ 0 */

  /* add user code end SVCall_IRQ 0 */
  /* add user code begin SVCall_IRQ 1 */

  /* add user code end SVCall_IRQ 1 */
}

/**
  * @brief  this function handles debug monitor exception.
  * @param  none
  * @retval none
  */
void DebugMon_Handler(void)
{
  /* add user code begin DebugMonitor_IRQ 0 */

  /* add user code end DebugMonitor_IRQ 0 */
  /* add user code begin DebugMonitor_IRQ 1 */

  /* add user code end DebugMonitor_IRQ 1 */
}

/**
  * @brief  this function handles pendsv_handler exception.
  * @param  none
  * @retval none
  */
void PendSV_Handler(void)
{
  /* add user code begin PendSV_IRQ 0 */

  /* add user code end PendSV_IRQ 0 */
  /* add user code begin PendSV_IRQ 1 */

  /* add user code end PendSV_IRQ 1 */
}


/**
  * @brief  this function handles systick handler.
  * @param  none
  * @retval none
  */
void SysTick_Handler(void)
{
  /* add user code begin SysTick_IRQ 0 */

  /* add user code end SysTick_IRQ 0 */

  /* add user code begin SysTick_IRQ 1 */

  /* add user code end SysTick_IRQ 1 */
}

/**
  * @brief  this function handles EXINT Line 15 ~ 4 handler.
  * @param  none
  * @retval none
  */
void EXINT15_4_IRQHandler(void)
{
  /* add user code begin EXINT15_4_IRQ 0 */

  /* add user code end EXINT15_4_IRQ 0 */

  if(exint_interrupt_flag_get(EXINT_LINE_5) != RESET)
  {
    /* add user code begin EXINT_LINE_5 */
    /* clear flag */
    exint_flag_clear(EXINT_LINE_5);
    /* add user code end EXINT_LINE_5 */ 
  }

  /* add user code begin EXINT15_4_IRQ 1 */

  /* add user code end EXINT15_4_IRQ 1 */
}

/**
  * @brief  this function handles DMA1 Channel 3 & 2 handler.
  * @param  none
  * @retval none
  */
void DMA1_Channel3_2_IRQHandler(void)
{
  /* add user code begin DMA1_Channel3_2_IRQ 0 */

  /* add user code end DMA1_Channel3_2_IRQ 0 */

  if(dma_interrupt_flag_get(DMA1_FDT3_FLAG) != RESET)
  {   
    /* add user code begin DMA1_FDT3_FLAG */
    /* handle full data transfer and clear flag */
    dma_flag_clear(DMA1_FDT3_FLAG);
    /* add user code end DMA1_FDT3_FLAG */ 
  }

  /* add user code begin DMA1_Channel3_2_IRQ 1 */

  /* add user code end DMA1_Channel3_2_IRQ 1 */
}

/**
  * @brief  this function handles USART2 handler.
  * @param  none
  * @retval none
  */
void USART2_IRQHandler(void)
{
  /* add user code begin USART2_IRQ 0 */
  /* the overrun drain must NOT go here. clearing it is the read-sts-then-read-dt
     sequence, and that same sequence clears IDLEF - so doing it before the idle
     test below made app_bt_idle_handler() unreachable and every answer the
     module sent sat in the dma ring unread. see the note in IRQ 1. */
  /* add user code end USART2_IRQ 0 */

  if(usart_interrupt_flag_get(USART2, USART_IDLEF_FLAG) != RESET)
  {
    /* add user code begin USART2_USART_IDLEF_FLAG */
    /* clear flag */
    usart_flag_clear(USART2, USART_IDLEF_FLAG);

    /* the bluetooth module. a burst has just gone quiet on usart2 rx, and that
       silence is the only frame delimiter the module gives us - the receiver is
       wired to dma1 channel 5 in circular mode over dma1_channel5_rx_buf
       (DMA1_CHANNEL5_BUF_BYTES, 512 today), and the dma cannot see silence.

       everything the module says arrives here: its at answers, and the <GC>
       lyric blocks with the <QM> track data beside them. app_bt_idle_handler()
       does exactly one thing with any of it - it works out how far the writer
       has got and leaves that number for the main loop. the bytes stay in the
       ring and the parsing happens there. do not be tempted to parse here - this
       handler is a few microseconds, it is the only interrupt this port gets,
       and the key scan shares this chip with far more important work than a
       lyric line.

       note the tx side of this same port carries the input mode, the volume and
       the transport commands, and it is polled from app_bt.c rather than
       driven from here. one port, two directions, two unrelated jobs. */
    app_bt_idle_handler();
    /* add user code end USART2_USART_IDLEF_FLAG */
  }

  /* add user code begin USART2_IRQ 1 */
  /* drain an overrun left from the window before dma1 channel 5 was armed. the
     flag is sticky and the byte that set it is already lost, so all this does is
     stop it tripping the next interrupt.

     THIS HAS TO SIT BELOW THE IDLE CHECK. usart_flag_clear() for any of the
     error and idle flags is a read of sts followed by a read of dt, and that
     same sequence clears IDLEF. this handler used to run it first, which meant
     the idle test a few lines up always answered "not set": the module's
     answers arrived, the dma wrote them into the ring, and nothing ever looked
     at them. the driver then presents exactly as a module that never answers,
     and app_bt.c keeps probing with AT forever.

     usart_flag_get() reads sts directly and is not gated by the interrupt
     enables - unlike usart_interrupt_flag_get(), which is - so it is the right
     test here. */
  if(usart_flag_get(USART2, USART_ROERR_FLAG) != RESET)
  {
    usart_flag_clear(USART2, USART_ROERR_FLAG);
  }
  /* add user code end USART2_IRQ 1 */
}

/**
  * @brief  this function handles I2C2 Event handler.
  * @param  none
  * @retval none
  */
void I2C2_EVT_IRQHandler(void)
{
  /* add user code begin I2C2_EVT_IRQ 0 */

  /* add user code end I2C2_EVT_IRQ 0 */

  /* add user code begin I2C2_EVT_IRQ 1 */

  /* add user code end I2C2_EVT_IRQ 1 */
}

/* add user code begin 1 */

/**
  * @brief  this function handles TMR16 global interrupt.
  * @param  none
  * @retval none
  * @note   the key scan, the encoder scan, the battery clock, the bluetooth
  *         driver's clock and the amplifier's, each in its own module. this is
  *         the only place the 1ms ticks are wired up. declared clear of the
  *         generated handlers above so a work bench regeneration leaves it
  *         alone. the order does not matter: none of them reads another's tick,
  *         and the only thing that crosses between them - the key's held level,
  *         which the playing screen reads while the knob turns - is read from
  *         the main loop rather than from in here.
  *
  *         both of the last two are a counter and nothing else. what reads them
  *         runs from the main loop, because it blocks on a wire - usart2 one
  *         byte at a time, i2c2 a whole transfer at a time.
  */
void TMR16_GLOBAL_IRQHandler(void)
{
  if(tmr_interrupt_flag_get(TMR16, TMR_OVF_FLAG) != RESET)
  {
    /* clear flag */
    tmr_flag_clear(TMR16, TMR_OVF_FLAG);

    app_input_tick_1ms();
    app_encoder_tick_1ms();
    app_battery_tick_1ms();
    app_bt_tick_1ms();
    app_amp_tick_1ms();
    app_player_tick_1ms();
  }
}

/* add user code end 1 */
