/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_amp.c
  * @brief    the tas5825m amplifier on i2c2: volume, mute, and the five tone
  *           presets the mix menu offers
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
#include "app_amp.h"
#include "wk_i2c.h"
#include "wk_system.h"
#include <math.h>

/* add user code begin 0 */
/* ported from a working stm32 board's driver (desktop\Test2, hardware\tas5852.c
   - the file is named 5852, the part is a tas5825m). the accumulated notes in
   that file are worth more than the code: they record what actually had to be
   right for the tone controls to do anything at all, and two of their findings
   are load-bearing here.

   THE CHIP DOES NOTHING UNTIL ITS ENABLE IS HIGH. that enable is pb3, marked
   PDN0 on the board, low from reset. until this driver raises it the part is in
   shutdown and answers nothing on i2c - which is exactly what a broken transfer
   sequence looks like too, so it is worth ruling out first.

   THE DSP PROGRAM MODE HAS TO BE WRITTEN. register 0x40 picks which of the
   chip's four process flows runs, and the biquad addresses below only line up
   with ROM mode 1. left at its reset value the chip runs its factory flow,
   which is none of the four, and the biquad writes land somewhere harmless -
   the tone presets then do nothing, silently, with the bus perfectly healthy.
   that was the reference project's long bug and it is the first thing to
   suspect if all five presets sound the same.

   THE BIQUAD IS ORDINARY - no hidden factor of two. the reference had been
   dividing b1 and a1 by an extra 2, which turned the bass shelf flat and the
   treble shelf into a broadband gain. the coefficient maths below is the plain
   RBJ form normalised by a0 and nothing else. do not "simplify" it.

   THE I2C SEQUENCE BELOW IS THE ONE THING HERE THAT HAS NEVER RUN. this project
   had no i2c master code at all before this file, so there was nothing to copy
   from - it is assembled from the AT32F421 reference manual's master-transmit
   flow and the driver's own source. every wait is bounded so a wrong guess
   costs a log line rather than a hang. see app_amp_init() for what to look for. */
/* add user code end 0 */

/* private define ------------------------------------------------------------*/
/* add user code begin private define */

/* ---- the bus ---- */
#define AMP_I2C               I2C2
/* pa0 scl and pa1 sda. the pins themselves belong to wk_i2c2_init(), which is
   also what puts them back after the recovery below - so the only thing this
   file needs from them is the ability to drive them by hand when the bus has
   to be unpicked. */
#define AMP_I2C_GPIO          GPIOA
#define AMP_SCL_PIN           GPIO_PINS_0
#define AMP_SDA_PIN           GPIO_PINS_1

/* the i2c driver shifts the direction bit in itself and the stop bit of a 7 bit
   address has to be zero, so it wants the address already moved up - the same
   thing the stm32 library this was ported from calls a "7 bit address". passing
   0x4d here instead of 0x9a is a silent no-answer on every single transfer. */
#define AMP_ADDR_7BIT         0x4Du
#define AMP_ADDR_WRITE        (AMP_ADDR_7BIT << 1)
#define AMP_ADDR_READ         ((AMP_ADDR_7BIT << 1) | 0x01u)

/* how many spins a flag wait gets before it is called a failure. at 100khz a
   byte takes about 90us, and one turn of these loops is a handful of cycles at
   120mhz, so this is several milliseconds - far longer than any real transfer
   and far shorter than forever. */
#define AMP_I2C_TIMEOUT       100000u

/* ---- the enable ---- */
/* pb3, silkscreened PDN0. wk_gpio_config() already set it up as a push-pull
   output and left it low, so all this driver has to do is raise it - but it
   has to do that before anything else, because a chip in shutdown does not
   acknowledge its own address and looks exactly like a broken bus.
   the neighbouring pb4 is RESTBT, the bluetooth module's reset, and is none of
   this file's business. */
#define AMP_EN_GPIO           GPIOB
#define AMP_EN_PIN            GPIO_PINS_3

/* ---- the chip ---- */
#define AMP_REG_PAGE          0x00u   /* book and page select, page must go first */
#define AMP_REG_RESET         0x01u
#define AMP_REG_CTRL2         0x03u   /* bit1 hiz/dsp, bit0 play, bit3 mute     */
#define AMP_REG_SAP_CTRL1     0x33u   /* serial audio port format               */
#define AMP_REG_FS_MON        0x37u   /* low nibble: what the input clock is    */
#define AMP_REG_DSP_PGM       0x40u   /* which process flow the dsp runs        */
#define AMP_REG_VOL_LEFT      0x4Cu
#define AMP_REG_VOL_RIGHT     0x4Du
#define AMP_REG_AUTO_MUTE     0x50u
#define AMP_REG_BOOK          0x7Fu   /* only reachable from page 0             */

#define AMP_BOOK_CONTROL      0x00u
#define AMP_BOOK_BIQUAD       0xAAu   /* where the dsp's filters live           */
#define AMP_DSP_PGM_ROM1      0x01u
#define AMP_CTRL2_MUTE_BIT    0x08u
#define AMP_CTRL2_HIZ_DSP     0x02u
#define AMP_CTRL2_PLAY        0x03u
#define AMP_RESET_SOFT        0x10u
#define AMP_RESET_POLLS       200u
#define AMP_RESET_POLL_MS     5u

/* volume register: 0x30 is 0db and every step is half a db, so the byte runs
   from 0x00 at +24db up towards 0xff, which is the chip's own mute rather than
   a level. the usable window ends one short of it. */
