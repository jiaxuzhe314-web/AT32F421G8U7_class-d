/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_battery.c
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

/* Includes ------------------------------------------------------------------*/
#include "app_battery.h"

/* add user code begin 0 */
/* there are two things worth knowing about this board that the code below is
   shaped by, and neither of them is visible from the schematic net names.

   ONE ADC PIN, ONE DIVIDER. pb1 is the pack divider and nothing else. this used
   to be a pair of dividers - the pack and the charging rail - chosen by an
   analog switch on ADC_CTRL, and the reading had to wait for that switch to
   settle; the switch and the charge channel are gone, so a conversion can start
   on the pack divider as soon as the previous one has been read out.

   A LITHIUM CELL IS NOT A STRAIGHT LINE. the percentage cannot come from
   scaling the voltage - most of the charge sits in a shallow plateau around
   3.7v and the ends fall off fast, so a linear map reads 50 percent at a pack
   that is nearly flat. the table below is the usual curve instead.

   what is deliberately NOT here: any attempt to measure the adc's own supply
   and correct against it. wk_adc1_init() did enable the internal reference and
   the temperature sensor, which is the material for that correction, but the
   divider constants below are what the percentage actually depends on and they
   are not confirmed yet - refining the reference before the divider is right
   would be measuring the wrong error. */
/* add user code end 0 */

/* private define ------------------------------------------------------------*/
/* add user code begin private define */

/* how often a reading is taken. a battery does not move quickly, and every
   reading costs eight conversions on a pin nothing else uses. */
#define APP_BATTERY_PERIOD_MS        1000u

/* conversions averaged into one reading. one conversion of this pin was noisy
   enough to swing the percentage by ten points between seconds; the divider is
   high impedance and the adc's sample capacitor is small. eight conversions
   cost a few hundred microseconds once a second. */
#define APP_BATTERY_SAMPLES             8u

/* and how long a started conversion is waited for. one conversion of a slow
   channel is a few microseconds, so this only ever expires if the adc has
   stopped - in which case the old reading is kept rather than this blocking. */
#define APP_BATTERY_CONVERT_TIMEOUT_MS  2u

/* the pack divider is 510k over 100k, so the pack is 610/100 of the pin:

     pack_mv = pin_mv * (510 + 100) / 100

   the source impedance this presents to the adc is 510k || 100k = 83.6k, which
   is why the sample time below had to go up and the readings are averaged. */
#define APP_BATTERY_DIV_NUM             61u
#define APP_BATTERY_DIV_DEN             10u

/* how many cells are in series in the pack. the discharge curve further down is
   written per cell; the divider reads the whole pack, so the percentage is
   taken from pack_mv / this. this board carries a 3S lithium-ion pack. */
#define APP_BATTERY_CELLS                3u

/* what the adc counts against, in millivolts */
#define APP_BATTERY_VREF_MV          3300u

/* the pack is 12 bit, right aligned, against APP_BATTERY_VREF_MV */
#define APP_BATTERY_ADC_FULL_SCALE   4095u

/* add user code end private define */

/* private typedef -----------------------------------------------------------*/
/* add user code begin private typedef */
/* where the sampling sequence has got to. it runs a step per app_battery_poll()
   call rather than looping inside one, so the main loop keeps drawing while a
   reading is in flight. */
typedef enum
{
  BAT_IDLE = 0,       /* waiting for the next period */
  BAT_CONVERT         /* conversions running, being averaged */
} app_battery_state_type;

/* one point of the discharge curve: at this voltage the pack is this full. */
typedef struct
{
  uint16_t mv;
  uint8_t  percent;
} app_battery_point_type;
/* add user code end private typedef */

/* private variables ---------------------------------------------------------*/
/* add user code begin private variables */

/* the millisecond tick, counted here rather than borrowed so the module has no
   opinion about who else uses the one in app_input.c. written from the timer
   interrupt, read from the main loop, so it carries volatile. */
static volatile uint32_t bat_tick;

static app_battery_state_type bat_state;
static uint32_t bat_deadline;     /* when the state being waited on gives up */
static uint32_t bat_period_at;    /* when the last complete reading was taken */

static uint16_t bat_raw;

/* the run of conversions being averaged into one reading */
static uint32_t bat_acc;
static uint8_t  bat_sampled;
static uint16_t bat_pack_mv;

/* the percentage starts at "no reading" rather than at zero, and it has to be
   set here as well as in app_battery_init(). the screen asks for it every pass
   of the main loop, and the moment between the first frame and the first
   reading must not come out as an empty pack. */
