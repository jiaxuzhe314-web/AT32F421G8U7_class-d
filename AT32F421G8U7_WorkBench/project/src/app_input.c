/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_input.c
  * @brief    power key input handling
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

/* Includes ------------------------------------------------------------------*/
#include "app_input.h"
#include "app_encoder.h"
#include "app_backend.h"
#include "app_battery.h"

/* add user code begin 0 */
/* the key holds power while it is down, so the mcu only keeps running once
   POWER is latched high. everything below runs off the tmr16 1ms overflow
   interrupt and must stay short: a tick is 120000 cycles at 120mhz and the
   whole state machine is a few hundred.

   one key carries four gestures, and they are told apart by how long it is
   held and whether the knob moved while it was:

     short press    released inside RUN_SHORT_MS. sent at once unless a click
                    window is open, in which case it waits in case a second
                    click turns the pair into a double
     double click   two short presses inside that window. the first is spent on
                    the pair rather than sent, so a double click is one event
                    and not three
     long press     held RUN_SHORT_MS..RUN_LONG_MS. what the ui does with it is
                    the ui's business
     seek           held, and the encoder turned. this one is not an event of
                    its own: the ui notices through app_key_is_down(), issues
                    the command, and calls app_key_seek_note() to spend the
                    press - so its release makes nothing, and the shutdown hold
                    starts over from that detent

   that last one is why press_tick is written from the main loop as well as
   from in here. it is also why the click window is a variable: a screen that
   wants a double click has to wait for one, and a screen that does not should
   not be made slow by it.

   power writes happen here and nowhere else. a single writer keeps the latch
   off the main loop's critical path, so a slow lcd refresh can never delay a
   power-off. that also means app_input_poll() must not touch POWER.

   the backlight is switched off from here too, and for the same reason: it has
   to go dark the instant power starts dropping, so it cannot wait for the main
   loop to notice. that is why the backlight's power state lives in app_backend
   rather than in the ui - the ui never runs in this interrupt, and when a real
   panel arrives its own blanking will have to be done from the main loop. */
/* add user code end 0 */

/* private typedef -----------------------------------------------------------*/
/* add user code begin private typedef */
typedef enum
{
  S_BOOT_ARM = 0,     /* powered up, waiting for the key to latch power */
  S_BOOT_WAIT_REL,    /* power latched, waiting for the key to come back up */
  S_RUN,              /* normal operation */
  S_SHUT_WAIT_REL     /* power already dropped, waiting for the key */
} app_input_state_type;

/* where a click is in its life. only ever touched from the 1ms interrupt. */
typedef enum
{
  CLICK_NONE = 0,     /* nothing waiting */
  CLICK_PENDING,      /* a short release is on hold, its window is running */
  CLICK_PAIR          /* a second press came down inside the window, so a double
                         is now what this pair means and the expiry is off */
} app_click_state_type;
/* add user code end private typedef */

/* private define ------------------------------------------------------------*/
/* add user code begin private define */

/* add user code end private define */

/* private macro -------------------------------------------------------------*/
/* add user code begin private macro */

/* add user code end private macro */

/* private variables ---------------------------------------------------------*/
/* add user code begin private variables */

/* one timebase for everything. hold times are "ms_tick - press_tick" instead of
   a counter that keeps counting across states, because such a counter carries
   the boot hold straight into run mode and powers the unit off the instant it
   finishes latching.

   there is no separate shutdown countdown to clear, either: the shutdown
   hold is that same subtraction. clearing it therefore means moving the
   baseline forward, which is what app_key_seek_note() does. */
static volatile uint32_t ms_tick;

/* volatile because it is written from the main loop as well now, by
   app_key_seek_note(), and read here - drop the qualifier and the interrupt
   can read a stale copy under optimisation. */
static volatile uint32_t press_tick;

static app_input_state_type input_state;

/* key debounce. key_stable doubles as the "is the key down" answer the ui asks
   for through app_key_is_down(), so it is volatile for the same reason. */