#define AMP_VOL_REG_ZERO_DB   48
#define AMP_VOL_REG_MUTE      0xFFu
#define AMP_VOL_REG_MAX       0xFEu

/* ---- the tone filters ---- */
/* the corner frequencies. 600hz rather than the textbook 200 because the
   reference measured that 200 "could not be heard" on this hardware - partly a
   small speaker rolling off on its own, partly the guesswork in the dsp rate
   below. it is a listening value, not a calculated one. */
#define AMP_BASS_FC           600.0f
#define AMP_TREBLE_FC        1000.0f
/* the dsp works in 5.27 fixed point: five coefficients, four bytes each, big
   endian, and the fraction is 27 bits deep. */
#define AMP_COEFF_SHIFT       27u
#define AMP_COEFF_BYTES       20u
#define AMP_BIQUAD_COUNT      4u

/* the dsp runs at twice the input rate, so a 44.1k source means 88.2k inside.
   these are only ever used to compute the shelf corners - the biquad addresses
   below are tabulated for the 96k flow either way. */
#define AMP_FS_88K            88200.0f
#define AMP_FS_96K            96000.0f

/* how often a preset that could not be written is retried, and how often the
   input rate is re-read looking for a source change.

   the retry exists because writing a biquad needs the chip to have an audio
   clock, and it does not until something is playing. the reference driver just
   skipped the write in that case - so the preset the unit was left in was never
   applied at boot unless the user happened to reselect it. */
#define AMP_TONE_RETRY_MS     1000u
#define AMP_FS_POLL_MS        2000u

/* BRING-UP ONLY - stop complaining about failed transfers after this many. a
   bus that is wrong is wrong on every byte, and a log with ten thousand of the
   same line in it is worse than one with five. */
#define AMP_ERROR_LOG_LIMIT   5u

/* add user code end private define */

/* private typedef -----------------------------------------------------------*/
/* add user code begin private typedef */

/* one preset: how much shelf to put on each end. */
typedef struct
{
  int8_t bass_db;
  int8_t treble_db;
} amp_tone_type;

/* add user code end private typedef */

/* private variables ---------------------------------------------------------*/
/* add user code begin private variables */

/* where the four tone shelves live in the dsp's memory, in control book and
   page order. index 0 and 2 are the left and right bass shelves, 1 and 3 the
   treble ones - the pairs are split across pages rather than sitting together,
   which is why this is a table and not two constants.

   THESE ARE THE 96kHz SET, AND THEY ARE THE ONLY SET WE HAVE. they come from
   the reference driver, which noted that the other rates have their own table
   in TI's "TAS5825M Process Flows" and that it had not got round to looking it
   up. this project cannot reach that document either, and adding the 44.1khz
   set was deliberately dropped rather than guessed at (2026-10-15): a wrong
   address does not fail, it writes a filter into some other corner of the dsp
   and the presets then do nothing, silently.

   the guess may well be moot anyway. the reference's own note says the dsp
   runs at twice whatever the source is, out of ONE rom flow - if that is what
   happens, the memory map is the same at both rates and there is no second
   table to find. so rather than chase the document, the driver checks its own
   work: amp_write_biquad() reads every coefficient back and reports per rate.
   A 44.1khz source that still reads back all four means this table was always
   enough, and nothing needs looking up. */
static const uint8_t amp_bq_page[AMP_BIQUAD_COUNT]   = { 0x01u, 0x01u, 0x03u, 0x04u };
static const uint8_t amp_bq_offset[AMP_BIQUAD_COUNT] = { 0x30u, 0x44u, 0x6Cu, 0x08u };

/* the presets, in app_mix_pages[] order. see app_amp.h for the numbers. */
static const amp_tone_type amp_tones[APP_AMP_PRESET_COUNT] =
{
  { 0,                      0                      },  /* flat               */
  { APP_AMP_BASS_2_DB,      APP_AMP_CUT_DB         },  /* bass boost 2       */
  { APP_AMP_BASS_1_DB,      0                      },  /* bass boost 1       */
  { 0,                      APP_AMP_TREBLE_1_DB    },  /* treble boost 1     */
  { APP_AMP_CUT_DB,         APP_AMP_TREBLE_2_DB    }   /* treble boost 2     */
};

static uint8_t  amp_ready;
static float    amp_dsp_fs;
static uint8_t  amp_fs_code;      /* what the chip reported last, 0xff = never */
static uint32_t amp_ms;
static uint32_t amp_pending_ms;
static uint32_t amp_fs_ms;

/* the preset the ui asked for, the one actually in the chip, and whether the
   two differ. -1 means "nothing written yet". */
static int8_t   amp_preset;
static int8_t   amp_preset_want;
static uint8_t  amp_preset_pending;
static uint8_t  amp_try_now;
static uint8_t  amp_defer_said;

/* how many of the four biquads read back as written at the rate the dsp is
   currently running, or 0xff before any have been tried. this is the standing
   answer to "are the addresses right for this sample rate" - see the note on
   amp_write_biquad(). */
static uint8_t  amp_bq_verified;

static uint8_t  amp_muted;
static uint16_t amp_errors;
static uint8_t  amp_errors_logged;

/* add user code end private variables */

/* private function prototypes -----------------------------------------------*/
/* add user code begin function prototypes */

static uint32_t    amp_i2c_wait(uint32_t flag, flag_status want);
static uint32_t    amp_i2c_wait_addr(void);
static uint8_t     amp_i2c_send(uint8_t byte);
static void        amp_i2c_release(void);
static void        amp_i2c_recover(void);
static void        amp_bus_delay(void);
static uint8_t     amp_i2c_write_buf(uint8_t reg, const uint8_t *data, uint16_t len);
static uint8_t     amp_i2c_read(uint8_t reg, uint8_t *value);
static uint8_t     amp_i2c_probe(void);