static uint8_t bat_percent = APP_BATTERY_UNKNOWN;

/* the discharge curve. a lithium cell holds most of its charge inside a
   shallow plateau around 3.7v and then falls away quickly at each end, which is
   why these points are bunched where the voltage barely moves and spread out
   where it does. a straight line from the first to the last would be around
   30 points optimistic through the middle, which is exactly where the screen
   spends most of its life.

   the top and bottom rows are the ends of the usable range rather than the
   chemistry's limits: below about 3.3v there is nothing left worth reading, and
   holding the pack at 4.2v is what the charger stops at. */
static const app_battery_point_type bat_curve[] =
{
  { 3300u,   0u },
  { 3500u,   5u },
  { 3620u,  12u },
  { 3700u,  30u },
  { 3750u,  45u },
  { 3800u,  58u },
  { 3860u,  70u },
  { 3950u,  82u },
  { 4050u,  92u },
  { 4200u, 100u }
};
#define BAT_CURVE_POINTS  ((uint8_t)(sizeof(bat_curve) / sizeof(bat_curve[0])))

/* add user code end private variables */

/* private function prototypes -----------------------------------------------*/
/* add user code begin function prototypes */
static void    app_battery_start(void);
static uint8_t app_battery_take(uint16_t *raw);
static uint16_t app_battery_scale(uint16_t raw);
static uint8_t app_battery_from_mv(uint16_t mv);
static void    app_battery_apply(void);
/* add user code end function prototypes */

/* private user code ---------------------------------------------------------*/
/* add user code begin 1 */

/**
  * @brief  start one conversion
  * @param  none
  * @retval none
  * @note   the trigger bit is cleared first as well as after a reading, rather
  *         than relying on the part to clear it when the conversion starts.
  *         leaving it set is how a "one shot" turns into a free running adc.
  */
static void app_battery_start(void)
{
  adc_ordinary_software_trigger_enable(ADC1, FALSE);
  adc_flag_clear(ADC1, ADC_CCE_FLAG);
  adc_ordinary_software_trigger_enable(ADC1, TRUE);
}

/**
  * @brief  pick up a finished conversion, if there is one
  * @param  raw: filled in when the answer is yes
  * @retval 1 when a reading was taken, 0 when the conversion is still running
  */
static uint8_t app_battery_take(uint16_t *raw)
{
  if(adc_flag_get(ADC1, ADC_CCE_FLAG) == RESET) return 0u;

  adc_flag_clear(ADC1, ADC_CCE_FLAG);
  *raw = adc_ordinary_conversion_data_get(ADC1);

  /* and put the trigger back down, so a conversion cannot start itself again
     behind the next switch throw */
  adc_ordinary_software_trigger_enable(ADC1, FALSE);

  return 1u;
}

/**
  * @brief  a raw count, back out to millivolts at the pack
  * @param  raw: the 12 bit count
  * @retval millivolts at the battery
  */
static uint16_t app_battery_scale(uint16_t raw)
{
  uint32_t pin_mv;

  /* pin first: the count is against the adc's own reference and that is all it
     can ever know about */
  pin_mv = ((uint32_t)raw * (uint32_t)APP_BATTERY_VREF_MV) / (uint32_t)APP_BATTERY_ADC_FULL_SCALE;

  /* then back up through the divider, because the number worth showing is the
     one on the battery side of it rather than the one the pin can see */
  return (uint16_t)((pin_mv * (uint32_t)APP_BATTERY_DIV_NUM) / (uint32_t)APP_BATTERY_DIV_DEN);
}

/**
  * @brief  walk the discharge curve
  * @param  mv: pack voltage
  * @retval 0..100
  * @note   linear between the points. outside the ends it holds the end value
  *         rather than extrapolating: a pack below the bottom row is empty, not
  *         negative.
  */
static uint8_t app_battery_from_mv(uint16_t mv)
{
  uint16_t span_mv;
  uint8_t  span_pc;
  uint8_t  i;

  if(mv <= bat_curve[0].mv) return bat_curve[0].percent;

  for(i = 1u; i < BAT_CURVE_POINTS; i++)
  {
    if(mv <= bat_curve[i].mv)
    {
      span_mv = (uint16_t)(bat_curve[i].mv - bat_curve[i - 1u].mv);
      span_pc = (uint8_t)(bat_curve[i].percent - bat_curve[i - 1u].percent);

      if(span_mv == 0u) return bat_curve[i].percent;

      return (uint8_t)(bat_curve[i - 1u].percent +
                       (((uint16_t)(mv - bat_curve[i - 1u].mv) * span_pc) / span_mv));
    }
  }

  return bat_curve[BAT_CURVE_POINTS - 1u].percent;
}

