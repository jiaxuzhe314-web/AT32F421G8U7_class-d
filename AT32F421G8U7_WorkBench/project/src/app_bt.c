/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_bt.c
  * @brief    the ans-bt301m bluetooth module on usart2: commands out, answers
  *           and lyrics back in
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
#include "app_bt.h"
#include "app_lyric.h"
#include "wk_system.h"

/* add user code begin 0 */
/* the module speaks ascii at commands in, and puts three unrelated things back
   out on the same wire:

     OK / ERROR          the answer to whatever was asked
     +XXX=...            the answer's payload, or an unsolicited notice
     <GC>..</GC>         a lyric line, with <QM>..</QM> carrying the track and
                         the artist
     anything else       firmware that echoes the command back

   all of it arrives on usart2 rx, which is one dma ring, and this file is its
   only reader. that is not tidiness: the lyric module used to own the ring
   outright and treat every byte in it as text, so the first time an AT answer
   landed between two lyric lines both would have been wrong. one reader, one
   demultiplexer, and everything downstream is handed whole things.

   THE MODULE IS NOT LISTENING FOR THE FIRST SECOND AND A HALF. it shares this
   rail and comes up far slower than this chip, so anything sent at boot goes
   nowhere. that is why no command here is sent by its caller: the ui asks for
   a mode and a volume long before the module can hear either, app_bt_set_*()
   writes the request down, and the state machine below delivers it once the
   module has answered an AT.

   THE TRANSMIT SIDE IS POLLED, NOT INTERRUPT DRIVEN. at 115200 a character is
   about 87us and the longest command is fifteen of them, so one call here costs
   a little over a millisecond. nothing calls it from an interrupt - the
   transport commands come from the key and the encoder, which the main loop
   runs - so blocking for that is the honest trade against a queue that would
   have to be sized, drained and rate-limited for no benefit. */
/* add user code end 0 */

/* private define ------------------------------------------------------------*/
/* add user code begin private define */

/* how long the module needs after the rail comes up before it will answer
   anything. the datasheet does not say, so this is deliberately generous: the
   cost of being early is a command silently lost, and the cost of being late
   is a second of nothing. */
#define BT_BOOT_QUIET_MS       1500u
/* how long to wait for the answer to the probe. much shorter than the quiet
   period on purpose - a module that is up answers in single-digit
   milliseconds, so anything past this is a lost probe rather than a slow one,
   and the probe is retried rather than failed. */
#define BT_PROBE_TIMEOUT_MS     300u
/* the same idea for the four setup commands. they are not retried
   individually: every one of them is re-established at the next boot anyway,
   and one of them is only a read-back. */
#define BT_STEP_TIMEOUT_MS      400u
/* how often +BTSTAT is refreshed once the module is up. 1 hz is enough: the
   module itself takes a second or two to move its own state, and the playing
   screen now paints a key press optimistically, so a faster poll only bought
   traffic. the short press still falls back to this value when there has been
   no prediction and no +BTINFO answer.

   the source and the signal strength have their own clocks below. */
#define BT_STATUS_PERIOD_MS    1000u
#define BT_SOURCE_PERIOD_MS    2000u
#define BT_RSSI_PERIOD_MS      2000u
/* how often to re-arm the length/position push if it has gone quiet. the
   command enables a one-second push (ANS3.0.4 and later take 1 rather than the
   older 100ms-step value), so this is not a poll: it only fires when reports
   have stopped for this long. */
#define BT_INFO_RETRY_MS       5000u

/* how fast the volume is walked with SPKVOL+/-. the official command set has
   no absolute form - only query, + and - - so a target level is reached one
   step at a time instead of in one write. */
#define BT_VOL_STEP_MS           50u
/* BRING-UP ONLY - for this long after boot, every line the module sends is
   echoed to usart1, and then the trace goes quiet. when the protocol
   misbehaves this is the difference between "the module did not answer" and
   "the module answered something we did not understand", which are different
   investigations. delete the window once the board is stable. */
#define BT_TRACE_MS           10000u

/* one at answer line. the longest the module sends that this file keeps is a
   phonebook row it does not, at forty-odd bytes; a +HOSTNAME is the longest
   thing it does, and that is under twenty. */
#define BT_LINE_BYTES            64u
/* one <GC> or <QM> payload. a full width lyric line is twenty characters,
   which is sixty bytes as utf-8, and a track-and-artist is longer than that -
   hence the spare room. the lyric side keeps its own 96 byte line. */
#define BT_BLOCK_BYTES          128u
#define BT_TITLE_BYTES           96u
#define BT_VERSION_BYTES         40u

/* how many spins a transmit byte gets before it is dropped. at 115200 one byte
   is about 87us and one turn of the loop is a handful of cycles at 120mhz, so
   this is several milliseconds - far past any real byte, and far short of
   forever. the port is up before anything here is called, so a timeout means
   the peripheral itself has stopped, and a byte nobody can send is not worth
   freezing the unit over. */
#define BT_TX_TIMEOUT         100000u

/* where the boot state machine is. the four in the middle are all the same
   shape - one command, sent once, with the module's answer moving it on. */
#define BT_STAGE_WAIT             0u
#define BT_STAGE_PROBE            1u
#define BT_STAGE_TPMODE           2u
#define BT_STAGE_LYRIC            3u
#define BT_STAGE_VER              4u
#define BT_STAGE_VOLUME           5u
#define BT_STAGE_EQ               6u
#define BT_STAGE_APPLY            7u
#define BT_STAGE_READY            8u

/* what the byte scanner is looking at */
#define BT_MARK_NONE              0u
#define BT_MARK_OPEN              1u
#define BT_MARK_GC                2u
#define BT_MARK_QM                3u

#define BT_BLOCK_GC               0u
#define BT_BLOCK_QM               1u

/* add user code end private define */

/* private macro -------------------------------------------------------------*/
/* add user code begin private macro */

/* add user code end private macro */

/* private variables ---------------------------------------------------------*/
/* add user code begin private variables */

/* where the dma writer had got to when the line last went quiet, and whether
   there is anything new to look at. written from the idle interrupt, read from
   the main loop - 16 bit on purpose, so the pair cannot be seen half-updated
   against each other on this part. the same arrangement the lyric module used,
   and for the same reason: the dma cannot see silence, and silence is the only
   frame delimiter the module gives us. */
static volatile uint16_t bt_frame_end;
static volatile uint8_t  bt_frame_ready;
static uint16_t bt_read;

/* milliseconds since app_bt_init(). the driver's only clock, and the only
   thing the 1ms tick does. */
static volatile uint32_t bt_ms;

/* the boot state machine. bt_started is what keeps it parked until the power
   latch completes: the module is held in reset from power-up until then. */
static uint8_t  bt_started;
static uint8_t  bt_stage;
static uint32_t bt_stage_start_ms;
static uint8_t  bt_stage_sent;
static uint8_t  bt_ready;
/* what the module last answered: 0 nothing yet, 1 OK, 2 ERROR. the state
   machine consumes it by moving on. */
static uint8_t  bt_resp;

/* what the ui asked for and the module has not heard yet. the mode and the
   volume are the two settings the module owns, and both are pushed at boot by
   app_ui_init() - which runs long before the module is listening, and would
   otherwise be pushing them into a module that is still coming up. */
static uint8_t  bt_want_mode;
static uint8_t  bt_want_mode_valid;
static int16_t  bt_want_vol;
static uint8_t  bt_want_vol_valid;
/* the level being stepped towards, and the pace of the walk */
static int16_t  bt_vol_target;
static uint8_t  bt_vol_stepping;
static uint32_t bt_vol_ms;
static uint8_t  bt_want_eq;
static uint8_t  bt_want_eq_valid;