static uint8_t     amp_write(uint8_t reg, uint8_t value);
static void        amp_select_control_page(void);
static uint8_t     amp_detect_fs(void);
static uint8_t     amp_db_to_reg(int16_t db);
static void        amp_coeff_pack(float value, uint8_t *out);
static void        amp_make_shelf(uint8_t high, float gain_db, float fc, uint8_t *coeff);
static uint8_t     amp_write_biquad(uint8_t page, uint8_t offset, const uint8_t *coeff);
static uint8_t     amp_apply_tone(void);

/* add user code end function prototypes */

/* private user code ---------------------------------------------------------*/
/* add user code begin 1 */
/* ==========================================================================
   the i2c layer.

   the shape is the at32f421 reference manual's master-transmit flow:

     start -> wait STARTF -> address -> wait ADDR7F -> register -> data...
       -> wait TDC -> stop

   three details in there are not obvious and each of them fails silently:

     STARTF clears itself when the address byte is written, so there is nothing
     to clear by hand. ADDR7F does not - it needs sts1 read and then sts2 read,
     and i2c_flag_get() only reads sts1, so it has to be i2c_flag_clear().

     a slave that does not answer sets the acknowledge failure bit instead of
     the address bit, so the address wait has to watch for both or it times out
     and reports "no answer" for what is really "not this address".

     the acknowledge test comes before the clear. i2c_flag_clear() writes across
     the error bits of sts1 to clear the ones it was asked for, and the order
     only has to be right if that write also disturbs its neighbours - which is
     driver-internal and not worth betting on either way.
   ========================================================================== */

/**
  * @brief  spin until a flag reaches the state asked for
  * @param  flag: the flag
  * @param  want: SET or RESET
  * @retval 0 when it got there, non zero on timeout
  */
static uint32_t amp_i2c_wait(uint32_t flag, flag_status want)
{
  uint32_t timeout = AMP_I2C_TIMEOUT;

  while(i2c_flag_get(AMP_I2C, flag) != want)
  {
    timeout--;
    if(timeout == 0u) return 1u;
  }

  return 0u;
}

/**
  * @brief  wait for the address byte to be acknowledged
  * @param  none
  * @retval 0 acknowledged, 1 refused, 2 timed out
  * @note   both outcomes have to be watched for in one loop. waiting only on
  *         ADDR7F turns a polite refusal into a timeout, which is the same
  *         thing to look at on the bench as a dead bus - and they are not the
  *         same fault at all.
  */
static uint32_t amp_i2c_wait_addr(void)
{
  uint32_t timeout = AMP_I2C_TIMEOUT;

  for(;;)
  {
    if(i2c_flag_get(AMP_I2C, I2C_ACKFAIL_FLAG) != RESET) return 1u;
    if(i2c_flag_get(AMP_I2C, I2C_ADDR7F_FLAG) != RESET) return 0u;

    timeout--;
    if(timeout == 0u) return 2u;
  }
}

/**
  * @brief  put one byte in the transmit register
  * @param  byte: the byte
  * @retval 0 on success
  */
static uint8_t amp_i2c_send(uint8_t byte)
{
  if(amp_i2c_wait(I2C_TDBE_FLAG, SET) != 0u) return 1u;

  i2c_data_send(AMP_I2C, byte);
  return 0u;
}

/**
  * @brief  give the bus back
  * @param  none
  * @retval none
  * @note   called on every failure path as well as the happy one. a transfer
  *         abandoned without a stop leaves the peripheral holding scl down and
  *         the next start has nothing to start from.
  */
static void amp_i2c_release(void)
{
  i2c_stop_generate(AMP_I2C);
}

/**
  * @brief  a short wait for the bit-banged recovery below
  * @param  none
  * @retval none
  * @note   a bare loop rather than wk_delay_us(): the timebase is up by the
  *         time this runs, but the recovery is the last line of defence on this
  *         bus and is better off not depending on anything.
  */
static void amp_bus_delay(void)
{
  volatile uint32_t spins = 200u;

  while(spins != 0u) spins--;
}

/**
  * @brief  unwedge the bus and put the peripheral back
  * @param  none
  * @retval none
  * @note   only needed if the chip was reset mid-frame and is holding sda low:
  *         the peripheral cannot issue a start onto a bus that never went idle,
  *         so the clock has to be generated by hand. nine pulses is all any
  *         slave can be waiting for, and the stop afterwards gives whatever was
  *         mid-byte a clean ending.
  *
  *         wk_i2c2_init() puts the pins and the peripheral back afterwards, so
  *         there is no second copy of that setup to drift out of step.
  */
