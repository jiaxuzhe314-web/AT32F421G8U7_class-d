/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_lcd.c
  * @brief    the panel itself: Z280IT010 module, 240x320, ili9341, 4 wire spi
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
#include "app_lcd.h"
#include "wk_system.h"

/* add user code begin 0 */
/* the panel is a Z280IT010 - a 2.8 inch 240x320 tft built on an ili9341
   controller and wired for the 4 wire serial interface.

   THE BUS RUNS ON THE SPI1 PERIPHERAL, and it did not always - the history is
   worth knowing, because a board with the old wiring is a real thing that can
   turn up, and the fix for it is not in this file.

   the board used to wire the module's two data lines crossed: the module's SDI,
   its input, landed on pa6, and its SDO, its output, landed on pa7 - while the
   spi1 peripheral insists pa6 is its input and pa7 is its output, and nothing on
   this part can swap those roles. handing the bus to the peripheral then meant
   driving our own output into the panel's output and listening on a wire the
   panel never drives: a short between two push-pull drivers, not merely a wrong
   reading - which is why the panel showed a blank screen and read back all ones
   while the peripheral was in charge. the driver worked around it by driving the
   clock and both data lines as plain gpio, with the roles swapped in software.

   those two nets have since been crossed back on the board. pa5, pa6 and pa7
   are the peripheral's again, muxed by wk_spi1_init(), and lcd_xfer() is a
   plain exchange over the hardware - about ten times the throughput of the bit
   loop it replaced. if this ever has to run on a board with the original wiring
   again, the answer is the wire, not the firmware.

   what the module spec and the controller datasheet settled:

     - 4 wire serial means scl, sda (the panel's input), sdo (its output), plus
       cs and the d/c line. the panel takes sda on the RISING edge of scl and
       drives sdo on the falling one, which is spi mode 0 - and that is exactly
       how wk_spi1_init() sets the peripheral up: polarity low, phase first
       edge. the vendor reference asks for mode 3 instead, which samples on the
       very same rising edge, so the two are equivalent for a write.
     - the datasheet asks for a 100ns write cycle and a 150ns read cycle - 10mhz
       and 6.7mhz - while the vendor's own code runs this panel at 18mhz, so the
       spec is conservative. at a 120mhz apb2 the divider in wk_spi1_init() is
       /2, which is 60mhz: six times the datasheet, and an experiment rather than
       an oversight - see the note there for what it costs and what to watch.
       /4 is 30mhz and is the setting this bus is known to hold, /8 is 15mhz.

   the register values below are the vendor's own, copied from the
   stm32f103c8 reference project that ships with this module. an earlier draft
   used the widely copied adafruit sequence - the same commands, but different
   vcom, panel driving and gamma values, and a five millisecond wait after the
   reset where the vendor waits a hundred. either of those is enough to leave a
   picture that is in the controller's memory and impossible to see, so the
   sequence is now copied rather than reasoned about.

   note the vendor does not send 0xef before the power commands, even though the
   datasheet marks those as needing the extended command set. the earlier draft
   did; it is gone, because the vendor's sequence is the one known to work on
   this module.

   still unconfirmed:

     - nothing in this firmware resets the panel. RESTBT (pb4) turned out to be
       the BLUETOOTH module's reset, not the panel's, so the soft reset below is
       the only one there is - and if this panel turns out to need a hardware
       reset, the pin driving it has to be found on the schematic first.

       an earlier version of this note went on to say that this was fine "when
       the module pulls its own reset line up, as most do". that reasoning was
       wrong and is worth recording as wrong: pb4 comes out of wk_gpio_config()
       as a PUSH-PULL OUTPUT DRIVEN LOW, and a pull-up resistor on a module
       cannot win against that. the bluetooth module sat in reset until
       app_bt_init() started releasing it - see the note there.
     - the module carries a resistive touch layer (xl / yu / xr / yd on its
       flex) but the board brings only one adc channel out to that corner, and
       that one is the battery divider on pb1 - there is no control line left
       for a 4 wire panel anyway. whatever the touch layer is for, it is not
       for this firmware. */
/* add user code end 0 */

/* private typedef -----------------------------------------------------------*/
/* add user code begin private typedef */

/* add user code end private typedef */