/* what the module reported. these are the module's numbers, not the stored
   settings - the two only agree once boot has pushed the stored value back at
   it, which is what makes the boot read-back worth doing: it is the only way
   to see what the module was holding before we overwrote it. */
static int16_t  bt_volume;
static uint8_t  bt_volume_known;
static uint8_t  bt_eq;
static uint8_t  bt_eq_known;
static uint32_t bt_duration_ms;
static uint32_t bt_position_ms;
static uint32_t bt_position_version;
static uint8_t  bt_position_valid;
/* +BTINFO's third field: 0 stopped, 1 playing, 2 paused, 3/4 seeking, 255 error */
static uint8_t  bt_info_state;
static uint8_t  bt_info_valid;

static uint8_t  bt_status;
static int16_t  bt_rssi;
static char     bt_title[BT_TITLE_BYTES];
static uint32_t bt_title_version;
static char     bt_version[BT_VERSION_BYTES];
static uint32_t bt_status_ms;
static uint32_t bt_source_ms;
static uint32_t bt_rssi_ms;
/* when the info push was last armed, or a report last arrived. the difference
   is what decides whether BT_INFO_RETRY_MS has passed. */
static uint32_t bt_info_ms;

/* the source the module last reported with +MODE. unknown until it answers. */
static uint8_t  bt_source;

/* the line being assembled */
static char     bt_line[BT_LINE_BYTES];
static uint16_t bt_line_len;

/* the <GC> / <QM> scanner and the block it is assembling.

   the five byte tail is kept beside the text rather than read out of it: the
   text buffer stops accepting bytes once it is full, but the terminator still
   has to be recognised, or one overlong block would swallow the rest of the
   stream. the three byte open buffer holds what followed a '<' while the
   scanner is still deciding whether that was a marker at all. */
static uint8_t  bt_mark_state;
static char     bt_mark_open[3];
static uint8_t  bt_mark_open_len;
static char     bt_tail[5];
static char     bt_block[BT_BLOCK_BYTES];
static uint16_t bt_block_len;
static uint8_t  bt_block_over;

/* add user code end private variables */

/* private function prototypes -----------------------------------------------*/
/* add user code begin function prototypes */

static uint8_t     bt_str_eq(const char *a, const char *b);
static int32_t     bt_atoi(const char *s);
static void        bt_copy(char *dst, const char *src, uint16_t size);
static uint16_t    bt_write_index(void);
static void        bt_tx_byte(uint8_t b);
static void        bt_send_quiet(const char *cmd);
static void        bt_say(const char *text);
static void        bt_rx_trace(const char *text);

static void        bt_rx_byte(uint8_t b);
static void        bt_line_append(char c);
static void        bt_handle_line(void);
static uint8_t     bt_has_high_byte(void);
static void        bt_parse_field(void);
static void        bt_field(const char *name, const char *arg);
static uint32_t    bt_atohex(const char *s);
static void        bt_play_info(void);
static void        bt_parse_info(const char *arg);

static uint8_t     bt_marker_byte(uint8_t b);
static void        bt_marker_replay(void);
static void        bt_block_start(void);
static void        bt_block_byte(uint8_t b);
static void        bt_block_finish(uint8_t kind);
static uint8_t     bt_tail_is(const char *close);

static void        bt_enter(uint8_t stage);
static const char *bt_boot_cmd(uint8_t stage);
static void        bt_boot_step(void);
static void        bt_periodic(void);
static void        bt_apply_wants(void);
static void        bt_send_mode(uint8_t index);
static void        bt_volume_step(void);
static void        bt_send_eq(uint8_t index);
static void        bt_store_volume(int32_t level);

/* add user code end function prototypes */

/* private user code ---------------------------------------------------------*/
/* add user code begin 1 */

/**
  * @brief  compare two c strings
  * @param  a, b: the strings
  * @retval 1 when they are equal
  * @note   this project does not include <string.h> anywhere, and this file is
  *         not going to be the first. the handful of things the driver needs
  *         out of it are these few functions, and having them here means the
  *         behaviour is visible rather than assumed.
  */
static uint8_t bt_str_eq(const char *a, const char *b)
{
  while((*a != '\0') && (*b != '\0'))
  {
    if(*a != *b) return 0u;
    a++;
    b++;
  }

  return (*a == *b) ? 1u : 0u;
}

/**
  * @brief  decimal, with an optional sign
  * @param  s: the text
  * @retval the number, or 0 when there is none
  * @note   +RSSI is the one parameter that arrives negative. anything that is
  *         not a digit ends the number, which is what makes this work on
  *         "+RSSI=-54" and on "+SPKVOL=+" alike - the second of those is a
  *         relative step and reads as zero, which is the right answer for a
  *         value this driver never asks for.
  */
static int32_t bt_atoi(const char *s)
{
  int32_t value = 0;
  uint8_t negative = 0u;

  if(*s == '-')
  {
    negative = 1u;
    s++;
  }
  else if(*s == '+')
  {
    s++;
  }

  while((*s >= '0') && (*s <= '9'))
  {
    value = (value * 10) + (int32_t)(*s - '0');
    s++;
  }

  return (negative != 0u) ? -value : value;
}

/**
  * @brief  a c string into a fixed buffer
  * @param  dst: where it goes
  * @param  src: the string
  * @param  size: the buffer, terminator included
  * @retval none
  * @note   truncated rather than overrun. the caller passes the size so there
  *         is one place that knows each buffer's length.
  */
static void bt_copy(char *dst, const char *src, uint16_t size)
{
  uint16_t i = 0u;

  if(size == 0u) return;

  while((i < (uint16_t)(size - 1u)) && (src[i] != '\0'))
  {
    dst[i] = src[i];
    i++;
  }

  dst[i] = '\0';
}

/**
  * @brief  how far the dma writer has got around the ring
  * @param  none
  * @retval the index the next received byte will land on
  * @note   the dma counts down what is left to move, so the distance travelled
  *         is the buffer size less that number.
  */
static uint16_t bt_write_index(void)
{
  return (uint16_t)(DMA1_CHANNEL5_BUF_BYTES - dma_data_number_get(DMA1_CHANNEL5));
}

/**
  * @brief  one byte out of the transmit register
  * @param  b: the byte
  * @retval none
  * @note   spins on TDBE, which usart_flag_get() reports straight out of the
  *         status register - not through the interrupt enables, which is a
  *         trap this port has fallen into before. the transmitter is already
  *         on from wk_usart2_init().
  *
  *         the spin is bounded. a port that never reports ready is a dead
  *         peripheral, and waiting for it forever would take the whole unit
  *         down with it - including the power key's long-press shutdown hold,
  *         which is the only way out. dropping the byte instead costs one
  *         command on a bus that is already broken.
  */
static void bt_tx_byte(uint8_t b)
{
  uint32_t timeout = BT_TX_TIMEOUT;

  while(usart_flag_get(USART2, USART_TDBE_FLAG) == RESET)
  {
    timeout--;
    if(timeout == 0u) return;
  }

  usart_data_transmit(USART2, (uint16_t)b);
}

/**
  * @brief  one line on the usart1 trace
  * @param  text: the line, without its ending
  * @retval none
  * @note   BRING-UP ONLY, along with the window in bt_rx_trace(). every call
  *         here is from the main loop - the parser never runs from the idle
  *         interrupt - so printf is allowed.
  */
static void bt_say(const char *text)
{
  printf("%s\r\n", text);
}

