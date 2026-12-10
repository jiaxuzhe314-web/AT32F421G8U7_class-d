/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_encoder.c
  * @brief    rotary encoder (ec11) input handling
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
#include "app_encoder.h"

/* add user code begin 0 */
/* the a1/b1 phases sit on gpioB with no internal pull, because the board
   pulls them up itself - the power key rides its own 10k the same way, see
   wk_gpio.c. nothing here may switch an internal pull on.

   at rest both phases read high, i.e. "11". that is what enc_prev_valid is
   there for: seeding enc_prev_ab with 0 would read that resting "11" as a move
   out of "00" and hand the ui a phantom detent on the first tick.

   everything below runs off the tmr16 1ms overflow interrupt and must stay
   short: a tick is 120000 cycles at 120mhz and the whole decode is a few
   dozen. the ui callback is not called from here - detents are queued and
   handed over by app_encoder_poll() in the main loop. */
/* add user code end 0 */

/* private typedef -----------------------------------------------------------*/
/* add user code begin private typedef */

/* add user code end private typedef */

/* private define ------------------------------------------------------------*/
/* add user code begin private define */
/* saturation bound for the step accumulator.

   this is deliberately small. the number that matters is not how many detents
   a hand can make, it is how many the main loop can act on before the queue
   becomes a backlog: every step is a screen repaint in the menu and a redraw
   plus, for some pages, an i2c or usart command. a tired 1000 step bound did
   the opposite - a fast spin filled it and the ui then spent whole seconds
   draining it, which reads as a hang and starves the bluetooth rx ring while
   it happens. a pass is milliseconds and the panel cannot draw more than a
   handful of frames in one, so anything past this is dropped rather than
   replayed late. */
#define ENC_STEP_LIMIT     32
/* how many detents one main loop pass hands over. the rest stay queued and go
   out on the next pass, so a burst cannot hold the main loop inside
   app_encoder_poll() while bluetooth, the display and the power key wait. */
#define ENC_STEPS_PER_POLL 4
/* add user code end private define */

/* private macro -------------------------------------------------------------*/
/* add user code begin private macro */

/* add user code end private macro */

/* private variables ---------------------------------------------------------*/
/* add user code begin private variables */

/* only enc_steps and enc_enabled cross the isr/main boundary and carry
   volatile. everything else is touched from the isr alone; the main loop only
   reaches those from inside a critical section. */
static uint8_t enc_prev_ab;
static uint8_t enc_prev_valid;  /* 0 until the first real reading seeds enc_prev_ab */
static int8_t  enc_accum;       /* quarter-state run not yet worth a detent */
static volatile int16_t enc_steps;
static volatile uint8_t enc_enabled;

/* state = (prev_ab << 2) | curr_ab, with ab = (a1 << 1) | b1.
   a legal move changes one bit at a time and walks the array in order; a
   two-bit jump is bounce or a missed sample and scores zero. bounce between
   two neighbouring states cancels itself out, which is the debounce. */
static const int8_t quad_table[16] =
{
   0, -1,  1,  0,
   1,  0,  0, -1,
  -1,  0,  0,  1,
   0,  1, -1,  0
};

/* add user code end private variables */

/* private function prototypes -----------------------------------------------*/
/* add user code begin function prototypes */
static void enc_add_step(int8_t dir);
static uint8_t enc_take_step(int8_t *step);
/* add user code end function prototypes */

/* private user code ---------------------------------------------------------*/
/* add user code begin 1 */

/**
  * @brief  queue one detent of rotation
  * @param  dir: +1 or -1
  * @retval none
  */
static void enc_add_step(int8_t dir)
{
  if(dir > 0)
  {
    if(enc_steps < ENC_STEP_LIMIT) enc_steps++;
  }
  else
  {
    if(enc_steps > -ENC_STEP_LIMIT) enc_steps--;
  }
}

/**
  * @brief  pop one queued detent
  * @param  step: filled with +1 or -1 when one was waiting
  * @retval 1 if a detent was taken, 0 when the queue was empty
  */
static uint8_t enc_take_step(int8_t *step)
{
  uint8_t got = 0;

  /* one detent at a time rather than a snapshot-and-clear. the caller drains
     this in a loop, so a burst of turns landing between two main loop passes
     comes out as that many events instead of one clamped aggregate - which is
     also why nothing is lost here. */
  __disable_irq();
  if(enc_steps > 0)
  {
    enc_steps--;
    *step = 1;
    got = 1;
  }
  else if(enc_steps < 0)
  {
    enc_steps++;
    *step = -1;
    got = 1;
  }
  __enable_irq();

  return got;
}

/* add user code end 1 */

/**
  * @brief  initialise the encoder module
  * @param  none
  * @retval none
  */