/* private define ------------------------------------------------------------*/
/* add user code begin private define */
/* how long to leave the controller alone after the soft reset. a reset needs on
   the order of a hundred milliseconds before the controller will take commands
   again, so this is waited twice - the vendor's code does the same. */
#define APP_LCD_RESET_WAIT_MS   50

/* the three bus pins - pa5 sck, pa6 miso, pa7 mosi - belong to the spi1
   peripheral and are muxed in wk_spi1_init(). cs and d/c are not part of the
   bus and stay plain gpio, driven by lcd_cs() and lcd_dc() below.

   cs in particular has to stay software: the panel and the font chip share that
   one line at OPPOSITE levels, so it is not a thing the peripheral could drive
   even if it were asked to. see the note on the bus functions further down. */

/* TEMPORARY experiment, off by default, and now a long shot.

   this started as a hunt for a missing hardware reset. that hunt is over: the
   board does not drive the panel's reset at all, only pulls it up, so the soft
   reset below is the only one there is - and the panel is powered and lit, so
   it is not being held down by anything.

   what is left is that one output pin sits unused and low from reset, PDN0
   (pb3), and it might still be an enable this panel wants. raising it costs
   nothing - the amplifier driver owns that pin later anyway - but it is no
   longer the likely answer, so try it after the obvious things rather than
   before them. */
#define APP_LCD_TRY_SPARE_PINS  0

/* the two commands that bracket a frame write */
#define APP_LCD_CMD_COLUMN      0x2Au
#define APP_LCD_CMD_PAGE        0x2Bu
#define APP_LCD_CMD_MEMORY_WR   0x2Cu
/* add user code end private define */

/* private macro -------------------------------------------------------------*/
/* add user code begin private macro */

/* add user code end private macro */

/* private variables ---------------------------------------------------------*/
/* add user code begin private variables */

/* add user code end private variables */

/* private function prototypes -----------------------------------------------*/
/* add user code begin function prototypes */
static uint8_t lcd_xfer(uint8_t out);
static void lcd_cs(uint8_t level);
static void lcd_dc(uint8_t level);
static void lcd_write8(uint8_t data);
static void lcd_flush(void);
static uint8_t lcd_read8(void);
static void lcd_cmd(uint8_t cmd);
static void lcd_param(uint8_t data);
static void lcd_data16(uint16_t data);
static void lcd_program(void);
/* add user code end function prototypes */

/* private user code ---------------------------------------------------------*/
/* add user code begin 1 */

/**
  * @brief  assert or release the chip select
  * @param  level: 1 to deselect, 0 to select
  * @retval none
  */
static void lcd_cs(uint8_t level)
{
  if(level != 0u) gpio_bits_set(LCD_CS_GPIO_PORT, LCD_CS_PIN);
  else            gpio_bits_reset(LCD_CS_GPIO_PORT, LCD_CS_PIN);
}

/**
  * @brief  select command or data
  * @param  level: 0 for a command, 1 for data
  * @retval none
  */
static void lcd_dc(uint8_t level)
{
  if(level != 0u) gpio_bits_set(LCD_DC_GPIO_PORT, LCD_DC_PIN);
  else            gpio_bits_reset(LCD_DC_GPIO_PORT, LCD_DC_PIN);
}

/**
  * @brief  exchange one byte with whichever slave is selected
  * @param  out: the byte to send
  * @retval the byte that arrived
  * @note   the peripheral runs full duplex, so every byte sent brings one back,
  *         and the panel answers while the next byte is going out. the first bit
  *         back is always junk - it is the tail of the byte before - which is
  *         exactly why the panel's read commands want a dummy byte first.
  *
  *         three waits, and each one is load bearing. the transmit wait is what
  *         stops a second byte being written over one that is still in the shift
  *         register. the receive wait is what makes this function return only
  *         once the byte has finished on the wire, so a caller that raises cs
  *         straight afterwards is not cutting the last clock off. the busy wait
  *         covers the trailing half cycle, in which the sampling edge has
  *         happened but sck has not yet come back low - which is where the panel
  *         wants it before cs rises.
  */
static uint8_t lcd_xfer(uint8_t out)
{
  uint8_t in;

  while(spi_i2s_flag_get(SPI1, SPI_I2S_TDBE_FLAG) == RESET);
  spi_i2s_data_transmit(SPI1, out);

  while(spi_i2s_flag_get(SPI1, SPI_I2S_RDBF_FLAG) == RESET);
  in = (uint8_t)spi_i2s_data_receive(SPI1);

  while(spi_i2s_flag_get(SPI1, SPI_I2S_BF_FLAG) != RESET);

  return in;
}