/**
  * @brief  one received line on the usart1 trace, inside the bring-up window
  * @param  text: the line
  * @retval none
  * @note   separate from bt_say() because this one is on a clock. the boot
  *         milestones are worth saying whenever they happen; the raw stream is
  *         worth reading once and then it is only noise - and a one hertz
  *         AT+BTSTAT means "OK" and a status line once a second forever.
  */
static void bt_rx_trace(const char *text)
{
  if(bt_ms >= BT_TRACE_MS) return;

  printf("[bt] <- %s\r\n", text);
}

/* add user code end 1 */

/* add user code begin 2 */
/* the parsing side. one byte in, and whatever it turned out to be handed to
   whoever owns that kind of thing.

   the order matters and it is the whole of the demultiplexer: the marker
   scanner gets first refusal on every byte, because a <GC> block can contain
   anything at all - including, in principle, the letters OK. only what the
   scanner declines is allowed to build a line. */

/**
  * @brief  offer one received byte to the scanner, then to the line
  * @param  b: straight out of the ring
  * @retval none
  */
static void bt_rx_byte(uint8_t b)
{
  if(bt_marker_byte(b) != 0u) return;

  /* the module ends every line with <CR><LF>; the carriage return is dropped
     rather than acted on, because a bare <CR> is not a line ending here */
  if(b == 0x0Au)
  {
    bt_handle_line();
    return;
  }
  if(b == 0x0Du) return;

  bt_line_append((char)b);
}

/**
  * @brief  add a byte to the line being assembled
  * @param  c: the byte
  * @retval none
  * @note   a line that runs out of room is dropped whole rather than truncated
  *         - bt_handle_line() refuses anything that filled the buffer, because
  *         half an answer is worse than no answer.
  */
static void bt_line_append(char c)
{
  if(bt_line_len < BT_LINE_BYTES)
  {
    bt_line[bt_line_len] = c;
    bt_line_len++;
  }
}

/**
  * @brief  the module finished a line - work out what it was
  * @param  none
  * @retval none
  * @note   four cases, and the last one is the interesting one. a line made of
  *         printable ascii that is not OK, ERROR or a +XXX field is either the
  *         module echoing our own command back or noise, and both are dropped.
  *         a line carrying high bytes is text, and goes to the lyric consumer.
  *
  *         that last branch exists because the <GC> wrapper is what the
  *         programming guide documents, not what every firmware build does -
  *         and because it is what keeps "type gbk at the module's rx with a
  *         serial terminal" a usable way to exercise the display without a
  *         phone in the loop.
  */
static void bt_handle_line(void)
{
  if(bt_line_len == 0u) return;

  /* filled the buffer, so its ending is missing and it is not an answer */
  if(bt_line_len >= BT_LINE_BYTES)
  {
    bt_line_len = 0u;
    return;
  }

  bt_line[bt_line_len] = '\0';

  if(bt_str_eq(bt_line, "OK"))
  {
    bt_resp = 1u;
    bt_rx_trace("OK");
  }
  else if(bt_str_eq(bt_line, "ERROR"))
  {
    bt_resp = 2u;
    bt_rx_trace("ERROR");
  }
  else if(bt_line[0] == '+')
  {
    bt_rx_trace(bt_line);
    bt_parse_field();
  }
  else if((bt_line_len >= 3u) && (bt_line[0] == 'M') && (bt_line[2] == '+'))
  {
    /* the bt301 scheme's track information: MT+ total, MK+ elapsed, M1/M2
       track numbers, MF filename. only T and K are kept. */
    bt_rx_trace(bt_line);
    bt_play_info();
  }
  else if(bt_has_high_byte() != 0u)
  {
    bt_rx_trace(bt_line);
    app_lyric_push(bt_line, bt_line_len);
  }
  /* else: an echo of our own command, or something that is not ours */

  bt_line_len = 0u;
}

/**
  * @brief  does the line carry any byte above ascii
  * @param  none
  * @retval 1 when it does
  * @note   the test for "this is gbk text rather than protocol". a command echo
  *         is pure ascii, so it cannot pass this and cannot reach the lyric
  *         display by accident.
  */
static uint8_t bt_has_high_byte(void)
{
  uint16_t i;

  for(i = 0u; i < bt_line_len; i++)
  {
    if((uint8_t)bt_line[i] >= 0x80u) return 1u;
  }

  return 0u;
}

/**
  * @brief  split a "+XXX=value" line and hand the halves over
  * @param  none
  * @retval none
  * @note   the '=' is turned into a terminator in place, which is what lets the
  *         two halves be passed as ordinary c strings without a copy. a line
  *         with no '=' is a field name on its own and carries nothing worth
  *         keeping.
  */
static void bt_parse_field(void)
{
  uint16_t eq = 0u;

  while((eq < bt_line_len) && (bt_line[eq] != '=')) eq++;

  if(eq >= bt_line_len) return;

  bt_line[eq] = '\0';

  /* past the '+' that opens every field name, and past the '=' */
  bt_field(&bt_line[1], &bt_line[eq + 1u]);
}

/**
  * @brief  keep one field out of an answer
  * @param  name: the field name, "+" already removed
  * @param  arg: everything after the "=", as a c string
  * @retval none
  * @note   only the fields something reads back are kept. the module sends a
  *         good many more than this and they are all already on the trace -
  *         storing one with no reader would be state that can only go stale.
  *         adding a field is a branch here and a getter in the header.
  */
static void bt_field(const char *name, const char *arg)
{
  int32_t value;

  if(bt_str_eq(name, "SPKVOL"))
  {
    bt_store_volume(bt_atoi(arg));
    return;
  }

  if(bt_str_eq(name, "EQ"))
  {
    value = bt_atoi(arg);

    if((value < 0) || (value >= (int32_t)APP_BT_EQ_COUNT)) return;
    if((bt_eq_known != 0u) && (bt_eq == (uint8_t)value)) return;

    bt_eq = (uint8_t)value;
    bt_eq_known = 1u;
    printf("[bt] eq %d\r\n", (int)bt_eq);
    return;
  }

  if(bt_str_eq(name, "BTSTAT"))
  {
    value = bt_atoi(arg);
    if((value < 0) || (value > 10)) return;
    if(bt_status == (uint8_t)value) return;

    /* said out loud whenever it moves, and not only inside the trace window.
       this is the one number that tells a link that is up from a module that
       is simply answering, and it is the first thing worth knowing when the
       phone will not connect - the window would have closed long before. */
    bt_status = (uint8_t)value;
    printf("[bt] status %d\r\n", (int)value);
    return;
  }

  if(bt_str_eq(name, "RSSI"))
  {
    bt_rssi = (int16_t)bt_atoi(arg);
    return;
  }

  if(bt_str_eq(name, "VER"))
  {
    bt_copy(bt_version, arg, BT_VERSION_BYTES);
    printf("[bt] version %s\r\n", bt_version);
    return;
  }

  if(bt_str_eq(name, "TIME"))
  {
    value = bt_atoi(arg);

    /* milliseconds. the ceiling is a day, which no track reaches and which
       keeps a garbled line from wrapping the progress bar. */
    if((value <= 0) || (value > 86400000)) return;
    if(bt_duration_ms == (uint32_t)value) return;

    bt_duration_ms = (uint32_t)value;
    return;
  }

  if(bt_str_eq(name, "BTINFO"))
  {
    bt_parse_info(arg);
    return;
  }

  if(bt_str_eq(name, "MODE"))
  {
    uint8_t source;

    if(bt_str_eq(arg, "BT"))       source = (uint8_t)APP_BT_SOURCE_BT;
    else if(bt_str_eq(arg, "AUX")) source = (uint8_t)APP_BT_SOURCE_AUX;
    else if(bt_str_eq(arg, "USB")) source = (uint8_t)APP_BT_SOURCE_USB;
    else if(bt_str_eq(arg, "SD"))  source = (uint8_t)APP_BT_SOURCE_SD;
    else return;   /* IDLE, SLEEP, or a value this build does not know */

    if(bt_source != source)
    {
      bt_source = source;
      printf("[bt] source %d\r\n", (int)source);
    }
    return;
  }
}