static volatile uint8_t key_stable;  /* debounced level, 1 = pressed */
static uint8_t key_last_raw;
static uint8_t key_count;

/* where the click in progress is. touched only from the interrupt. */
static app_click_state_type click_state;
static uint32_t             click_tick;   /* when CLICK_PENDING began */

/* how long a short release waits for a second click before being sent on its
   own. zero means send it at once, which is what this did before double clicks
   existed - see app_input_click_window_set(). */
static uint16_t click_window_ms;

/* set by app_key_seek_note() the moment the ui spends a held press on the
   knob. while it is set the release that ends that press makes no event at all,
   and press_tick has already been moved forward. */
static volatile uint8_t key_modifier;

/* pending events, saturating so that two presses landing in the same main loop
   pass cannot collapse into one */
static volatile uint8_t short_cnt;
static volatile uint8_t long_cnt;
static volatile uint8_t double_cnt;

/* set when the shutdown hold fires, drained by app_input_poll(). the work it
   triggers - writing the settings to flash - takes tens of milliseconds and
   stops the chip dead, so it cannot happen in here. */
static volatile uint8_t shutdown_flag;

/* set when the boot hold latches power, drained by app_input_poll(). this is
   what lets the rest of the system start devices that are deliberately held
   off until the rail is real - the bluetooth module's reset is the first one. */
static volatile uint8_t power_on_flag;

/* add user code end private variables */

/* private function prototypes -----------------------------------------------*/
/* add user code begin function prototypes */
static void app_key_threshold_check(void);
static void app_key_edge(uint8_t pressed);
/* add user code end function prototypes */

/* private user code ---------------------------------------------------------*/
/* add user code begin 1 */

/**
  * @brief  act on a hold that has reached a threshold
  * @param  none
  * @retval none
  * @note   called before the debounce update, so a release landing on the very
  *         same tick as the threshold still lets the threshold win. otherwise
  *         letting go at 4999ms could fall through to the release handler and
  *         be discarded as invalid instead of powering the unit off.
  */
static void app_key_threshold_check(void)
{
  if(key_stable == 0) return;

  if(input_state == S_BOOT_ARM)
  {
    if((ms_tick - press_tick) >= BOOT_LATCH_MS)
    {
      /* the pack has to vouch for the rail before it is latched: no reading
         yet, or APP_BATTERY_BOOT_PERCENT or less, and the unit does not stay
         on. a pass is also what clears a previous undervoltage latch. the key
         is still held, so the mcu keeps running until it is released - the
         check simply repeats every tick while the hold continues. */
      if(app_battery_boot_ok() == 0u) return;

      gpio_bits_set(POWER_GPIO_PORT, POWER_PIN);
      input_state = S_BOOT_WAIT_REL;

      /* the unit is on for real now, so let the panel light up. the ui kept it
         dark through boot and left the stored brightness where the backend can
         find it, making this the other half of that pair. it is a plain
         register write, so doing it from here is fine - and doing it now rather
         than on release means the screen comes up while the key is still held,
         which reads as "it started". */
      app_backend_backlight_restore();

      /* hand the rest to the main loop. releasing the bluetooth module, and
         anything else that was waiting for a real rail, is allowed to block
         and does not belong in this interrupt. */
      power_on_flag = 1u;
    }
  }
  else if(input_state == S_RUN)
  {
    if((ms_tick - press_tick) >= RUN_SHUTDOWN_MS)
    {
      gpio_bits_reset(POWER_GPIO_PORT, POWER_PIN);
      input_state = S_SHUT_WAIT_REL;
      /* the encoder stops feeding the ui the moment power starts dropping */
      app_encoder_disable();
      /* and the panel goes dark now, not at the next main loop pass */
      app_backend_backlight_off();
      /* a click that was still waiting for its second half is dropped rather
         than sent: the unit is going away, so there is nothing for it to do,
         and a press half spent as a seek leaves nothing behind either. */
      click_state  = CLICK_NONE;
      key_modifier = 0u;
      /* hand the rest to the main loop. everything below this point has to be
         allowed to block, and nothing in an interrupt is. */
      shutdown_flag = 1u;
    }
  }
}