/**
  * @brief  push one byte down the wire
  * @param  data: the byte
  * @retval none
  * @note   this is the stream writer, not the round trip: it waits for the
  *         transmit register and nothing else, so a run of pixel bytes costs
  *         one wait per byte instead of the full exchange lcd_xfer() does. the
  *         byte that comes back is left for lcd_flush(), which is also the only
  *         place that waits for the last bit to leave the shifter - because
  *         that is the only place /cs or d/c moves afterwards.
  */
static void lcd_write8(uint8_t data)
{
  while(spi_i2s_flag_get(SPI1, SPI_I2S_TDBE_FLAG) == RESET);
  spi_i2s_data_transmit(SPI1, (uint16_t)data);
}

/**
  * @brief  wait for the stream to finish and drop what came back
  * @param  none
  * @retval none
  * @note   every place that changes /cs or d/c has to call this first: the
  *         panel latches d/c with the last bit, and it ends a transaction when
  *         /cs rises, so neither may move while a byte is still on the wire.
  *
  *         the received side is drained here as well. a write stream leaves the
  *         receive register full and its overrun flag set, and a read
  *         transaction that started on top of that would take an old byte for
  *         an answer. reading dt clears both.
  */
static void lcd_flush(void)
{
  while(spi_i2s_flag_get(SPI1, SPI_I2S_BF_FLAG) != RESET);

  if(spi_i2s_flag_get(SPI1, SPI_I2S_RDBF_FLAG) != RESET)
  {
    (void)spi_i2s_data_receive(SPI1);
  }
}

/**
  * @brief  pull one byte back off the wire
  * @param  none
  * @retval the byte that arrived
  * @note   the panel answers while the next byte is going out, so a dummy byte
  *         has to be sent to make the clock that brings one in. its first bit is
  *         always the tail of the previous one - hence the extra byte the panel
  *         asks for after a read command.
  */
static uint8_t lcd_read8(void)
{
  return lcd_xfer(0xFFu);
}

/**
  * @brief  send a command byte
  * @param  cmd: the command
  * @retval none
  * @note   leaves d/c high, so whatever follows is taken as data.
  *
  *         both d/c edges are behind a flush. the panel takes d/c with the last
  *         bit of the byte, so moving it while the previous parameter is still
  *         in the shifter would make that byte a command (or this one data).
  *         the entry flush covers the params the previous command left behind.
  */
static void lcd_cmd(uint8_t cmd)
{
  lcd_flush();

  lcd_dc(0u);
  lcd_write8(cmd);
  lcd_flush();

  lcd_dc(1u);
}

/**
  * @brief  send one parameter byte
  * @param  data: the parameter
  * @retval none
  */
static void lcd_param(uint8_t data)
{
  lcd_write8(data);
}

/**
  * @brief  send a 16 bit value, high byte first
  * @param  data: the value
  * @retval none
  * @note   the controller wants the high byte on the wire first, whatever this
  *         cpu's own endianness is.
  */
static void lcd_data16(uint16_t data)
{
  lcd_write8((uint8_t)((data >> 8) & 0xFFu));
  lcd_write8((uint8_t)(data & 0xFFu));
}

/**
  * @brief  program the controller
  * @param  none
  * @retval none
  * @note   cs stays low for the whole run so it reads as one burst.
  */