/**
  * @brief  hexadecimal, as the bt301 report lines print it
  * @param  s: the text
  * @retval the number, or 0 when there is none
  * @note   MT/MK carry seconds of play time in uppercase hex.
  */
static uint32_t bt_atohex(const char *s)
{
  uint32_t value = 0u;
  uint8_t  c;
  uint8_t  d;

  while(*s != '\0')
  {
    c = (uint8_t)*s;

    if((c >= '0') && (c <= '9'))      d = (uint8_t)(c - '0');
    else if((c >= 'A') && (c <= 'F')) d = (uint8_t)(c - 'A' + 10u);
    else if((c >= 'a') && (c <= 'f')) d = (uint8_t)(c - 'a' + 10u);
    else break;

    value = (value << 4) | (uint32_t)d;
    s++;
  }

  return value;
}

/**
  * @brief  one MT/MK line from the bt301 scheme
  * @param  none
  * @retval none
  * @note   MT+ is the track's total length in seconds; MK+ is how far into it
  *         the module is, also in seconds. M1/M2/MF are track numbers and the
  *         filename, and are left alone.
  *
  *         MK is the position read-back the playing screen prefers. without it
  *         the screen runs a local clock against MT, which is why keeping both
  *         matters.
  */
static void bt_play_info(void)
{
  uint32_t sec;

  if(bt_line[1] == 'T')
  {
    sec = bt_atohex(&bt_line[3]);

    if((sec == 0u) || (sec >= 86400u)) return;
    if(bt_duration_ms == (sec * 1000u)) return;

    bt_duration_ms = sec * 1000u;
    return;
  }

  if(bt_line[1] == 'K')
  {
    sec = bt_atohex(&bt_line[3]);

    if(sec >= 86400u) return;

    bt_position_ms = sec * 1000u;
    bt_position_valid = 1u;
    bt_position_version++;
  }
}

/**
  * @brief  +BTINFO=<total ms>,<position ms>,<state>
  * @param  arg: everything after the '=', still comma separated
  * @retval none
  * @note   all three fields are hexadecimal, no 0x, as the module prints them.
  *         this is the one report that carries the position, so it is what the
  *         progress bar actually trusts; the local clock only fills the gaps
  *         between reports.
  *
  *         state: 0 stopped, 1 playing, 2 paused, 3 fast-forward, 4 rewind,
  *         255 error. only 1 counts as playing for the clock.
  */
static void bt_parse_info(const char *arg)
{
  uint32_t duration;
  uint32_t position;
  uint32_t state;
  const char *p = arg;

  /* the push is armed and alive; do not re-arm it */
  bt_info_ms = bt_ms;

  duration = bt_atohex(p);
  while((*p != '\0') && (*p != ',')) p++;
  if(*p == ',') p++;

  position = bt_atohex(p);
  while((*p != '\0') && (*p != ',')) p++;
  if(*p == ',') p++;

  state = bt_atohex(p);

  if((duration != 0u) && (duration < 86400000u))
  {
    bt_duration_ms = duration;
  }

  if(position < 86400000u)
  {
    bt_position_ms = position;
    bt_position_valid = 1u;
    bt_position_version++;
  }

  if((state <= 4u) || (state == 255u))
  {
    bt_info_state = (uint8_t)state;
    bt_info_valid = 1u;

    /* A natural track end is reported as stopped. Clear both lyric rows now;
       paused and seeking retain them, and a later track no longer has to
       supply the first new line before the old lyric disappears. */
    if(state == 0u) app_lyric_clear();
  }
}

/**
  * @brief  the module's level as it reported it
  * @param  level: the value out of "+SPKVOL="
  * @retval none
  * @note   out of range values are refused rather than clamped: this is the
  *         module reporting its own state, so a value past APP_BT_VOL_MAX
  *         means the scale is wrong, not that the module is loud.
  *
  *         the comparison is done before the narrowing to int16_t on purpose.
  *         a garbled line can carry a number far past the field, and a cast
  *         first would fold it into range and store it as if the module had
  *         meant it.
  */
static void bt_store_volume(int32_t level)
{
  if(level < 0) return;
  if(level > (int32_t)APP_BT_VOL_MAX) return;

  /* the first read-back is worth saying even when it happens to equal the
     default, because it is the only evidence the query was answered at all */
  if((bt_volume_known != 0u) && (bt_volume == level)) return;

  bt_volume = level;
  bt_volume_known = 1u;

  printf("[bt] module volume %d\r\n", (int)level);
}

/* add user code end 2 */

/* add user code begin 3 */
/* the <GC> / <QM> scanner.

   it runs on every byte ahead of the line assembler, and it only ever claims a
   byte once it is sure. everything else - a lone '<' in the middle of an
   answer, a '<' followed by nothing recognisable - is put back into the line
   exactly as it arrived. */

/**
  * @brief  offer a byte to the marker scanner
  * @param  b: the byte
  * @retval 1 when the scanner took it, 0 when the line should have it
  * @note   the open state checks one character at a time against the only
  *         bytes that can legally follow a '<' here, so a false start costs
  *         one comparison and gives the bytes straight back.
  */
static uint8_t bt_marker_byte(uint8_t b)
{
  switch(bt_mark_state)
  {
    case BT_MARK_NONE:
      if(b == '<')
      {
        bt_mark_state = BT_MARK_OPEN;
        bt_mark_open_len = 0u;
        return 1u;
      }
      return 0u;

    case BT_MARK_OPEN:
      /* "GC>" and "QM>" are the only two things that can follow. the check is
         deliberately generous about order - <CG> gets as far as the third byte
         before being rejected - because bailing on the first unexpected
         character is what keeps the common case cheap. */
      if((b != 'G') && (b != 'Q') && (b != 'C') && (b != 'M') && (b != '>'))
      {
        bt_marker_replay();
        return 0u;
      }

      bt_mark_open[bt_mark_open_len] = (char)b;
      bt_mark_open_len++;
      if(bt_mark_open_len < 3u) return 1u;

      if((bt_mark_open[0] == 'G') && (bt_mark_open[1] == 'C') && (bt_mark_open[2] == '>'))
      {
        bt_mark_state = BT_MARK_GC;
        bt_block_start();
        return 1u;
      }

      if((bt_mark_open[0] == 'Q') && (bt_mark_open[1] == 'M') && (bt_mark_open[2] == '>'))
      {
        bt_mark_state = BT_MARK_QM;
        bt_block_start();
        return 1u;
      }

      bt_marker_replay();
      return 1u;

    case BT_MARK_GC:
    case BT_MARK_QM:
      bt_block_byte(b);
      return 1u;

    default:
      break;
  }

  bt_mark_state = BT_MARK_NONE;
  return 0u;
}

/**
  * @brief  hand a false start back to the line
  * @param  none
  * @retval none
  * @note   the bytes go back through the line append and not through
  *         bt_rx_byte(), or a second '<' inside the replayed run would start
  *         the scan over and the text would never land. the cost is that a
  *         real marker beginning inside those few bytes is missed - which
  *         would need the module to send "<<GC>" or the like, and is not worth
  *         the recursion to cover.
  */
static void bt_marker_replay(void)
{
  uint8_t i;

  bt_line_append('<');

  for(i = 0u; i < bt_mark_open_len; i++)
  {
    bt_line_append(bt_mark_open[i]);
  }

  bt_mark_state = BT_MARK_NONE;
  bt_mark_open_len = 0u;
}