/**
  * @brief  handle a debounced key edge
  * @param  pressed: 1 on press, 0 on release
  * @retval none
  */
static void app_key_edge(uint8_t pressed)
{
  uint32_t elapsed;

  switch(input_state)
  {
    case S_BOOT_ARM:
      if(pressed)
      {
        press_tick = ms_tick;
      }
      /* released before the latch time: nothing here holds the power up, so
         there is nothing to shut down and no state to leave - staying armed is
         the whole handling. that also means if bulk capacitance keeps the mcu
         alive for a moment, a second press can still start it. if the rail
         really did collapse, none of this runs again. */
      break;

    case S_BOOT_WAIT_REL:
      if(!pressed)
      {
        /* the hold that latched power is not a ui event, and run mode timing
           has to start from the next, fresh press - otherwise the tail of that
           same hold runs past RUN_SHUTDOWN_MS and shuts the unit straight
           back down */
        app_encoder_enable();
        /* the panel was already lit when the latch completed, in
           app_key_threshold_check() - there is nothing to do about it here, and
           it covers the case where the rail never collapsed and no reset
           happened either */
        press_tick = ms_tick;
        input_state = S_RUN;
      }
      break;

    case S_RUN:
      if(pressed)
      {
        press_tick = ms_tick;

        /* a press landing inside an open window turns the pair into a double
           click and cancels the expiry outright. that cancellation is the whole
           point: a click that is waiting must never also come out as a short
           press, or a double click would read as three events. */
        if(click_state == CLICK_PENDING) click_state = CLICK_PAIR;
      }
      else
      {
        elapsed = ms_tick - press_tick;

        /* this press was spent turning the knob - see app_key_seek_note(). as
           far as the ui is concerned it was never a press, so neither a short
           nor a long comes out of it. a click that was waiting to pair with
           this press is flushed as an ordinary short first: that click was
           finished and delivered before the hold began, and the user is owed
           it. */
        if(key_modifier != 0u)
        {
          key_modifier = 0u;
          if(click_state == CLICK_PAIR)
          {
            click_state = CLICK_NONE;
            if(short_cnt < 255) short_cnt++;
          }
          break;
        }

        if(elapsed < RUN_SHORT_MS)
        {
          if(click_state == CLICK_PAIR)
          {
            /* the second half of a double click, and it was quick too */
            click_state = CLICK_NONE;
            if(double_cnt < 255) double_cnt++;
          }
          else
          {
            /* hold it back. this may still be the first half of a pair, and
               the window is timed from now. with the window set to zero the
               check at the end of the tick sends it on the very same tick it
               was released, which is how a screen that wants no double click
               gets its short press with no delay at all. */
            click_state = CLICK_PENDING;
            click_tick  = ms_tick;
          }
        }
        else
        {
          /* held too long to pair with anything, so a click that was waiting
             loses its partner and goes out on its own rather than vanishing */
          if(click_state == CLICK_PAIR)
          {
            click_state = CLICK_NONE;
            if(short_cnt < 255) short_cnt++;
          }

          if(elapsed < RUN_LONG_MS)
          {
            if(long_cnt < 255) long_cnt++;
          }
          /* RUN_LONG_MS .. RUN_SHUTDOWN_MS is a deliberate no-op */
        }
      }
      break;

    case S_SHUT_WAIT_REL:
      if(!pressed)
      {
        input_state = S_BOOT_ARM;
      }
      break;

    default:
      break;
  }
}

/* add user code end 1 */

/**
  * @brief  initialise the input module
  * @param  none
  * @retval none
  */