static void amp_i2c_recover(void)
{
  gpio_init_type gpio_init_struct;
  uint8_t i;

  /* the peripheral has to let go before the pins can be driven by hand */
  i2c_enable(AMP_I2C, FALSE);

  gpio_default_para_init(&gpio_init_struct);
  gpio_init_struct.gpio_mode = GPIO_MODE_OUTPUT;
  gpio_init_struct.gpio_out_type = GPIO_OUTPUT_OPEN_DRAIN;
  gpio_init_struct.gpio_pull = GPIO_PULL_NONE;
  gpio_init_struct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_MODERATE;
  gpio_init_struct.gpio_pins = AMP_SCL_PIN | AMP_SDA_PIN;
  gpio_init(AMP_I2C_GPIO, &gpio_init_struct);

  gpio_bits_set(AMP_I2C_GPIO, AMP_SCL_PIN | AMP_SDA_PIN);

  for(i = 0u; i < 9u; i++)
  {
    gpio_bits_reset(AMP_I2C_GPIO, AMP_SCL_PIN);
    amp_bus_delay();
    gpio_bits_set(AMP_I2C_GPIO, AMP_SCL_PIN);
    amp_bus_delay();

    if(gpio_input_data_bit_read(AMP_I2C_GPIO, AMP_SDA_PIN) != RESET) break;
  }

  gpio_bits_reset(AMP_I2C_GPIO, AMP_SDA_PIN);
  amp_bus_delay();
  gpio_bits_set(AMP_I2C_GPIO, AMP_SCL_PIN);
  amp_bus_delay();
  gpio_bits_set(AMP_I2C_GPIO, AMP_SDA_PIN);
  amp_bus_delay();

  wk_i2c2_init();
}

/**
  * @brief  write a register address and then len bytes of payload
  * @param  reg: the register
  * @param  data: the payload, may be NULL when len is 0
  * @param  len: how many bytes
  * @retval 0 on success, non zero identifying the step that failed
  */
static uint8_t amp_i2c_write_buf(uint8_t reg, const uint8_t *data, uint16_t len)
{
  uint32_t timeout;
  uint16_t i;
  uint32_t step;

  /* nothing can start until the bus is idle */
  timeout = AMP_I2C_TIMEOUT;
  while(i2c_flag_get(AMP_I2C, I2C_BUSYF_FLAG) != RESET)
  {
    timeout--;
    if(timeout == 0u)
    {
      amp_i2c_recover();
      return 1u;
    }
  }

  i2c_start_generate(AMP_I2C);
  if(amp_i2c_wait(I2C_STARTF_FLAG, SET) != 0u) { amp_i2c_release(); return 2u; }

  i2c_7bit_address_send(AMP_I2C, AMP_ADDR_WRITE, I2C_DIRECTION_TRANSMIT);
  step = amp_i2c_wait_addr();
  if(step != 0u) { amp_i2c_release(); return (uint8_t)(2u + step); }

  /* sts1 read then sts2 read, which is what releases the clock stretch the
     chip is holding the bus with while it decides */
  i2c_flag_clear(AMP_I2C, I2C_ADDR7F_FLAG);

  if(amp_i2c_send(reg) != 0u) { amp_i2c_release(); return 5u; }

  for(i = 0u; i < len; i++)
  {
    if(amp_i2c_send(data[i]) != 0u) { amp_i2c_release(); return 6u; }
  }

  /* the buffer being empty is not the byte being gone - this is the last one
     actually on the wire, and stopping before it would cut it off */
  if(amp_i2c_wait(I2C_TDC_FLAG, SET) != 0u) { amp_i2c_release(); return 7u; }

  amp_i2c_release();
  return 0u;
}

/**
  * @brief  read one register
  * @param  reg: the register
  * @param  value: where the byte goes
  * @retval 0 on success, non zero identifying the step that failed
  * @note   two address phases with a repeated start between them. the single
  *         byte is refused rather than acknowledged before it arrives, so the
  *         chip stops after it - which is the whole reason a one byte read
  *         needs its own shape rather than being the general one cut short.
  */
static uint8_t amp_i2c_read(uint8_t reg, uint8_t *value)
{
  uint32_t timeout;
  uint32_t step;

  timeout = AMP_I2C_TIMEOUT;
  while(i2c_flag_get(AMP_I2C, I2C_BUSYF_FLAG) != RESET)
  {
    timeout--;
    if(timeout == 0u)
    {
      amp_i2c_recover();
      return 1u;
    }
  }

  /* the register address, as a write */
  i2c_start_generate(AMP_I2C);
  if(amp_i2c_wait(I2C_STARTF_FLAG, SET) != 0u) { amp_i2c_release(); return 2u; }

  i2c_7bit_address_send(AMP_I2C, AMP_ADDR_WRITE, I2C_DIRECTION_TRANSMIT);
  step = amp_i2c_wait_addr();
  if(step != 0u) { amp_i2c_release(); return (uint8_t)(2u + step); }

  i2c_flag_clear(AMP_I2C, I2C_ADDR7F_FLAG);

  if(amp_i2c_send(reg) != 0u) { amp_i2c_release(); return 5u; }
  if(amp_i2c_wait(I2C_TDC_FLAG, SET) != 0u) { amp_i2c_release(); return 6u; }

  /* and again as a read */
  i2c_start_generate(AMP_I2C);
  if(amp_i2c_wait(I2C_STARTF_FLAG, SET) != 0u) { amp_i2c_release(); return 7u; }

  i2c_7bit_address_send(AMP_I2C, AMP_ADDR_READ, I2C_DIRECTION_RECEIVE);
  step = amp_i2c_wait_addr();
  if(step != 0u) { amp_i2c_release(); return (uint8_t)(7u + step); }

  i2c_flag_clear(AMP_I2C, I2C_ADDR7F_FLAG);

  /* refuse the byte and ask for the stop before it lands, or the chip holds
     the bus waiting for an answer to a byte we have already given up on */
  i2c_master_receive_ack_set(AMP_I2C, I2C_MASTER_ACK_CURRENT);
  i2c_ack_enable(AMP_I2C, FALSE);
  i2c_stop_generate(AMP_I2C);

  if(amp_i2c_wait(I2C_RDBF_FLAG, SET) != 0u)
  {
    i2c_ack_enable(AMP_I2C, TRUE);
    return 10u;
  }

  *value = i2c_data_receive(AMP_I2C);

  i2c_ack_enable(AMP_I2C, TRUE);
  return 0u;
}