/**
  * @brief  a marker was recognised - start collecting its text
  * @param  none
  * @retval none
  */
static void bt_block_start(void)
{
  bt_block_len = 0u;
  bt_block_over = 0u;

  bt_tail[0] = '\0';
  bt_tail[1] = '\0';
  bt_tail[2] = '\0';
  bt_tail[3] = '\0';
  bt_tail[4] = '\0';
}

/**
  * @brief  one byte inside a <GC> or <QM> block
  * @param  b: the byte
  * @retval none
  * @note   the rolling tail is updated before the overflow test, so the closing
  *         marker is recognised whether or not there was room for the text.
  */
static void bt_block_byte(uint8_t b)
{
  bt_tail[0] = bt_tail[1];
  bt_tail[1] = bt_tail[2];
  bt_tail[2] = bt_tail[3];
  bt_tail[3] = bt_tail[4];
  bt_tail[4] = (char)b;

  if(bt_block_len < BT_BLOCK_BYTES)
  {
    bt_block[bt_block_len] = (char)b;
    bt_block_len++;
  }
  else
  {
    bt_block_over = 1u;
  }

  if(bt_mark_state == BT_MARK_GC)
  {
    if(bt_tail_is("</GC>") != 0u) bt_block_finish(BT_BLOCK_GC);
  }
  else
  {
    if(bt_tail_is("</QM>") != 0u) bt_block_finish(BT_BLOCK_QM);
  }
}

/**
  * @brief  does the last five bytes match a closing marker
  * @param  close: "</GC>" or "</QM>"
  * @retval 1 when they do
  */
static uint8_t bt_tail_is(const char *close)
{
  uint8_t i;

  for(i = 0u; i < 5u; i++)
  {
    if(bt_tail[i] != close[i]) return 0u;
  }

  return 1u;
}

/**
  * @brief  a block closed - hand its text to whoever wants it
  * @param  kind: BT_BLOCK_GC for a lyric line, BT_BLOCK_QM for the track
  * @retval none
  * @note   the five byte terminator is trimmed off the end, which is why the
  *         text is not copied anywhere first - the buffer is the frame and the
  *         terminator is simply given back.
  */
static void bt_block_finish(uint8_t kind)
{
  bt_mark_state = BT_MARK_NONE;

  /* the block ran past what we keep. the terminator was still recognised, so
     the stream is in step and the scan can carry straight on - there is just
     nothing worth handing over. */
  if(bt_block_over != 0u) return;
  if(bt_block_len < 5u) return;

  bt_block_len = (uint16_t)(bt_block_len - 5u);
  bt_block[bt_block_len] = '\0';

  if(bt_block_len == 0u) return;

  if(kind == BT_BLOCK_GC)
  {
    app_lyric_push(bt_block, bt_block_len);
  }
  else
  {
    char     clean[BT_TITLE_BYTES];
    uint16_t k;

    /* a <QM> can carry the track and the artist on separate lines. a control
       byte would otherwise be looked up as a glyph, so they become spaces.

       the compare is against the cleaned text rather than the raw block: the
       module may repeat the same <QM> beside every lyric line, and comparing
       raw-to-cleaned would make every repeat look like a new track. */
    bt_copy(clean, bt_block, BT_TITLE_BYTES);

    for(k = 0u; clean[k] != '\0'; k++)
    {
      if((uint8_t)clean[k] < 0x20u) clean[k] = ' ';
    }

    if(bt_str_eq(bt_title, clean) == 0u)
    {
      bt_copy(bt_title, clean, BT_TITLE_BYTES);
      bt_title_version++;
    }
  }
}

/* add user code end 3 */

/* add user code begin 4 */
/* the boot state machine.

   it exists because the module is slower to come up than this chip is to boot.
   app_ui_init() pushes the stored mode and volume out within milliseconds of
   the rail settling, and the module will not hear them; the ui's request is
   recorded instead and delivered here, once the module has proved it is
   listening.

   nothing is retried forever except the probe. a setup step that times out
   moves on, because every one of them is either re-established at the next
   boot or only an optimisation, and a module that is up but terse should not
   cost the unit its settings. */

/**
  * @brief  move to a stage and start its clock over
  * @param  stage: the stage
  * @retval none
  */
static void bt_enter(uint8_t stage)
{
  bt_stage = stage;
  bt_stage_start_ms = bt_ms;
  bt_stage_sent = 0u;
  bt_resp = 0u;
}

/**
  * @brief  the command a configuration stage sends
  * @param  stage: the stage
  * @retval the command, or NULL when the stage is not one of them
  * @note   AT+TPMODE=0 is the one that has to be right. in transparent mode the
  *         module stops interpreting AT commands once a link is up, and a unit
  *         left in it would answer nothing on connect and look exactly like a
  *         driver that had been wired up wrong.
  */
static const char *bt_boot_cmd(uint8_t stage)
{
  switch(stage)
  {
    case BT_STAGE_TPMODE: return "AT+TPMODE=0";
    case BT_STAGE_LYRIC:  return "AT+LYRIC=1";
    case BT_STAGE_VER:    return "AT+VER";
    case BT_STAGE_VOLUME: return "AT+SPKVOL";
    case BT_STAGE_EQ:     return "AT+EQ";
    default:              return NULL;
  }
}

/**
  * @brief  one pass of the boot state machine
  * @param  none
  * @retval none
  */
static void bt_boot_step(void)
{
  uint16_t    elapsed;
  const char *cmd;

  /* the module is still in reset. nothing is sent and the clock is not
     consulted until app_bt_start() releases it. */
  if(bt_started == 0u) return;

  if(bt_stage == BT_STAGE_READY) return;

  elapsed = (uint16_t)(bt_ms - bt_stage_start_ms);

  if(bt_stage == BT_STAGE_WAIT)
  {
    if(elapsed >= BT_BOOT_QUIET_MS) bt_enter(BT_STAGE_PROBE);
    return;
  }

  if(bt_stage == BT_STAGE_PROBE)
  {
    if(bt_stage_sent == 0u)
    {
      app_bt_send_cmd("AT");
      bt_stage_sent = 1u;
      return;
    }

    if(bt_resp == 1u)
    {
      bt_say("[bt] probe ok");
      bt_enter(BT_STAGE_TPMODE);
      return;
    }

    /* no answer. either the module is slower than it should be or the link is
       not there, and neither is something to give up over - there is nothing
       the unit can usefully do without this port, so it keeps asking once a
       second until the module turns up. */
    if(elapsed >= BT_PROBE_TIMEOUT_MS)
    {
      bt_stage_sent = 0u;
      bt_stage_start_ms = bt_ms;
    }
    return;
  }

  if(bt_stage == BT_STAGE_APPLY)
  {
    bt_ready = 1u;
    bt_apply_wants();
    printf("[bt] ready, module volume %d\r\n", (int)bt_volume);
    bt_enter(BT_STAGE_READY);
    return;
  }

  /* the configuration steps, each the same shape: send once, and move on when
     the module answers - either way answers - or when it has had long enough. */
  cmd = bt_boot_cmd(bt_stage);
  if(cmd == NULL)
  {
    bt_enter(BT_STAGE_READY);
    return;
  }

  if(bt_stage_sent == 0u)
  {
    app_bt_send_cmd(cmd);
    bt_stage_sent = 1u;
    return;
  }

  if((bt_resp != 0u) || (elapsed >= BT_STEP_TIMEOUT_MS))
  {
    if(bt_resp == 2u) bt_say("[bt] module refused a setup command");
    bt_enter((uint8_t)(bt_stage + 1u));
  }
}