static void lcd_program(void)
{
  lcd_cs(0u);

  /* power control b */
  lcd_cmd(0xCFu); lcd_param(0x00u); lcd_param(0xD9u); lcd_param(0x30u);
  /* power on sequence control */
  lcd_cmd(0xEDu); lcd_param(0x64u); lcd_param(0x03u); lcd_param(0x12u); lcd_param(0x81u);
  /* driver timing control a */
  lcd_cmd(0xE8u); lcd_param(0x85u); lcd_param(0x10u); lcd_param(0x78u);
  /* power control a */
  lcd_cmd(0xCBu); lcd_param(0x39u); lcd_param(0x2Cu); lcd_param(0x00u);
  lcd_param(0x34u); lcd_param(0x02u);
  /* pump ratio control */
  lcd_cmd(0xF7u); lcd_param(0x20u);
  /* driver timing control b */
  lcd_cmd(0xEAu); lcd_param(0x00u); lcd_param(0x00u);

  /* power control 1 - VRH */
  lcd_cmd(0xC0u); lcd_param(0x21u);
  /* power control 2 - SAP[2:0], BT[3:0] */
  lcd_cmd(0xC1u); lcd_param(0x12u);

  /* vcom control 1 and 2. these decide how the panel is actually driven, and a
     wrong value here can leave a picture that is in memory but impossible to
     see - so they are not a place to guess. */
  lcd_cmd(0xC5u); lcd_param(0x32u); lcd_param(0x3Cu);
  lcd_cmd(0xC7u); lcd_param(0xC1u);

  /* memory access control: bgr swaps the colour order, mv exchanges the two
     axes and mx/my choose which way round each of them runs.

     0x08 - no exchange, no mirror - is portrait, and it is what the vendor's own
     code uses; this panel was first seen working with it.

     0x68 adds mv and mx, which is the quarter turn this product wants. the four
     values that turn the picture at all are 0x28, 0x68, 0xa8 and 0xe8: mv plus
     each combination of the two mirror bits. which of them reads upright and
     unmirrored is decided by how the glass happens to be wired to the
     controller, and no datasheet can settle that - so if 0x68 comes out
     anticlockwise, or backwards, the other three are the candidates and it is a
     matter of trying them. */
  lcd_cmd(0x36u); lcd_param(0x68u);

  /* pixel format: 16 bits per pixel, rgb565 */
  lcd_cmd(0x3Au); lcd_param(0x55u);

  /* frame rate control */
  lcd_cmd(0xB1u); lcd_param(0x00u); lcd_param(0x18u);

  /* display function control - panel driving. another register that decides
     whether anything shows at all. */
  lcd_cmd(0xB6u); lcd_param(0x0Au); lcd_param(0xA2u);

  /* 3 gamma function off, gamma curve 1 */
  lcd_cmd(0xF2u); lcd_param(0x00u);
  lcd_cmd(0x26u); lcd_param(0x01u);

  /* gamma tables */
  lcd_cmd(0xE0u);
  lcd_param(0x0Fu); lcd_param(0x20u); lcd_param(0x1Eu); lcd_param(0x09u);
  lcd_param(0x12u); lcd_param(0x0Bu); lcd_param(0x50u); lcd_param(0xBAu);
  lcd_param(0x44u); lcd_param(0x09u); lcd_param(0x14u); lcd_param(0x05u);
  lcd_param(0x23u); lcd_param(0x21u); lcd_param(0x00u);

  lcd_cmd(0xE1u);
  lcd_param(0x00u); lcd_param(0x19u); lcd_param(0x19u); lcd_param(0x00u);
  lcd_param(0x12u); lcd_param(0x07u); lcd_param(0x2Du); lcd_param(0x28u);
  lcd_param(0x3Fu); lcd_param(0x02u); lcd_param(0x0Au); lcd_param(0x08u);
  lcd_param(0x25u); lcd_param(0x2Du); lcd_param(0x0Fu);

  lcd_flush();
  lcd_cs(1u);
}

/* add user code end 1 */

/**
  * @brief  reset and program the panel
  * @param  none
  * @retval none
  */