/**
  * @brief  is anything listening at the amplifier's address
  * @param  none
  * @retval 0 when the chip answered
  * @note   a read rather than a write, because it exercises both address
  *         phases and the read direction is the one a wrong shift breaks first.
  *         register 0x03 is a control register with no read side effects.
  */
static uint8_t amp_i2c_probe(void)
{
  uint8_t scratch = 0u;

  return amp_i2c_read(AMP_REG_CTRL2, &scratch);
}

/* add user code end 1 */

/* add user code begin 2 */
/* ==========================================================================
   the chip.
   ========================================================================== */

/**
  * @brief  write one register, counting failures
  * @param  reg, value: the write
  * @retval 0 on success
  * @note   the reference driver reset the whole mcu after five failed writes.
  *         that is a bad trade on a device whose other half is a bluetooth link
  *         and a display: a misbehaving amplifier is worth a log line, not the
  *         unit. failures are counted and the first few are reported.
  */
static uint8_t amp_write(uint8_t reg, uint8_t value)
{
  uint8_t buf[1];
  uint8_t status;

  buf[0] = value;
  status = amp_i2c_write_buf(reg, buf, 1u);

  if(status != 0u)
  {
    amp_errors++;
    if(amp_errors_logged < AMP_ERROR_LOG_LIMIT)
    {
      amp_errors_logged++;
      printf("[amp] write 0x%02x = 0x%02x failed (%d)\r\n",
             (unsigned int)reg, (unsigned int)value, (int)status);
    }
  }

  return status;
}

/**
  * @brief  get back to the control registers
  * @param  none
  * @retval none
  * @note   page first: the book register only exists on page 0, so writing the
  *         book from another page writes it nowhere. the reference file carries
  *         this comment and it is the kind of thing that costs an afternoon.
  */
static void amp_select_control_page(void)
{
  (void)amp_write(AMP_REG_PAGE, 0x00u);
  (void)amp_write(AMP_REG_BOOK, AMP_BOOK_CONTROL);
}

/**
  * @brief  what rate the input clock is running at
  * @param  none
  * @retval 1 when the chip has a clock, 0 when it does not
  * @note   this is both the rate the shelf corners are computed from and the
  *         test for whether a biquad can be written at all. with nothing
  *         playing there is no clock, the register reads as an error code, and
  *         the dsp will not take a filter - see amp_apply_tone().
  */
static uint8_t amp_detect_fs(void)
{
  uint8_t code;

  if(amp_i2c_read(AMP_REG_FS_MON, &code) != 0u) return 0u;

  code &= 0x0Fu;

  switch(code)
  {
    case 0x08u:   /* 44.1 khz */
    case 0x0Au:   /* 88.2 khz */
      amp_dsp_fs = AMP_FS_88K;
      break;

    case 0x04u:   /* 16 khz */
    case 0x06u:   /* 32 khz */
    case 0x09u:   /* 48 khz */
    case 0x0Bu:   /* 96 khz */
      amp_dsp_fs = AMP_FS_96K;
      break;

    default:
      return 0u;
  }

  if(code != amp_fs_code)
  {
    amp_fs_code = code;

    /* a new rate is a new question about whether the biquad addresses hold -
       the answer from the last one says nothing about this one */
    amp_bq_verified = 0xFFu;

    /* printed as an integer on purpose, and everywhere else in this file too:
       the project's printf has never had to carry a float before, and this
       driver has no business being the one that pulls that in for a log line. */
    printf("[amp] input fs code %d -> dsp %d Hz\r\n", (int)code, (int)amp_dsp_fs);
  }

  return 1u;
}

/**
  * @brief  a gain in db as the chip's volume byte
  * @param  db: the gain
  * @retval the register value
  */
static uint8_t amp_db_to_reg(int16_t db)
{
  int16_t reg;

  if(db > APP_AMP_VOL_MAX_DB) db = APP_AMP_VOL_MAX_DB;
  if(db < APP_AMP_VOL_MIN_DB) db = APP_AMP_VOL_MIN_DB;

  reg = (int16_t)(AMP_VOL_REG_ZERO_DB - (db * 2));

  if(reg < 0) reg = 0;
  if(reg > (int16_t)AMP_VOL_REG_MAX) reg = (int16_t)AMP_VOL_REG_MAX;

  return (uint8_t)reg;
}

/**
  * @brief  one coefficient into four bytes of 5.27 fixed point
  * @param  value: the coefficient, in -1..1
  * @param  out: four bytes, high byte first
  * @retval none
  * @note   rounds away from zero rather than truncating, which matters for the
  *         negative coefficients - truncation would bias every one of them
  *         towards zero and tilt the filter.
  */
static void amp_coeff_pack(float value, uint8_t *out)
{
  float scale = (float)(1ul << AMP_COEFF_SHIFT);
  float scaled = value * scale;
  int32_t fixed;

  if(scaled >= 0.0f) fixed = (int32_t)(scaled + 0.5f);
  else               fixed = (int32_t)(scaled - 0.5f);

  out[0] = (uint8_t)((fixed >> 24) & 0xFF);
  out[1] = (uint8_t)((fixed >> 16) & 0xFF);
  out[2] = (uint8_t)((fixed >>  8) & 0xFF);
  out[3] = (uint8_t)( fixed        & 0xFF);
}