void app_input_init(void)
{
  /* add user code begin app_input_init 0 */

  /* add user code end app_input_init 0 */

  ms_tick = 0;
  press_tick = 0;

  /* keys rest released. a key already held at power-on is picked up by the
     ordinary debounce path a few ticks later, which is what the boot hold
     wants - initialising from the first sample would swallow it. */
  key_stable = 0;
  key_last_raw = 0;
  key_count = 0;

  short_cnt = 0;
  long_cnt = 0;
  double_cnt = 0;
  shutdown_flag = 0;

  /* no click is in flight, and no hold has been spent on the knob */
  click_state = CLICK_NONE;
  click_tick = 0;
  key_modifier = 0u;

  /* the window starts closed, so a caller that never sets one gets exactly the
     behaviour this module had before double clicks existed. the ui opens it
     only on the screens that want one - see app_input_click_window_set(). */
  click_window_ms = 0u;

  input_state = S_BOOT_ARM;

  /* add user code begin app_input_init 1 */

  /* add user code end app_input_init 1 */
}

/**
  * @brief  run one 1ms scan of the key
  * @param  none
  * @retval none
  * @note   called from the tmr16 overflow interrupt. no delays, no printf,
  *         no spi and no ui callbacks in here.
  */
void app_input_tick_1ms(void)
{
  /* add user code begin app_input_tick_1ms 0 */

  /* add user code end app_input_tick_1ms 0 */

  uint8_t key_raw;

  ms_tick++;

  /* only the key is read here - the encoder scans its own two phases. the key
     itself pulls low and is held high by a pull-up on the board. */
  key_raw = ((gpio_input_data_read(KEY_GPIO_PORT) & KEY_PIN) == 0U) ? 1U : 0U;

  /* threshold first, then the edge - see app_key_threshold_check() */
  app_key_threshold_check();

  if(key_raw != key_last_raw)
  {
    /* still bouncing or genuinely changing: restart the count */
    key_last_raw = key_raw;
    key_count = 0;
  }
  else if(key_count < KEY_DEBOUNCE_MS)
  {
    key_count++;
    if(key_count >= KEY_DEBOUNCE_MS && key_raw != key_stable)
    {
      key_stable = key_raw;
      app_key_edge(key_stable);
    }
  }

  /* the double click window expiring, checked after the edge update so that a
     press landing on this very tick wins the tie and counts as the second half
     of the pair. the same tie-break app_key_threshold_check() uses against the
     release, and for the same reason.

     note the window may be zero, in which case this fires on the same tick the
     release did and the short press is as immediate as it ever was. */
  if(click_state == CLICK_PENDING && (ms_tick - click_tick) >= (uint32_t)click_window_ms)
  {
    click_state = CLICK_NONE;
    if(short_cnt < 255) short_cnt++;
  }

  /* add user code begin app_input_tick_1ms 1 */

  /* add user code end app_input_tick_1ms 1 */
}

/**
  * @brief  hand queued input events to the ui layer
  * @param  none
  * @retval none
  * @note   call from the main loop. the callbacks are invoked outside the
  *         critical section so they can take as long as they like.
  */
void app_input_poll(void)
{
  /* add user code begin app_input_poll 0 */

  /* add user code end app_input_poll 0 */

  uint8_t i, shorts, doubles, longs, save, powerup;

  /* take a consistent cut of all four. a plain read-then-clear would drop any
     increment that lands between the two statements. */
  __disable_irq();
  shorts  = short_cnt;  short_cnt  = 0;
  doubles = double_cnt; double_cnt = 0;
  longs   = long_cnt;   long_cnt   = 0;
  save    = shutdown_flag; shutdown_flag = 0;
  powerup = power_on_flag; power_on_flag = 0;
  __enable_irq();

  /* the power-on hook comes first. it is where the devices that were held off
     until the latch are started, and it may block. */
  if(powerup != 0u) app_power_on();

  /* the power-down goes next: it is the one thing that has to be done before
     the rail can go away, and it is allowed to take tens of milliseconds. a
     slow key handler must not be able to sit in front of it. */
  if(save != 0u)
  {
    app_power_down();

    /* the module has been told to sleep and the rail is on its way down, so
       the events above describe a unit that no longer exists. delivering them
       would send transport commands to a sleeping module and paint the glass
       on the way out - and none of it can be undone by the user, who has
       already asked for the unit to go away. */
    return;
  }

  for(i = 0; i < shorts;  i++) app_key_short_press();
  for(i = 0; i < doubles; i++) app_key_double_click();
  for(i = 0; i < longs;   i++) app_key_long_press();

  /* add user code begin app_input_poll 1 */

  /* add user code end app_input_poll 1 */
}