void app_lcd_init(void)
{
  /* add user code begin app_lcd_init 0 */

  /* add user code end app_lcd_init 0 */

#if (APP_LCD_TRY_SPARE_PINS != 0)
  /* see the note on APP_LCD_TRY_SPARE_PINS. it sits low from reset and the
     amplifier driver is what raises it later; this only tries it earlier. */
  gpio_bits_set(PDN0_GPIO_PORT, PDN0_PIN);
#endif

  /* park the dma before a single byte goes out. the bus is polled now, so
     nothing needs those channels - and dma1 channel 3 is armed by main() with a
     buffer of zeroes, which would otherwise feed the data register this driver
     is about to write by hand. wk_spi1_init() already leaves the transmitter
     request off, so there is nothing in flight at this point; this is the other
     half of the same guard.

     with the wiring as it stands a stray burst would be harmless rather than the
     short it used to be on the crossed board, but two thousand no-op command
     bytes clocked into whichever slave happens to be selected are not something
     to leave running either. */
  spi_i2s_dma_transmitter_enable(SPI1, FALSE);
  dma_channel_enable(DMA1_CHANNEL3, FALSE);

  /* deselect the panel and leave d/c in the data state. wk_gpio_config() left
     cs asserted, which is not where it belongs when the bus is idle. */
  lcd_cs(1u);
  lcd_dc(1u);

  /* software reset, then leave the controller alone for a while. the wait is
     not padding: after a reset the controller needs on the order of a hundred
     milliseconds before it will take commands again, and short changing it is a
     good way to have everything that follows silently ignored. */
  lcd_cs(0u);
  lcd_cmd(0x01u);
  lcd_cs(1u);
  wk_delay_ms(APP_LCD_RESET_WAIT_MS);
  wk_delay_ms(APP_LCD_RESET_WAIT_MS);

  lcd_program();

  /* sleep out, give the internal supply time to settle, then display on */
  lcd_cs(0u);
  lcd_cmd(0x11u);
  lcd_cs(1u);
  wk_delay_ms(120);

  lcd_cs(0u);
  lcd_cmd(0x29u);
  lcd_cs(1u);
  wk_delay_ms(20);

  /* a marker rather than a verdict: the peripheral cannot stall the way the old
     bit loop could, so getting here is all there is to report. the verdict is
     the line after it. */
  printf("[lcd] panel programmed\r\n");

  /* the panel's own answer, and the only check on this board that proves the
     wiring, the spi mode and the clock at the same time - without depending on
     any one init value being right. a healthy bus prints 0x9341 here; anything
     else means the module's sdo is not reaching pa6, and the wire is the place
     to look, not this file. */
  (void)app_lcd_read_id();

  /* add user code begin app_lcd_init 1 */

  /* add user code end app_lcd_init 1 */
}

/**
  * @brief  read the controller's identification
  * @param  none
  * @retval the id, or 0 when the panel said nothing
  * @note   this is the acceptance test for the bus, and app_lcd_init() runs it on
  *         every boot. while the board's data lines were crossed the panel's sdo
  *         never reached this side, so the answer was always all ones and the
  *         number meant nothing - the wiring has since been put right, and a
  *         healthy module answers 0x9341.
  */
uint16_t app_lcd_read_id(void)
{
  /* add user code begin app_lcd_read_id 0 */

  /* add user code end app_lcd_read_id 0 */

  uint8_t raw[4];
  uint8_t i;
  uint16_t id;

  lcd_cs(0u);
  lcd_dc(0u);
  lcd_write8(0x04u);            /* read display identification information */
  lcd_flush();                  /* the byte is out before d/c moves */
  lcd_dc(1u);

  for(i = 0u; i < 4u; i++) raw[i] = lcd_read8();

  lcd_cs(1u);

  id = (uint16_t)(((uint16_t)raw[1] << 8) | (uint16_t)raw[2]);

  /* all four bytes, not just the id: when something is wrong, what came back is
     more use than the fact that it was wrong. a healthy ili9341 answers
     00 93 41 00. */
  printf("[lcd] id raw: %02x %02x %02x %02x\r\n",
         (unsigned int)raw[0], (unsigned int)raw[1],
         (unsigned int)raw[2], (unsigned int)raw[3]);
  printf("[lcd] id: %04x %s\r\n", (unsigned int)id,
         (id == 0x9341u) ? "(ili9341, ok)" : "(unexpected)");

  /* add user code begin app_lcd_read_id 1 */

  /* add user code end app_lcd_read_id 1 */

  return id;
}

/**
  * @brief  hand the bus to the panel
  * @param  none
  * @retval none
  */
void app_lcd_bus_select_panel(void)
{
  lcd_flush();
  lcd_cs(0u);
}

/**
  * @brief  hand the bus to the font chip
  * @param  none
  * @retval none
  */
void app_lcd_bus_select_font(void)
{
  lcd_flush();
  lcd_cs(1u);
}

/**
  * @brief  park the bus after talking to the panel
  * @param  none
  * @retval none
  * @note   raising cs leaves the FONT chip selected, because the two slaves
  *         share the one line at opposite levels - there is no state where
  *         neither is addressed. harmless: nothing is being clocked, and it is
  *         where the panel wants cs while it is idle.
  */
void app_lcd_bus_release(void)
{
  lcd_flush();
  lcd_cs(1u);
}