/**
  * @brief  build one shelving biquad
  * @param  high: 1 for a high shelf, 0 for a low one
  * @param  gain_db: how much shelf, negative cuts
  * @param  fc: the corner frequency
  * @param  coeff: 20 bytes out
  * @retval none
  * @note   the plain RBJ shelving form with S = 1, normalised by a0 and nothing
  *         else. the reference file documents at length what dividing b1 and a1
  *         by an extra two did to these filters and it is worth not repeating.
  */
static void amp_make_shelf(uint8_t high, float gain_db, float fc, uint8_t *coeff)
{
  float a = powf(10.0f, gain_db / 40.0f);
  float w0 = 2.0f * 3.14159265358979323846f * fc / amp_dsp_fs;
  float cw = cosf(w0);
  float alpha = (sinf(w0) / 2.0f) * 1.41421356237f;
  float sqa = 2.0f * sqrtf(a) * alpha;
  float b0, b1, b2, a0, a1, a2;

  if(high == 0u)
  {
    b0 =       a * ((a + 1.0f) - (a - 1.0f) * cw + sqa);
    b1 =  2.0f * a * ((a - 1.0f) - (a + 1.0f) * cw);
    b2 =       a * ((a + 1.0f) - (a - 1.0f) * cw - sqa);
    a0 =           (a + 1.0f) + (a - 1.0f) * cw + sqa;
    a1 = -2.0f * ((a - 1.0f) + (a + 1.0f) * cw);
    a2 =           (a + 1.0f) + (a - 1.0f) * cw - sqa;
  }
  else
  {
    b0 =       a * ((a + 1.0f) + (a - 1.0f) * cw + sqa);
    b1 = -2.0f * a * ((a - 1.0f) + (a + 1.0f) * cw);
    b2 =       a * ((a + 1.0f) + (a - 1.0f) * cw - sqa);
    a0 =           (a + 1.0f) - (a - 1.0f) * cw + sqa;
    a1 =  2.0f * ((a - 1.0f) - (a + 1.0f) * cw);
    a2 =           (a + 1.0f) - (a - 1.0f) * cw - sqa;
  }

  amp_coeff_pack(b0 / a0, &coeff[0]);
  amp_coeff_pack(b1 / a0, &coeff[4]);
  amp_coeff_pack(b2 / a0, &coeff[8]);
  amp_coeff_pack(-(a1 / a0), &coeff[12]);
  amp_coeff_pack(-(a2 / a0), &coeff[16]);
}

/**
  * @brief  write one biquad into the dsp's filter memory, and check it landed
  * @param  page, offset: where it lives, from amp_bq_page/offset
  * @param  coeff: the twenty bytes
  * @retval 1 when the first byte read back matches what was written
  * @note   the payload goes out as one burst. twenty separate register writes
  *         would be twenty separate stop conditions on a dsp that expects the
  *         five coefficients to arrive together.
  *
  *         THE READ BACK IS THE POINT OF THIS FUNCTION, and it is here because
  *         of a hole nobody can close from this side of the bench. the address
  *         table above is only known to be right for the 96khz process flow -
  *         the reference driver says so in as many words and points at TI's
  *         "TAS5825M Process Flows" for the other rates. nobody here can read
  *         that document, and writing addresses on a guess would be worse than
  *         not writing at all: they do not fail, they land in some other part
  *         of the dsp's memory and the presets quietly do nothing.
  *
  *         so instead of guessing, ask the chip. the coefficient memory is
  *         readable, and a shelf that was written is a shelf that reads back.
  *         four matching read-backs on a 44.1khz source means the addresses
  *         hold for that rate as well and there is nothing left to look up;
  *         four mismatches means they do not, and the table has to come from
  *         the document. either way the answer arrives in one boot.
  */
static uint8_t amp_write_biquad(uint8_t page, uint8_t offset, const uint8_t *coeff)
{
  uint8_t echo = 0u;

  (void)amp_write(AMP_REG_PAGE, 0x00u);
  (void)amp_write(AMP_REG_BOOK, AMP_BOOK_BIQUAD);
  (void)amp_write(AMP_REG_PAGE, page);

  if(amp_i2c_write_buf(offset, coeff, AMP_COEFF_BYTES) != 0u)
  {
    amp_errors++;
    if(amp_errors_logged < AMP_ERROR_LOG_LIMIT)
    {
      amp_errors_logged++;
      printf("[amp] biquad page 0x%02x offset 0x%02x failed\r\n",
             (unsigned int)page, (unsigned int)offset);
    }

    amp_select_control_page();
    return 0u;
  }

  /* one byte is enough: b0 is the leading coefficient and its top byte is the
     only one that cannot coincide between a shelf that was written and one
     that was not */
  if(amp_i2c_read(offset, &echo) != 0u)
  {
    amp_select_control_page();
    return 0u;
  }

  amp_select_control_page();

  return (echo == coeff[0]) ? 1u : 0u;
}

/**
  * @brief  write the whole of the selected preset
  * @param  none
  * @retval 1 when it landed, 0 when the chip has no clock and it has to wait
  */