/**
  * @brief  turn the averaged raw count into a percentage
  * @param  none
  * @retval none
  * @note   called once the run of conversions is in, so the reading and the
  *         percentage can never come from different moments.
  */
static void app_battery_apply(void)
{
  bat_pack_mv = app_battery_scale(bat_raw);

  bat_percent = app_battery_from_mv((uint16_t)(bat_pack_mv / APP_BATTERY_CELLS));

  /* the voltage and the raw count behind it, once a second. this is the trace
     the divider constants above get set from: put a known voltage on the pack,
     read the number here, and the ratio falls out of it. leave it in until
     those constants are confirmed - a percentage with unconfirmed constants is
     decoration. */
  printf("[bat] pack %umv/%u %u%%\r\n",
         (unsigned int)bat_pack_mv, (unsigned int)bat_raw,
         (unsigned int)bat_percent);
}

/* add user code end 1 */

/**
  * @brief  start the tick
  * @param  none
  * @retval none
  * @note   the adc itself is already up: wk_adc1_init() configured channel 9 on
  *         pb1, sampled it slowly and calibrated it. there is no switch to park
  *         any more - pb1 is the pack divider and nothing else.
  */
void app_battery_init(void)
{
  bat_tick = 0u;

  bat_deadline  = 0u;
  bat_period_at = 0u;

  bat_raw        = 0u;
  bat_pack_mv    = 0u;

  bat_percent = APP_BATTERY_UNKNOWN;

  /* the first reading is taken a period from now rather than immediately, so
     boot is not made to wait on a conversion before the screen can come up -
     and so the first number on the screen is a real one rather than whatever
     the pin happened to hold. */
  bat_state = BAT_IDLE;
}

/**
  * @brief  count the milliseconds
  * @param  none
  * @retval none
  * @note   called from the tmr16 overflow interrupt. a counter and nothing
  *         else, for the same reason the key and encoder scans are.
  */
void app_battery_tick_1ms(void)
{
  bat_tick++;
}

/**
  * @brief  run one step of the sampling sequence
  * @param  none
  * @retval none
  * @note   main loop only. each step is a pair of register writes, so calling
  *         this every pass costs nothing and keeps the readings moving without
  *         ever holding the loop up.
  */
void app_battery_poll(void)
{
  uint32_t now = bat_tick;

  switch(bat_state)
  {
    case BAT_IDLE:
      if((now - bat_period_at) >= APP_BATTERY_PERIOD_MS)
      {
        bat_acc     = 0u;
        bat_sampled = 0u;

        app_battery_start();
        bat_deadline = now + APP_BATTERY_CONVERT_TIMEOUT_MS;
        bat_state = BAT_CONVERT;
      }
      break;

    case BAT_CONVERT:
      if(app_battery_take(&bat_raw) != 0u)
      {
        bat_acc += (uint32_t)bat_raw;
        bat_sampled++;

        if(bat_sampled < APP_BATTERY_SAMPLES)
        {
          /* another conversion on the same divider */
          app_battery_start();
          bat_deadline = now + APP_BATTERY_CONVERT_TIMEOUT_MS;
        }
        else
        {
          bat_raw = (uint16_t)(bat_acc / APP_BATTERY_SAMPLES);
          app_battery_apply();
          bat_period_at = now;
          bat_state = BAT_IDLE;
        }
      }
      else if((int32_t)(now - bat_deadline) >= 0)
      {
        /* the adc did not answer. keep the last reading standing and come back
           in a period's time rather than retrying in a tight loop. */
        bat_period_at = now;
        bat_state = BAT_IDLE;
      }
      break;

    default:
      /* unreachable unless memory was corrupted - but a state machine that can
         be wedged by one stray write is not worth leaving in */
      bat_state = BAT_IDLE;
      break;
  }
}

/**
  * @brief  the pack as a percentage
  * @param  none
  * @retval 0..100, or APP_BATTERY_UNKNOWN before the first reading has landed
  */
uint8_t app_battery_percent(void)
{
  return bat_percent;
}

/**
  * @brief  the pack voltage behind the percentage
  * @param  none
  * @retval millivolts at the battery, 0 before the first reading
  * @note   for the trace. when the percentage looks wrong this is the number to
  *         print first: it is one multiply away from the raw count, so it says
  *         whether the fault is the divider constants or the curve.
  */
uint16_t app_battery_pack_mv(void)
{
  return bat_pack_mv;
}