/**
  * @brief  drop the rail from the main loop, for the undervoltage protection
  * @param  none
  * @retval none
  * @note   the last step of a battery-forced shutdown. the caller has already
  *         muted the amplifier, put the bluetooth module to sleep and written
  *         the settings - all of which needs the rail. unlike the key hold
  *         shutdown, POWER is not touched from the isr: there is no finger on
  *         the key to cover the flash write, so the pin is pulled low here and
  *         nothing may be assumed to run after it unless the key is still
  *         down. the input state is parked in SHUT_WAIT_REL so a release arms
  *         nothing, and the boot check is what decides the next power-up.
  */
void app_input_power_cut(void)
{
  __disable_irq();
  input_state = S_SHUT_WAIT_REL;
  click_state = CLICK_NONE;
  key_modifier = 0u;
  short_cnt = 0u;
  long_cnt = 0u;
  double_cnt = 0u;
  power_on_flag = 0u;
  __enable_irq();

  /* the two things that can still react before the rail is gone: the encoder
     scan and the backlight are switched off, then POWER is released last. */
  app_encoder_disable();
  app_backend_backlight_off();
  gpio_bits_reset(POWER_GPIO_PORT, POWER_PIN);
}

/* add user code begin 2 */

/**
  * @brief  is the key down right now
  * @param  none
  * @retval 1 while the debounced level is pressed, 0 otherwise
  * @note   the ui asks this from app_encoder_step() to tell a plain turn from a
  *         turn made with the key held. it is deliberately the debounced level
  *         and not the pin, so bounce cannot arm a seek in the middle of a
  *         hold. one byte load, so no critical section is needed to read it.
  */
uint8_t app_key_is_down(void)
{
  return key_stable;
}

/**
  * @brief  the ui has spent this press on the knob
  * @param  none
  * @retval none
  * @note   see the header for what this buys. the critical section is there for
  *         the same reason enc_take_step() has one: press_tick is written from
  *         here and read from the interrupt, and the two must not be seen
  *         half-updated against each other.
  *
  *         the key is tested inside the section, not before it. a release that
  *         lands between the check and the section has already produced its
  *         event, and setting the modifier after that would leave it behind for
  *         the next press - which would then be swallowed on release.
  */
void app_key_seek_note(void)
{
  __disable_irq();

  /* no press under this turn - nothing to spend, and spending it would leave a
     modifier behind for the next press to trip over */
  if(key_stable != 0u)
  {
    key_modifier = 1u;
    /* the shutdown hold measures from here, so a seek that keeps going never
       reaches RUN_SHUTDOWN_MS */
    press_tick = ms_tick;
  }

  __enable_irq();
}

/**
  * @brief  set how long a short release waits for a second click
  * @param  ms: the window in milliseconds, 0 to send short presses immediately
  * @retval none
  * @note   changing this while a click is waiting does not strand it: the next
  *         tick compares against the new value, so a window shortened to zero
  *         flushes whatever was pending straight away.
  */
void app_input_click_window_set(uint16_t ms)
{
  click_window_ms = ms;
}

/* weak defaults. the ui layer overrides these once it exists. */
__WEAK void app_key_short_press(void)
{
}

__WEAK void app_key_long_press(void)
{
}

__WEAK void app_key_double_click(void)
{
}

__WEAK void app_power_down(void)
{
}

__WEAK void app_power_on(void)
{
}
/* add user code end 2 */