/**
  * @brief  end a font chip transaction
  * @param  none
  * @retval none
  * @note   lowering cs is what tells the FONT chip a transaction is over - the
  *         opposite of the panel, whose transaction ends when cs rises.
  *         it also selects the panel, which does no harm: nothing is clocked,
  *         and a controller with no clock on its bus sees nothing.
  *
  *         leaving this out is not a small mistake. the font chip would stay
  *         selected across two reads, take the second command for data, and
  *         stream on from where the first read stopped instead of starting at
  *         the address it was handed. the first read of a session works and
  *         everything after it is whatever happens to follow in the rom - which
  *         shows up as glyphs drawn from their neighbours' bytes.
  */
void app_lcd_bus_deselect_font(void)
{
  lcd_flush();
  lcd_cs(0u);
}

/**
  * @brief  send one byte to whichever slave is selected
  * @param  data: the byte
  * @retval none
  * @note   this one finishes the byte before returning. the font chip's read
  *         follows the four command and address bytes immediately, and a read
  *         that started on top of an undrained receive register would take the
  *         last address byte for the first data byte.
  */
void app_lcd_bus_write8(uint8_t data)
{
  lcd_write8(data);
  lcd_flush();
}

/**
  * @brief  receive one byte from whichever slave is selected
  * @param  none
  * @retval the byte that arrived
  */
uint8_t app_lcd_bus_read8(void)
{
  return lcd_read8();
}

/**
  * @brief  open a window in the frame memory
  * @param  x0, y0: top left corner, inclusive
  * @param  x1, y1: bottom right corner, inclusive
  * @retval none
  * @note   leaves the bus selected and the controller in write-memory mode, so
  *         app_lcd_push() may follow. app_lcd_end() closes it.
  */
void app_lcd_begin(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
  app_lcd_bus_select_panel();
  lcd_cmd(APP_LCD_CMD_COLUMN); lcd_data16(x0); lcd_data16(x1);
  lcd_cmd(APP_LCD_CMD_PAGE);   lcd_data16(y0); lcd_data16(y1);
  lcd_cmd(APP_LCD_CMD_MEMORY_WR);
}

/**
  * @brief  write one pixel into the open window
  * @param  color: rgb565
  * @retval none
  */
void app_lcd_push(uint16_t color)
{
  lcd_data16(color);
}

/**
  * @brief  close the window
  * @param  none
  * @retval none
  */
void app_lcd_end(void)
{
  app_lcd_bus_release();
}

/**
  * @brief  fill the whole screen with one colour
  * @param  color: rgb565
  * @retval none
  */
void app_lcd_clear(uint16_t color)
{
  app_lcd_fill_rect(0u, 0u, APP_LCD_WIDTH, APP_LCD_HEIGHT, color);
}

/**
  * @brief  fill a rectangle
  * @param  x, y: top left corner
  * @param  w, h: size, clipped to the screen
  * @param  color: rgb565
  * @retval none
  */
void app_lcd_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
  /* add user code begin app_lcd_fill_rect 0 */

  /* add user code end app_lcd_fill_rect 0 */

  uint32_t count;

  if((w == 0u) || (h == 0u)) return;
  if((x >= (uint16_t)APP_LCD_WIDTH) || (y >= (uint16_t)APP_LCD_HEIGHT)) return;

  if(((uint32_t)x + (uint32_t)w) > (uint32_t)APP_LCD_WIDTH)
  {
    w = (uint16_t)((uint32_t)APP_LCD_WIDTH - (uint32_t)x);
  }
  if(((uint32_t)y + (uint32_t)h) > (uint32_t)APP_LCD_HEIGHT)
  {
    h = (uint16_t)((uint32_t)APP_LCD_HEIGHT - (uint32_t)y);
  }

  /* one transaction from the column address through to the last pixel, which is
     what app_lcd_begin() opens and app_lcd_end() closes. the panel expects the
     pixel stream to keep running once 0x2c has been issued. */
  app_lcd_begin(x, y, (uint16_t)(x + w - 1u), (uint16_t)(y + h - 1u));

  count = (uint32_t)w * (uint32_t)h;
  while(count != 0u)
  {
    app_lcd_push(color);
    count--;
  }

  app_lcd_end();

  /* add user code begin app_lcd_fill_rect 1 */

  /* add user code end app_lcd_fill_rect 1 */
}

/* add user code begin 2 */

/* add user code end 2 */