/**
  * @brief  push the settings the ui asked for while the module was still down
  * @param  none
  * @retval none
  */
static void bt_apply_wants(void)
{
  if(bt_want_mode_valid != 0u) bt_send_mode(bt_want_mode);

  if(bt_want_vol_valid != 0u)
  {
    /* the module has no absolute volume write; start walking towards it */
    bt_vol_target = bt_want_vol;
    bt_vol_stepping = 1u;
    bt_vol_ms = bt_ms;
  }

  if(bt_want_eq_valid != 0u)   bt_send_eq(bt_want_eq);
}

/**
  * @brief  the status poll, once the module is up
  * @param  none
  * @retval none
  * @note   +RSSI rides along only while a link is live: with nothing connected
  *         the module answers with its sentinel and the question was a waste.
  */
static void bt_periodic(void)
{
  if(bt_started == 0u) return;

  /* THE LENGTH/POSITION QUERY IS NOT GATED BY READY. it is the only source of
     the progress bar's data, and it has to keep working even when the boot
     state machine is stuck on a module that does not answer the bare AT probe
     the way this driver expects. everything else waits for READY. */
  if((bt_ms >= BT_BOOT_QUIET_MS) &&
     ((uint32_t)(bt_ms - bt_info_ms) >= BT_INFO_RETRY_MS))
  {
    bt_info_ms = bt_ms;

    /* ANS3.0.4 and later take 0..1 here, not the older 100ms-step value:
       1 means "push the time and state once a second". the module answers
       ERROR to =10, which is the older form. */
    bt_send_quiet("AT+BTINFO=1");
  }

  if(bt_stage != BT_STAGE_READY) return;

  /* the play state. 1 hz; the screen predicts a key press and +BTINFO carries
     the position, so this poll is the fallback rather than the fast path. */
  if((uint32_t)(bt_ms - bt_status_ms) >= BT_STATUS_PERIOD_MS)
  {
    bt_status_ms = bt_ms;
    bt_send_quiet("AT+BTSTAT");
  }

  /* where the module is listening. this is the only way usb and sd reach the
     screen: they are never set from here, the module switches to them when
     something is inserted and answers +MODE. the module also pushes +MODE by
     itself on a change, so the poll is a safety net as much as the source of
     truth. */
  if((uint32_t)(bt_ms - bt_source_ms) >= BT_SOURCE_PERIOD_MS)
  {
    bt_source_ms = bt_ms;
    bt_send_quiet("AT+MODE");
    /* the curve the phone may have changed, read back so the playing screen
       shows the module's value rather than only the one this unit last sent */
    bt_send_quiet("AT+EQ");
  }

  if(((bt_status == 6u) || (bt_status == 7u)) &&
     ((uint32_t)(bt_ms - bt_rssi_ms) >= BT_RSSI_PERIOD_MS))
  {
    bt_rssi_ms = bt_ms;
    bt_send_quiet("AT+RSSI");
  }
}

/* add user code end 4 */

/* add user code begin 5 */

/**
  * @brief  which input the unit listens to
  * @param  index: 0 bluetooth, 1 aux
  * @retval none
  * @note   only the two manual sources are here. usb and sd are the module's
  *         own business: it switches on insertion and reports the result
  *         through +MODE, which bt_field() keeps as bt_source.
  */
static void bt_send_mode(uint8_t index)
{
  app_bt_send_cmd((index == 1u) ? "AT+MODE=AUX" : "AT+MODE=BT");
}

/**
  * @brief  walk the module's volume towards the requested level
  * @param  none
  * @retval none
  * @note   the official command set has no absolute form: only AT+SPKVOL
  *         (query), AT+SPKVOL=+ and AT+SPKVOL=-. so the target is reached one
  *         step per BT_VOL_STEP_MS, and a final query confirms the level.
  *
  *         main loop only. the assumed level is advanced as each step goes out;
  *         the answer to the confirmation query is the truth.
  */
static void bt_volume_step(void)
{
  if(bt_vol_stepping == 0u) return;
  if(bt_ready == 0u) return;
  if((uint32_t)(bt_ms - bt_vol_ms) < BT_VOL_STEP_MS) return;

  bt_vol_ms = bt_ms;

  if(bt_volume_known == 0u)
  {
    /* ask where it is before moving; +SPKVOL fills bt_volume in */
    bt_send_quiet("AT+SPKVOL");
    return;
  }

  if(bt_volume < bt_vol_target)
  {
    bt_send_quiet("AT+SPKVOL=+");
    bt_volume++;

    if(bt_volume > (int16_t)APP_BT_VOL_MAX)
    {
      bt_volume = (int16_t)APP_BT_VOL_MAX;
    }
  }
  else if(bt_volume > bt_vol_target)
  {
    bt_send_quiet("AT+SPKVOL=-");
    bt_volume--;

    if(bt_volume < 0) bt_volume = 0;
  }
  else
  {
    bt_vol_stepping = 0u;

    /* confirm; the answer corrects bt_volume if a step was clamped */
    bt_send_quiet("AT+SPKVOL");
  }
}

/**
  * @brief  the module's equaliser curve
  * @param  index: 0..APP_BT_EQ_COUNT-1
  * @retval none
  * @note   AT+EQ=<n>, the module's own scale. a different equaliser from the
  *         one app_amp.c writes into the tas5825m, on a different chip.
  */
static void bt_send_eq(uint8_t index)
{
  char cmd[16];

  /* show the new curve at once. the two second read-back is what confirms it,
     and is also what corrects this if the module refused the write. */
  bt_eq = index;
  bt_eq_known = 1u;

  sprintf(cmd, "AT+EQ=%d", (int)index);
  app_bt_send_cmd(cmd);
}

/* add user code end 5 */

/* add user code begin 6 */

/**
  * @brief  bring the driver up, with the module still held in reset
  * @param  none
  * @retval none
  * @note   it sends nothing and it does not release the module, on purpose -
  *         see the note at the top of the file. what it does do is start
  *         reading the ring from where the writer is, so boot does not replay
  *         whatever was in it before the display existed.
  *
  *         the module stays in reset until app_bt_start(), which is called when
  *         the power latch completes. that keeps the radio from drawing current
  *         and from booting on a rail that is about to collapse if the user
  *         only tapped the key.
  */
void app_bt_init(void)
{
  /* HOLD THE MODULE IN RESET. pb4 is RESTBT and wk_gpio_config() has already
     driven it low as a push-pull output; this writes it low again so the intent
     is in this file and not only in the pin setup. it stays low until
     app_bt_start(). */
  gpio_bits_reset(RESTBT_GPIO_PORT, RESTBT_PIN);

  bt_started = 0u;
  bt_ms = 0u;

  bt_stage = BT_STAGE_WAIT;
  bt_stage_start_ms = 0u;
  bt_stage_sent = 0u;
  bt_ready = 0u;
  bt_resp = 0u;

  bt_want_mode = 0u;
  bt_want_mode_valid = 0u;
  bt_want_vol = APP_BT_VOL_DEFAULT;
  bt_want_vol_valid = 0u;
  bt_want_eq = 0u;
  bt_want_eq_valid = 0u;

  bt_volume = APP_BT_VOL_DEFAULT;
  bt_volume_known = 0u;
  bt_vol_target = APP_BT_VOL_DEFAULT;
  bt_vol_stepping = 0u;
  bt_vol_ms = 0u;
  bt_eq = 0u;
  bt_eq_known = 0u;
  bt_duration_ms = 0u;
  bt_position_ms = 0u;
  bt_position_version = 0u;
  bt_position_valid = 0u;
  bt_info_state = 0xFFu;
  bt_info_valid = 0u;
  bt_status = APP_BT_STATUS_UNKNOWN;
  bt_rssi = APP_BT_RSSI_NONE;
  bt_status_ms = 0u;
  bt_source_ms = 0u;
  bt_rssi_ms = 0u;
  bt_info_ms = 0u;
  bt_source = (uint8_t)APP_BT_SOURCE_UNKNOWN;

  bt_title[0] = '\0';
  bt_title_version = 0u;
  bt_version[0] = '\0';

  bt_line_len = 0u;
  bt_mark_state = BT_MARK_NONE;
  bt_mark_open_len = 0u;
  bt_block_len = 0u;
  bt_block_over = 0u;

  bt_frame_end = 0u;
  bt_frame_ready = 0u;
  bt_read = bt_write_index();

  /* BRING-UP ONLY. says the driver is up and that silence from here is the
     module being held, not a driver that never ran. */
  printf("[bt] init: module held in reset until power latch\r\n");
}