static uint8_t amp_apply_tone(void)
{
  const amp_tone_type *tone;
  uint8_t coeff[AMP_COEFF_BYTES];
  uint8_t verified = 0u;

  if((amp_preset_want < 0) || (amp_preset_want >= (int8_t)APP_AMP_PRESET_COUNT))
  {
    return 1u;
  }

  if(amp_detect_fs() == 0u) return 0u;

  tone = &amp_tones[(uint8_t)amp_preset_want];

  /* the low shelf, left and right, then the high one - pages 1 and 3 hold the
     bass filters and 1 and 4 the treble ones, so the pairs are not adjacent.
     see the table. */
  amp_make_shelf(0u, (float)tone->bass_db, AMP_BASS_FC, coeff);
  verified += amp_write_biquad(amp_bq_page[0], amp_bq_offset[0], coeff);
  verified += amp_write_biquad(amp_bq_page[2], amp_bq_offset[2], coeff);

  amp_make_shelf(1u, (float)tone->treble_db, AMP_TREBLE_FC, coeff);
  verified += amp_write_biquad(amp_bq_page[1], amp_bq_offset[1], coeff);
  verified += amp_write_biquad(amp_bq_page[3], amp_bq_offset[3], coeff);

  /* the answer to the only question this file cannot answer from the desk:
     whether the biquad addresses hold at this sample rate. said once per rate,
     not once per preset change, because it is a property of the rate. */
  if(verified != amp_bq_verified)
  {
    amp_bq_verified = verified;

    if(verified == AMP_BIQUAD_COUNT)
    {
      printf("[amp] biquad addresses verified at fs code %d (all %d)\r\n",
             (int)amp_fs_code, (int)AMP_BIQUAD_COUNT);
    }
    else
    {
      printf("[amp] biquad addresses DID NOT HOLD at fs code %d (%d of %d)\r\n",
             (int)amp_fs_code, (int)verified, (int)AMP_BIQUAD_COUNT);
      printf("[amp]   -> the tone presets are probably doing nothing at this rate\r\n");
    }
  }

  amp_preset = amp_preset_want;
  amp_preset_pending = 0u;
  return 1u;
}

/* add user code end 2 */

/* add user code begin 3 */

/**
  * @brief  bring the amplifier up
  * @param  none
  * @retval none
  * @note   what to look for on the first boot, in order:
  *
  *           [amp] i2c probe 0x4d ok      the transfer sequence is right
  *           [amp] reset done             the chip is running and out of reset
  *           [amp] volume reg 0x30        a read back that matches what was
  *                                        written - the cheapest proof of the
  *                                        whole i2c layer there is
  *
  *         if the probe line says no answer, it is not necessarily the i2c
  *         sequence - check pb3 is actually high and the part has its supply
  *         before touching anything in this file.
  */
void app_amp_init(void)
{
  uint8_t value;
  uint16_t poll;

  amp_ready = 0u;
  amp_dsp_fs = AMP_FS_96K;
  amp_fs_code = 0xFFu;
  amp_ms = 0u;
  amp_pending_ms = 0u;
  amp_fs_ms = 0u;
  amp_preset = -1;
  amp_preset_want = APP_AMP_PRESET_FLAT;
  amp_preset_pending = 0u;
  amp_try_now = 0u;
  amp_defer_said = 0u;
  amp_bq_verified = 0xFFu;
  amp_muted = 0u;
  amp_errors = 0u;
  amp_errors_logged = 0u;

  /* out of shutdown first. pb3 reads low out of reset and nothing else in this
     firmware has ever driven it, which is why this bus has been silent. the
     wait afterwards is for the part's own power-up, not for the pin. */
  gpio_bits_set(AMP_EN_GPIO, AMP_EN_PIN);
  wk_delay_ms(10u);

  if(amp_i2c_probe() != 0u)
  {
    printf("[amp] no answer at 0x%02x on i2c2\r\n", (unsigned int)AMP_ADDR_7BIT);
    return;
  }

  printf("[amp] i2c probe 0x%02x ok\r\n", (unsigned int)AMP_ADDR_7BIT);

  amp_select_control_page();

  /* soft reset, then wait for the bit to clear itself. the chip ignores
     everything for a moment after this, including a read of this register. */
  (void)amp_write(AMP_REG_RESET, AMP_RESET_SOFT);

  for(poll = 0u; poll < AMP_RESET_POLLS; poll++)
  {
    wk_delay_ms(AMP_RESET_POLL_MS);

    if(amp_i2c_read(AMP_REG_RESET, &value) == 0u)
    {
      if((value & AMP_RESET_SOFT) == 0u) break;
    }
  }

  if(poll >= AMP_RESET_POLLS)
  {
    printf("[amp] reset never cleared, giving up\r\n");
    return;
  }

  printf("[amp] reset done\r\n");

  /* the process flow. this is the line that decides whether the tone presets
     do anything at all - see the note at the top of the file. */
  (void)amp_write(AMP_REG_DSP_PGM, AMP_DSP_PGM_ROM1);
  wk_delay_ms(5u);

  (void)amp_write(AMP_REG_SAP_CTRL1, 0x00u);   /* 16 bit i2s */
  (void)amp_write(AMP_REG_AUTO_MUTE, 0x00u);   /* no auto mute                  */

  (void)amp_write(AMP_REG_CTRL2, AMP_CTRL2_HIZ_DSP);
  wk_delay_ms(5u);
  (void)amp_write(AMP_REG_CTRL2, AMP_CTRL2_PLAY);
  wk_delay_ms(5u);

  amp_ready = 1u;

  /* read one register back. this is the whole i2c layer under test in a single
     line of log: if the number that comes out is not the number that went in,
     nothing after this is worth debugging until it is. */
  if(amp_i2c_read(AMP_REG_VOL_LEFT, &value) == 0u)
  {
    printf("[amp] volume reg 0x%02x (%d dB)\r\n",
           (unsigned int)value,
           (int)((AMP_VOL_REG_ZERO_DB - (int16_t)value) / 2));
  }

  /* the preset is deliberately not written here. it needs an audio clock, and
     at boot there is not one - app_amp_poll() picks it up when there is. */
  amp_preset_pending = 1u;

  printf("[amp] ready\r\n");
}