void app_encoder_init(void)
{
  /* add user code begin app_encoder_init 0 */

  /* add user code end app_encoder_init 0 */

  /* the encoder must be seeded from the first real sample, which
     app_encoder_tick_1ms() does on its first call - not from here, where no
     pin has been read yet */
  enc_prev_ab = 0;
  enc_prev_valid = 0;
  enc_accum = 0;
  enc_steps = 0;

  /* boot is not run mode, so the gate starts shut and app_input opens it */
  enc_enabled = 0;

  /* add user code begin app_encoder_init 1 */

  /* add user code end app_encoder_init 1 */
}

/**
  * @brief  run one 1ms scan of the encoder
  * @param  none
  * @retval none
  * @note   called from the tmr16 overflow interrupt. no delays, no printf,
  *         no spi and no ui callbacks in here.
  */
void app_encoder_tick_1ms(void)
{
  /* add user code begin app_encoder_tick_1ms 0 */

  /* add user code end app_encoder_tick_1ms 0 */

  uint16_t snap;
  uint8_t curr_ab;
  int8_t step;

  /* both phases are on the same port, so one read of the input register puts
     them on the same instant instead of two reads a few cycles apart */
  snap = gpio_input_data_read(GPIOB);
  curr_ab = (uint8_t)(((snap & A1_PIN) ? 2U : 0U) | ((snap & B1_PIN) ? 1U : 0U));

  /* the first reading has no predecessor. seeding enc_prev_ab with 0 instead
     would read a resting "11" as a transition and emit a phantom step. */
  if(enc_prev_valid == 0)
  {
    enc_prev_ab = curr_ab;
    enc_prev_valid = 1;
    return;
  }

  if(curr_ab == enc_prev_ab) return;

  step = quad_table[(uint8_t)((enc_prev_ab << 2) | curr_ab)];

  /* the history advances whether or not the gate is open. that is what makes
     re-enabling clean: the decode never resumes from a stale phase, so a turn
     made while powered down cannot surface as a detent the instant run mode
     starts. */
  enc_prev_ab = curr_ab;

  if(step == 0 || enc_enabled == 0) return;

  if(step > 0)
  {
    /* reversing resets the run rather than unwinding it: a slow wiggle across
       a detent boundary must not accumulate into a step. the price is that a
       deliberate turn which never completes a detent is dropped as well. */
    if(enc_accum < 0) enc_accum = 0;
    if(++enc_accum >= ENC_TRANS_PER_DETENT)
    {
      enc_accum = 0;
      enc_add_step(1);
    }
  }
  else
  {
    if(enc_accum > 0) enc_accum = 0;
    if(--enc_accum <= -ENC_TRANS_PER_DETENT)
    {
      enc_accum = 0;
      enc_add_step(-1);
    }
  }

  /* add user code begin app_encoder_tick_1ms 1 */

  /* add user code end app_encoder_tick_1ms 1 */
}

/**
  * @brief  start handing detents to the ui layer
  * @param  none
  * @retval none
  */
void app_encoder_enable(void)
{
  __disable_irq();
  enc_accum = 0;      /* a half detent from before run mode is not a ui action */
  enc_steps = 0;      /* and neither is anything queued while gated */
  enc_enabled = 1;
  __enable_irq();
}

/**
  * @brief  stop handing detents to the ui layer
  * @param  none
  * @retval none
  * @note   the queue is dropped too, so a turn already in flight cannot move
  *         the ui once power is on its way down.
  */
void app_encoder_disable(void)
{
  __disable_irq();
  enc_enabled = 0;
  enc_steps = 0;
  enc_accum = 0;
  __enable_irq();
}

/**
  * @brief  hand queued detents to the ui layer
  * @param  none
  * @retval none
  * @note   call from the main loop. the callback is invoked outside the
  *         critical section so it can take as long as it likes.
  *
  *         at most ENC_STEPS_PER_POLL of them, not the whole queue. a step can
  *         mean an i2c write, a usart command and a menu that used to repaint
  *         on the spot, so draining a burst in one pass held the main loop here
  *         for as long as the backlog lasted - seconds, in the worst case. what
  *         is left stays queued and is taken on the next pass, which the main
  *         loop reaches in milliseconds.
  */
void app_encoder_poll(void)
{
  /* add user code begin app_encoder_poll 0 */

  /* add user code end app_encoder_poll 0 */

  int8_t  step;
  uint8_t i;

  for(i = 0u; i < ENC_STEPS_PER_POLL; i++)
  {
    if(enc_take_step(&step) == 0u) break;

    app_encoder_step(step);
  }

  /* add user code begin app_encoder_poll 1 */

  /* add user code end app_encoder_poll 1 */
}

/* add user code begin 2 */
/* weak default. the ui layer overrides this once it exists. */
__WEAK void app_encoder_step(int8_t delta)
{
  UNUSED(delta);
}
/* add user code end 2 */