/**
  * @brief  release the module and start its boot state machine
  * @param  none
  * @retval none
  * @note   call when the power latch completes. this is the first moment the
  *         module is allowed out of reset: before it, the rail may still
  *         collapse under a tap that never latched, and the radio would have
  *         booted and drawn current for nothing.
  *
  *         the pulse is explicit rather than just raising the line: the module
  *         has been held low since power-up, and this gives it a clean edge and
  *         a quiet period measured from that edge.
  */
void app_bt_start(void)
{
  if(bt_started != 0u) return;

  gpio_bits_reset(RESTBT_GPIO_PORT, RESTBT_PIN);
  wk_delay_ms(10u);
  gpio_bits_set(RESTBT_GPIO_PORT, RESTBT_PIN);

  /* the module is booting now. everything below is measured from this edge. */
  bt_ms = 0u;
  bt_stage = BT_STAGE_WAIT;
  bt_stage_start_ms = 0u;
  bt_stage_sent = 0u;
  bt_ready = 0u;
  bt_resp = 0u;

  /* anything that landed in the ring while the module was held is not an
     answer to a command this driver sent. */
  bt_line_len = 0u;
  bt_mark_state = BT_MARK_NONE;
  bt_mark_open_len = 0u;
  bt_block_len = 0u;
  bt_block_over = 0u;
  bt_frame_end = 0u;
  bt_frame_ready = 0u;
  bt_read = bt_write_index();

  bt_started = 1u;

  printf("[bt] start: latch on, reset released, first probe in %d ms\r\n",
         (int)BT_BOOT_QUIET_MS);
}

/**
  * @brief  put the module to sleep before the rail goes down
  * @param  none
  * @retval none
  * @note   called from app_power_down(), after POWER has been dropped but while
  *         the held key still keeps the rail up - the same window the settings
  *         are written in. AT+MODE=SLEEP is the module's deep sleep.
  *
  *         the reset line is left high: this is a sleep, not a shutdown, and the
  *         next power-up pulses the reset anyway. bt_started is cleared so the
  *         periodic polls stop for whatever time is left; there is no coming
  *         back from here, the power latch is already gone.
  */
void app_bt_power_down(void)
{
  if(bt_started == 0u) return;

  bt_send_quiet("AT+MODE=SLEEP");
  bt_started = 0u;
}

/**
  * @brief  hold the module in reset, the hard way off
  * @param  none
  * @retval none
  * @note   stronger than app_bt_power_down(): the sleep command needs a
  *         module that still listens, and this does not. pb4 is RESTBT, driven
  *         low puts the module in reset regardless of what it was doing and
  *         however it answered. for the undervoltage cut the module must stop
  *         drawing current before the rail goes; the driver is parked the same
  *         way app_bt_power_down() parks it, so nothing polls a held module.
  */
void app_bt_hold_reset(void)
{
  gpio_bits_reset(RESTBT_GPIO_PORT, RESTBT_PIN);
  bt_started = 0u;
}

/**
  * @brief  one millisecond
  * @param  none
  * @retval none
  * @note   interrupt context, and it is a counter increment and nothing else.
  *         every decision that depends on it is taken from app_bt_poll().
  */
void app_bt_tick_1ms(void)
{
  bt_ms++;
}

/**
  * @brief  a burst on usart2 rx has gone quiet
  * @param  none
  * @retval none
  * @note   interrupt context. one register read and two stores - the same
  *         thing the lyric idle handler did, for the same reason: the dma
  *         cannot see a gap, and a gap is the only frame delimiter there is.
  */
void app_bt_idle_handler(void)
{
  bt_frame_end = bt_write_index();
  bt_frame_ready = 1u;
}

/**
  * @brief  run the driver
  * @param  none
  * @retval none
  * @note   main loop only. the boot machine goes first so a command that has
  *         to go out is not queued behind a screen repaint.
  *
  *         the ring is walked behind the writer without stopping it - the dma
  *         keeps filling it and this only ever reads what was there when the
  *         line went quiet. whatever arrives after that is left for the next
  *         pass. the loop is bounded by the ring size, so a writer that has
  *         wrapped clean past the reader costs at most one lap of stale bytes,
  *         not a hang.
  */
void app_bt_poll(void)
{
  uint16_t end;

  bt_boot_step();
  bt_periodic();
  bt_volume_step();

  if(bt_frame_ready == 0u) return;

  __disable_irq();
  end = bt_frame_end;
  bt_frame_ready = 0u;
  __enable_irq();

  while(bt_read != end)
  {
    bt_rx_byte(dma1_channel5_rx_buf[bt_read]);

    bt_read++;
    if(bt_read >= DMA1_CHANNEL5_BUF_BYTES) bt_read = 0u;
  }
}

/**
  * @brief  put one at command on the wire, with no trace line
  * @param  cmd: the command, ascii, without its ending
  * @retval none
  * @note   the carriage return and the line feed are added here rather than at
  *         every call site, because the module does not act on a line until it
  *         has both.
  *
  *         the periodic polls use this rather than app_bt_send_cmd(). at 1 hz
  *         the traced version would still print a line every second forever,
  *         which would bury every useful line in the log.
  */
static void bt_send_quiet(const char *cmd)
{
  while(*cmd != '\0')
  {
    bt_tx_byte((uint8_t)*cmd);
    cmd++;
  }

  bt_tx_byte(0x0Du);
  bt_tx_byte(0x0Au);
}

/**
  * @brief  put one at command on the wire and show it on the trace
  * @param  cmd: the command, ascii, without its ending
  * @retval none
  * @note   BRING-UP ONLY, and deliberately unconditional rather than on a
  *         window like the receive trace: when a module answers nothing, the
  *         first question is whether anything was sent at all, and a trace
  *         that has already timed out cannot answer it. the carriage return and
  *         line feed are not shown - every command has them and printing them
  *         as escapes only makes the line harder to read.
  *
  *         boot, the transport keys and the settings go through here. the ten
  *         hertz status poll does not - see bt_send_quiet().
  */
void app_bt_send_cmd(const char *cmd)
{
  printf("[bt] -> %s\r\n", cmd);
  bt_send_quiet(cmd);
}

/**
  * @brief  select the input the unit listens to
  * @param  index: 0..3
  * @retval none
  * @note   safe to call before the module is up, and it is called that way:
  *         app_ui_init() runs this to put the unit back into the mode it was
  *         left in, and the request waits for the state machine.
  */
void app_bt_set_mode(uint8_t index)
{
  if(index > 1u) return;

  bt_want_mode = index;
  bt_want_mode_valid = 1u;

  if(bt_ready != 0u) bt_send_mode(index);
}