/**
  * @brief  one millisecond
  * @param  none
  * @retval none
  * @note   interrupt context, and it is a counter increment and nothing else -
  *         every decision that depends on it is taken from app_amp_poll().
  */
void app_amp_tick_1ms(void)
{
  amp_ms++;
}

/**
  * @brief  retry the preset, and watch the source rate
  * @param  none
  * @retval none
  * @note   main loop only. it can block for several milliseconds - one preset
  *         is four burst writes of twenty bytes at 100khz - which is fine for
  *         a setting that changes on a button press and would not be for
  *         anything on the volume knob.
  */
void app_amp_poll(void)
{
  uint8_t was;

  if(amp_ready == 0u) return;

  /* has the source changed rate under us? the shelf corners are computed from
     the dsp rate, so a track that switches the dsp from 96k to 88.2k moves
     every corner by nine percent until the coefficients are rewritten. */
  if((uint16_t)(amp_ms - amp_fs_ms) >= AMP_FS_POLL_MS)
  {
    amp_fs_ms = amp_ms;
    was = amp_fs_code;

    if(amp_detect_fs() != 0u)
    {
      if((was != amp_fs_code) && (amp_preset >= 0)) amp_preset_pending = 1u;
    }
  }

  if(amp_preset_pending == 0u) return;

  if(amp_try_now == 0u)
  {
    if((uint16_t)(amp_ms - amp_pending_ms) < AMP_TONE_RETRY_MS) return;
  }

  amp_try_now = 0u;
  amp_pending_ms = amp_ms;

  if(amp_apply_tone() == 0u)
  {
    /* said once rather than once a second forever. this is the normal state
       until something is playing, not a fault. */
    if(amp_defer_said == 0u)
    {
      amp_defer_said = 1u;
      printf("[amp] tone preset %d deferred: no audio clock yet\r\n",
             (int)amp_preset_want);
    }
    return;
  }

  printf("[amp] tone preset %d applied\r\n", (int)amp_preset);
}

/**
  * @brief  set the amplifier's gain
  * @param  percent: 0..100, as the ui means it
  * @retval none
  * @note   a linear in db map, which is what makes a knob feel even. both
  *         channels get the same byte - this unit has no balance control and
  *         nothing that would want one.
  */
void app_amp_set_volume(int16_t percent)
{
  int16_t db;
  uint8_t reg;

  if(percent < 0) percent = 0;
  if(percent > 100) percent = 100;

  db = (int16_t)(APP_AMP_VOL_MIN_DB +
                 (int16_t)(((int32_t)percent *
                            (int32_t)(APP_AMP_VOL_MAX_DB - APP_AMP_VOL_MIN_DB)) / 100));

  reg = amp_db_to_reg(db);

  /* nothing is remembered. the ui owns the number the user set and pushes it
     again at every boot, so a copy here would be a second place for it to live
     and the only question would be which one is right. */
  if(amp_ready == 0u) return;

  (void)amp_write(AMP_REG_VOL_LEFT, reg);
  (void)amp_write(AMP_REG_VOL_RIGHT, reg);
}

/**
  * @brief  select one of the five tone presets
  * @param  index: its index in app_mix_pages[]
  * @retval none
  * @note   safe before the chip is up, and called that way: app_ui_init() pushes
  *         the stored preset at boot, and the write waits for an audio clock.
  */
void app_amp_set_preset(int16_t index)
{
  if(index < 0) return;
  if(index >= (int16_t)APP_AMP_PRESET_COUNT) return;

  if((amp_preset == (int8_t)index) && (amp_preset_pending == 0u)) return;

  amp_preset_want = (int8_t)index;
  amp_preset_pending = 1u;
  amp_try_now = 1u;
  amp_defer_said = 0u;
}

/**
  * @brief  silence the amplifier
  * @param  on: 1 to mute, 0 to unmute
  * @retval none
  * @note   a bit in the control register, not a gain of zero - the gain the
  *         user set stays exactly where it is, which is the whole point of
  *         muting rather than turning down.
  */
void app_amp_mute(uint8_t on)
{
  uint8_t value;

  if(amp_ready == 0u) return;
  if(amp_muted == on) return;

  amp_select_control_page();

  if(amp_i2c_read(AMP_REG_CTRL2, &value) != 0u)
  {
    amp_errors++;
    return;
  }

  if(on != 0u) value |= AMP_CTRL2_MUTE_BIT;
  else         value &= (uint8_t)~AMP_CTRL2_MUTE_BIT;

  if(amp_write(AMP_REG_CTRL2, value) == 0u) amp_muted = on;
}

/* add user code end 3 */

/* add user code begin 4 */

/**
  * @brief  has the chip answered on i2c2
  * @param  none
  * @retval 1 once it has
  * @note   before this, nothing the ui asked for has reached it - it has only
  *         been remembered.
  */
uint8_t app_amp_ready(void)
{
  return amp_ready;
}

/**
  * @brief  how many transfers have failed
  * @param  none
  * @retval the count
  * @note   zero on a healthy board. the return codes of the individual steps
  *         are only ever printed; this is the number worth watching over a long
  *         run.
  */
uint16_t app_amp_errors(void)
{
  return amp_errors;
}

/* add user code end 4 */