/**
  * @brief  set the module's output level
  * @param  level: 0..APP_BT_VOL_MAX
  * @retval none
  * @note   clamped rather than refused. this one is turned by a knob and it is
  *         live, so the ends of the range are reached on the way past rather
  *         than asked for - and the page it hangs off already stops there.
  */
void app_bt_set_volume(int16_t level)
{
  if(level < 0) level = 0;
  if(level > APP_BT_VOL_MAX) level = APP_BT_VOL_MAX;

  bt_want_vol = level;
  bt_want_vol_valid = 1u;

  if(bt_ready != 0u)
  {
    /* the walk starts from bt_volume, which the boot query or the last
       confirmation left at the module's real level */
    bt_vol_target = level;
    bt_vol_stepping = 1u;
    bt_vol_ms = bt_ms;
  }
}

/**
  * @brief  ask the module for its current output level
  * @param  none
  * @retval none
  * @note   the module owns the level: it ships at 8, the phone's own volume
  *         keys can move it, and a stored value from an older record says
  *         nothing about what it is holding now. the menu asks again on the way
  *         into the volume page, and the answer lands in bt_volume through
  *         bt_store_volume(), which is what app_bt_volume() hands back.
  */
void app_bt_query_volume(void)
{
  if(bt_ready == 0u) return;

  bt_send_quiet("AT+SPKVOL");
}

/**
  * @brief  set the module's own equaliser curve
  * @param  index: 0..APP_BT_EQ_COUNT-1
  * @retval none
  * @note   refused rather than clamped: the six values are the module's scale,
  *         and a value past it means the caller has the wrong table, not that
  *         the module wants the last curve.
  *
  *         like the mode and the volume, this is held until the module answers
  *         its first AT, so the menu can push it at boot.
  */
void app_bt_set_eq(uint8_t index)
{
  if(index >= (uint8_t)APP_BT_EQ_COUNT) return;

  bt_want_eq = index;
  bt_want_eq_valid = 1u;

  if(bt_ready != 0u) bt_send_eq(index);
}

/**
  * @brief  resume playback on the module
  * @param  none
  * @retval none
  * @note   AT+PLAY rather than AT+PLAYPAUSE. the screen owns whether the unit
  *         is playing and tells the module which way to go; a toggle would put
  *         the module's own idea of that alongside the screen's, and the two
  *         would drift the first time a phone was operated directly.
  */
void app_bt_play(void)
{
  if(bt_ready != 0u) app_bt_send_cmd("AT+PLAY");
}

/**
  * @brief  pause playback on the module
  * @param  none
  * @retval none
  * @note   the unit is actually silenced by the amplifier mute beside this -
  *         see app_player_short_press(). a module that takes its time over the
  *         command would otherwise keep playing for as long as it felt like.
  */
void app_bt_pause(void)
{
  if(bt_ready != 0u) app_bt_send_cmd("AT+PAUSE");
}

/**
  * @brief  skip to the next track
  * @param  none
  * @retval none
  * @note   fired once per detent of the encoder, so a fast spin is several
  *         commands in a row. the module copes; if it ever does not, this is
  *         where the pacing belongs.
  */
void app_bt_next(void)
{
  if(bt_ready != 0u) app_bt_send_cmd("AT+FORWARD");
}

/**
  * @brief  go back to the previous track
  * @param  none
  * @retval none
  */
void app_bt_prev(void)
{
  if(bt_ready != 0u) app_bt_send_cmd("AT+BACKWARD");
}

/**
  * @brief  seek inside the current track
  * @param  forward: 1 to fast forward, 0 to rewind
  * @retval none
  * @note   one command per detent of a held knob, and nothing follows it. the
  *         module documents no way to stop a seek, so whether a single FFDW is
  *         a nudge or the start of something continuous is the module's
  *         business - and the thing to watch on the bench. if it turns out to
  *         run away, the fix is a stop after the turning stops, which is a
  *         timer here and a command in this function.
  */
void app_bt_seek(uint8_t forward)
{
  if(bt_ready == 0u) return;

  app_bt_send_cmd((forward != 0u) ? "AT+FFDW" : "AT+RWD");
}

/* add user code end 6 */

/* add user code begin 7 */

/**
  * @brief  has the module answered at all
  * @param  none
  * @retval 1 once it has
  * @note   before this, nothing the ui asked for has reached the module - it
  *         has only been written down.
  */
uint8_t app_bt_ready(void)
{
  return bt_ready;
}

/**
  * @brief  the module's output level, as it last reported it
  * @param  none
  * @retval 0..APP_BT_VOL_MAX
  * @note   the module's number, which is not the stored one until boot has
  *         pushed them together.
  */
int16_t app_bt_volume(void)
{
  return bt_volume;
}

/**
  * @brief  the equaliser curve the module last reported
  * @param  none
  * @retval 0..APP_BT_EQ_COUNT-1, or APP_BT_EQ_UNKNOWN before the first answer
  */
uint8_t app_bt_eq_get(void)
{
  return (bt_eq_known != 0u) ? bt_eq : (uint8_t)APP_BT_EQ_UNKNOWN;
}

/**
  * @brief  total length of the current track
  * @param  none
  * @retval milliseconds from +TIME, or 0 before the module reports one
  */
uint32_t app_bt_duration_ms(void)
{
  return bt_duration_ms;
}

/**
  * @brief  the playback position the module last reported
  * @param  ms: filled with the position in milliseconds
  * @param  version: filled with a number that moves on every report
  * @retval 1 when there is a position, 0 when this module has not sent one
  */
uint8_t app_bt_position(uint32_t *ms, uint32_t *version)
{
  if(bt_position_valid == 0u) return 0u;

  *ms = bt_position_ms;
  *version = bt_position_version;

  return 1u;
}

/**
  * @brief  is the module playing
  * @param  none
  * @retval 1 while it says playing, 0 otherwise
  * @note   +BTINFO's state is the direct answer; +BTSTAT 7 is the fallback for
  *         the moment before the first +BTINFO answer.
  */
uint8_t app_bt_is_playing(void)
{
  if(bt_info_valid != 0u)
  {
    return (bt_info_state == 1u) ? 1u : 0u;
  }

  return (bt_status == 7u) ? 1u : 0u;
}

/**
  * @brief  the raw connection state
  * @param  none
  * @retval the +BTSTAT value, or APP_BT_STATUS_UNKNOWN
  */
uint8_t app_bt_status(void)
{
  return bt_status;
}

/**
  * @brief  the link's signal strength
  * @param  none
  * @retval dbm, or APP_BT_RSSI_NONE with nothing connected
  */
int16_t app_bt_rssi(void)
{
  return bt_rssi;
}

/**
  * @brief  the source the module is playing
  * @param  none
  * @retval APP_BT_SOURCE_*, or unknown before the first +MODE answer
  */
uint8_t app_bt_source(void)
{
  return bt_source;
}

/**
  * @brief  the track and artist the module pushed with the lyrics
  * @param  none
  * @retval the text, or NULL before one has arrived
  * @note   the playing screen draws it above the lyric lines.
  */
const char *app_bt_media_title(void)
{
  return (bt_title[0] != '\0') ? bt_title : NULL;
}

/**
  * @brief  how many times the title has changed
  * @param  none
  * @retval a number that moves when the text above does
  * @note   the text is rewritten in place, so its address never changes and the
  *         playing screen has nothing else to compare.
  */
uint32_t app_bt_title_version(void)
{
  return bt_title_version;
}

/**
  * @brief  the module's own version string
  * @param  none
  * @retval the text out of +VER, or NULL
  */
const char *app_bt_version(void)
{
  return (bt_version[0] != '\0') ? bt_version : NULL;
}

/* add user code end 7 */
