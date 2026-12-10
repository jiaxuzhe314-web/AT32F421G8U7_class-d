/* add user code begin Header */
/**
  **************************************************************************
  * @file     app_ui.c
  * @brief    the book/page menu: tables, navigation and the key/encoder hooks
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
#include "app_ui.h"
#include "app_input.h"
#include "app_encoder.h"
#include "app_display.h"
#include "app_backend.h"
#include "app_param.h"
#include "app_player.h"
#include "app_bt.h"

/* add user code begin 0 */
/* there are two screens, and this file is where it is decided which one is up.

   the playing screen (app_player.c) is where the unit lives: what is playing,
   how loud, how much battery is left, and the key doing pause and track
   selection. the menu below is where the settings are. a long press swaps them,
   in both directions, and that is the only thing that crosses between them.

   neither screen knows the other exists. this file routes the four input
   callbacks to one or the other, and that routing is the whole of the
   relationship - which is what keeps the playing screen from growing opinions
   about books and pages, and the menu from growing opinions about tracks.

   the menu has two levels: books, and the pages inside a book.

   everything the menu contains is data. a page is a row in a table, and adding
   one that reuses an existing backend is a single row with no code behind it.
   the row says how the value behaves (does it clamp or wrap, is it a number or
   a named choice), where the value is kept, and which backend pushes it out.

   navigation, three levels:
     book level   encoder moves between books (wraps)
                  short press enters the book, landing on its first page - or
                  straight in the adjust level, for a book whose single page is
                  the whole point of it (skip_page, see app_book_type)
                  long press does nothing - there is nothing above this
     page level   encoder moves between the pages of that book (wraps)
                  short press starts adjusting the page's value
                  long press goes back up to the book list
     edit level   encoder changes the value
                  short press keeps the change and steps back - to the page, or
                  to the book list for a book that skipped it going in
                  long press drops the change and steps back the same way

   so a short press always goes one step deeper and a long press always goes
   back one step, and each level has exactly one way in and one way out.

   the value behaves differently in the two kinds of page. a number page is
   live - every detent is written out at once, because a volume or a brightness
   is judged by ear and by eye while it is still being turned. a named choice
   is not - turning only moves a candidate, and nothing reaches the backend
   until the short press. that is what makes the long press mean something for
   both kinds: for a number page it writes the entry value back, and for a
   named choice it throws away a candidate that was never sent anywhere.

   the callbacks below run from app_input_poll() and app_encoder_poll(), which
   the main loop calls. nothing here is ever reached from the 1 ms timer isr,
   which is why the display is allowed to do a blocking printf. */
/* add user code end 0 */

/* private typedef -----------------------------------------------------------*/
/* add user code begin private typedef */

/* what kind of thing a page is, which decides what the encoder and the short
   press do with it */
typedef enum
{
  APP_PAGE_NUM = 0,   /* a number between min and max; stops at the ends   */
  APP_PAGE_ENUM,      /* an index between min and max; wraps at the ends   */
  APP_PAGE_ACTION     /* not a value at all, a button. short pressing it in
                         the page list fires apply() once and steps back out
                         of the book - there is no adjust level behind it. */
} app_page_kind_type;

typedef struct
{
  const char          *name;    /* page label, in flash                             */
  app_page_kind_type   kind;
  int16_t             *value;   /* where the value lives, in ram; the menu writes it.
                                   NULL for an action page, which has none.       */
  int16_t              min;     /* number low bound, or the first index             */
  int16_t              max;     /* number high bound, or the last index             */
  int16_t              step;    /* one detent. a number page only ever lands on
                                   min + k*step, and never moves off that grid.
                                   ignored by enum and action pages. */
  const char *const   *names;   /* labels for an enum page, NULL for a number       */
  /* the backend seam, and the only thing an action page carries.
     it is handed the new value for a number page, the new index for an enum
     page, and the page's own index within its book for an action page - which
     is what lets all four mode rows share one function. NULL is fine for a page
     with nothing to push. */
  void               (*apply)(int16_t v);
} app_page_type;

typedef struct
{
  const char          *name;    /* book label, in flash */
  const app_page_type *pages;
  uint8_t              page_count;
  uint8_t              skip_page;  /* 1 to go straight from the book into the
                                      adjust level, skipping the page list.
                                      right for a book whose single page is the
                                      whole point of it. */
} app_book_type;

/* which slot of ui_values[] each setting lives in.

   these ids are the on-flash identity of the parameters, so they must never be
   renumbered: slot i in the flash record means the same setting for the life of
   the format. add a new setting on a new id, and leave a removed one as a
   reserved hole. that is what keeps a stored record readable when the set of
   settings changes - and it is why splitting the old master volume in two
   needed no format change and no version bump: slot 0 stays "the volume" and
   carries over, while the bluetooth module's own volume simply takes a new
   slot, which a record from before it existed leaves at its default. */
typedef enum
{
  PARAM_AMP_VOLUME = 0,   /* amplifier volume, 0..100. was the master volume.
                             no menu page any more - the playing screen's knob
                             is the only thing that moves it */
  PARAM_MIX        = 1,   /* mix mode, 0..2                                 */
  PARAM_MODE       = 2,   /* manual input, 0 bluetooth / 1 aux              */
  PARAM_BACKLIGHT  = 3,   /* brightness, 10..100 step 5                     */
  PARAM_BT_VOLUME  = 4,   /* bluetooth module volume, 0..APP_BT_VOL_MAX     */
  PARAM_BT_EQ      = 5,   /* bluetooth module eq, 0..APP_BT_EQ_COUNT-1      */
  PARAM_COUNT      = 6
} app_param_id_type;

/* which level the cursor is on */
typedef enum
{
  UI_LEVEL_BOOK = 0,
  UI_LEVEL_PAGE,
  UI_LEVEL_EDIT
} app_ui_level_type;

/* which of the two screens is up. the menu described above is one of them and
   the now-playing screen is the other, and this is the only place the choice
   lives - neither screen knows the other exists.

   they are siblings rather than one nested in the other, even though the menu
   is where the settings are and the playing screen is where the unit spends its
   life. a long press swaps them in both directions, which is what makes them
   read as two sides of the same thing rather than as a screen with a submenu
   hanging off it. */
typedef enum
{
  UI_LAYER_PLAY = 0,
  UI_LAYER_MENU
} app_ui_layer_type;

/* add user code end private typedef */

/* private define ------------------------------------------------------------*/
/* add user code begin private define */

/* add user code end private define */

/* private macro -------------------------------------------------------------*/
/* add user code begin private macro */
/* number of books. this expands against app_books, which is defined further
   down - a macro is not evaluated where it stands, so the order is fine. */
#define APP_BOOK_COUNT  ((uint8_t)(sizeof(app_books) / sizeof(app_books[0])))

/* add user code end private macro */

/* private variables ---------------------------------------------------------*/
/* add user code begin private variables */

/* the settings live here and nowhere else. the tables below point into them, so
   they have to be writable - only the tables themselves are const.

   these are the values app_param_load() fills in over the defaults and
   app_param_save() writes out at power-down, so the entry order is part of the
   stored format and must not be shuffled. the length comes straight from the
   enum above, so the two can never disagree. */
static int16_t ui_values[PARAM_COUNT] =
{
  60,   /* PARAM_AMP_VOLUME : audible, with room to go either way   */
  0,    /* PARAM_MIX                                                */
  0,    /* PARAM_MODE                                               */
  50,   /* PARAM_BACKLIGHT  : on, and on the 5 percent grid          */
  APP_BT_VOL_DEFAULT, /* PARAM_BT_VOLUME : the module's own default */
  0     /* PARAM_BT_EQ     : the module's flat/default curve          */
};

/* cursor */
static app_ui_level_type ui_level;
static uint8_t           ui_book;
static uint8_t           ui_page;

/* which screen is up. starts on the playing one - the unit is a player, and the
   settings are the thing it is doing when it is not playing. */
static app_ui_layer_type ui_layer;

/* the value being adjusted, and what it was on the way in. while edit level is
   active the screen shows ui_edit_value rather than the stored one; the entry
   copy is what a long press puts back. */
static int16_t ui_edit_value;
static int16_t ui_edit_entry;

/* a menu frame is owed to the glass.

   the event handlers below only set this; app_ui_poll() does the drawing. the
   playing screen has always worked that way, and the menu needs it just as
   much: a fast spin delivers several detents between two main loop passes, and
   painting each one synchronously turned a burst into a queue of frames that
   held the main loop for seconds. one frame at the end shows the same thing -
   only the last state is worth painting - and leaves the loop free to service
   the bluetooth ring and the power key in between. */
static uint8_t ui_need_draw;

/* every label in this file is written as utf-8 byte escapes rather than as
   characters. that keeps the source pure ascii, so no compiler, editor or code
   page setting can break it, and the text that reaches the font layer is utf-8
   - the same encoding as the lyrics - so there is only one rule in the whole
   application. read the comment beside each one for what it says.

   to make the escapes for a new label:
     printf '%s' "label" | od -An -tx1
   then write each byte as \xNN in order.

   mind the greedy \x escape: it swallows every following hex digit. a run of
   escapes therefore has to be ended by the closing quote or by the next
   backslash, and a label must never continue straight into a letter a-f or a
   digit. that is why a preset that ends in a number is written as two adjacent
   literals - the hanzi run ends at the closing quote and the digit is a literal
   of its own. */

/* the tables below need these before them; the functions themselves sit down
   with the rest of the private code. */
static void ui_mode_select(int16_t value);

/* the pages, one table per book. every book needs at least one page: the page
   advance takes a modulo by page_count, so an empty book would divide by zero. */

/* the volume, and it is the bluetooth module's output level on its own. the
   amplifier's gain used to be the second page here; it is the knob on the
   playing screen instead, because that is the one that changes what comes out
   of the speaker and it is judged by ear while it is being turned.

   the range is the module's own scale, not a percentage: AT+SPKVOL takes an
   absolute level and the module ships at 8 out of APP_BT_VOL_MAX. showing a
   0..100 dial over it would put a number on the glass that the user cannot
   check against anything - the module would report something else entirely
   from its own query. see the note on APP_BT_VOL_MAX in app_bt.h. */
static const app_page_type app_volume_pages[] =
{
  /* lan ya mo zu yin liang : bluetooth module volume */
  { "\xe8\x93\x9d\xe7\x89\x99\xe6\xa8\xa1\xe7\xbb\x84\xe9\x9f\xb3\xe9\x87\x8f", APP_PAGE_NUM, &ui_values[PARAM_BT_VOLUME], 0, APP_BT_VOL_MAX, 1, NULL, app_backend_set_bt_volume }
};

/* the two equalisers, as peer pages of one book. the old mix book listed the
   five amplifier presets directly; now it is an EQ book, and each side is a
   named choice on its own page.

   the bluetooth side is the module's own EQ curve - AT+EQ takes 0..5, and the
   official guide names them normal, pop, rock, jazz, classical, country. */
static const char * const app_bt_eq_names[] =
{
  /* mo ren : default */
  "\xe9\xbb\x98\xe8\xae\xa4",
  /* liu xing : pop */
  "\xe6\xb5\x81\xe8\xa1\x8c",
  /* yao gun : rock */
  "\xe6\x91\x87\xe6\xbb\x9a",
  /* jue shi : jazz */
  "\xe7\x88\xb5\xe5\xa3\xab",
  /* gu dian : classical */
  "\xe5\x8f\xa4\xe5\x85\xb8",
  /* xiang cun : country */
  "\xe4\xb9\xa1\xe6\x9d\x91"
};

/* the amplifier side keeps the five presets and their order - the stored value
   is an index into this list, exactly as it was when the rows were buttons.
   note the order is flat, bass 2, bass 1, treble 1, treble 2: the amp driver's
   preset table is in the same order, and swapping the two bass entries here
   would quietly swap what the stored value means. */
static const char * const app_amp_eq_names[] =
{
  /* mo ren : flat */
  "\xe9\xbb\x98\xe8\xae\xa4",
  /* di yin zeng qiang 2 */
  "\xe4\xbd\x8e\xe9\x9f\xb3\xe5\xa2\x9e\xe5\xbc\xba" "2",
  /* di yin zeng qiang 1 */
  "\xe4\xbd\x8e\xe9\x9f\xb3\xe5\xa2\x9e\xe5\xbc\xba" "1",
  /* gao yin zeng qiang 1 */
  "\xe9\xab\x98\xe9\x9f\xb3\xe5\xa2\x9e\xe5\xbc\xba" "1",
  /* gao yin zeng qiang 2 */
  "\xe9\xab\x98\xe9\x9f\xb3\xe5\xa2\x9e\xe5\xbc\xba" "2"
};

static const app_page_type app_mix_pages[] =
{
  /* lan ya EQ : the module's own curve */
  { "\xe8\x93\x9d\xe7\x89\x99" "EQ", APP_PAGE_ENUM, &ui_values[PARAM_BT_EQ], 0, (int16_t)(APP_BT_EQ_COUNT - 1u), 1, app_bt_eq_names,  app_backend_set_bt_eq },
  /* gong fang EQ : the amplifier's five tone presets, indices 0..4 */
  { "\xe5\x8a\x9f\xe6\x94\xbe" "EQ", APP_PAGE_ENUM, &ui_values[PARAM_MIX],   0, 4, 1, app_amp_eq_names, app_backend_set_mix }
};

/* the input modes that can be chosen by hand, one page each. there is nothing
   to adjust about a mode, so each row is an action page: short pressing it in
   the list switches the unit and drops back out, and there is no adjust level
   behind it.

   USB AND SD ARE NOT IN THIS LIST ON PURPOSE. the module selects them by
   itself when a stick or a card is inserted, and reports the change; the
   playing screen shows whatever the module says it is in. offering them here
   too would let the menu ask for a mode that the module is about to leave on
   its own.

   the two rows share one apply function and are told apart by their index,
   which is also the stored value: 0 bluetooth, 1 aux. */
static const app_page_type app_mode_pages[] =
{
  /* lan ya mo shi : bluetooth */
  { "\xe8\x93\x9d\xe7\x89\x99\xe6\xa8\xa1\xe5\xbc\x8f", APP_PAGE_ACTION, &ui_values[PARAM_MODE], 0, 0, 0, NULL, ui_mode_select },
  /* aux */
  { "AUX",                                              APP_PAGE_ACTION, &ui_values[PARAM_MODE], 0, 0, 0, NULL, ui_mode_select }
};

static const app_page_type app_backlight_pages[] =
{
  /* liang du : brightness. the floor of 10 keeps the panel from ever being
     turned fully dark, where the page that says how to turn it back up would be
     invisible. 5 percent detents put the usable values on 10,15,...,100. */
  { "\xe4\xba\xae\xe5\xba\xa6", APP_PAGE_NUM, &ui_values[PARAM_BACKLIGHT], 10, 100, 5, NULL, app_backend_set_backlight }
};

static const app_book_type app_books[] =
{
  /* lan ya yin liang : bluetooth volume. one page, and no page level of its own
     - one short press goes straight into adjusting it, the same shape as the
     backlight book below. the amplifier's gain used to sit here beside it; it is
     the knob on the playing screen instead.

     the module owns the level, so the stored value follows its read-back
     whenever the knob is not turning - which is what makes the skip safe: the
     edit opens on the level the module was really holding, and the query sent
     on the way in refreshes it for the next time. the page row still carries
     the name and the module's own scale, which is what the edit line shows. */
  { "\xe8\x93\x9d\xe7\x89\x99\xe9\x9f\xb3\xe9\x87\x8f",    app_volume_pages,    1, 1 },
  /* EQ : the bluetooth curve and the amplifier curve, side by side. */
  { "EQ",                                app_mix_pages,       2, 0 },
  /* mo shi xuan ze : mode select. only the two manual sources are in it. */
  { "\xe6\xa8\xa1\xe5\xbc\x8f\xe9\x80\x89\xe6\x8b\xa9", app_mode_pages,      2, 0 },
  /* bei guang tiao jie : backlight. its single page is the whole book, so one
     short press goes straight into adjusting it. */
  { "\xe8\x83\x8c\xe5\x85\x89\xe8\xb0\x83\xe8\x8a\x82", app_backlight_pages, 1, 1 }
};

/* add user code end private variables */

/* private function prototypes -----------------------------------------------*/
/* add user code begin function prototypes */
static void ui_value_write(const app_page_type *page, int16_t v);
static void ui_edit_step(int8_t dir);
static void ui_refresh(void);
static void ui_draw(void);
static void ui_layer_show(app_ui_layer_type layer);
/* add user code end function prototypes */

/* private user code ---------------------------------------------------------*/
/* add user code begin 1 */

/**
  * @brief  store a value and let its backend know
  * @param  page: the page whose value this is
  * @param  v: the value to store, already inside min..max
  * @retval none
  * @note   writes only on a real change, so a detent that lands on a bound and
  *         stays there does not keep poking the bus or the pwm.
  */
static void ui_value_write(const app_page_type *page, int16_t v)
{
  if(v != *page->value)
  {
    *page->value = v;
    if(page->apply != NULL) page->apply(v);
  }
}

/**
  * @brief  nudge the value being adjusted by one detent
  * @param  dir: +1 or -1
  * @retval none
  */
static void ui_edit_step(int8_t dir)
{
  const app_page_type *page;
  int16_t v;

  page = &app_books[ui_book].pages[ui_page];
  v = ui_edit_value;

  if(page->kind == APP_PAGE_ENUM)
  {
    /* a handful of named choices is a ring: turning past the last one arrives
       back at the first */
    v = (int16_t)(v + dir);
    if(v > page->max)      v = page->min;
    else if(v < page->min) v = page->max;
  }
  else
  {
    int16_t step = (page->step > 0) ? page->step : 1;

    /* a volume or a brightness stops at its end rather than jumping to the far
       end of the range under whoever is holding the knob */
    v = (int16_t)(v + (int16_t)((int16_t)dir * step));
    if(v > page->max)      v = page->max;
    else if(v < page->min) v = page->min;

    /* park it on the grid min, min+step, min+2*step, ... . with both ends of
       the range on the grid this does nothing to any value the knob produced;
       it only bites for a value the knob cannot reach, such as one that came
       out of an older record. */
    v = (int16_t)(page->min + (int16_t)(((v - page->min) / step) * step));
  }

  if(v == ui_edit_value) return;   /* already parked on the bound */

  ui_edit_value = v;

  /* a number page goes out as it is turned - that is the whole point of it. a
     named choice stays a candidate until the short press, so the backend hears
     nothing at all while the knob is moving. */
  if(page->kind == APP_PAGE_NUM) ui_value_write(page, v);
}

/**
  * @brief  switch the unit to one of the input modes
  * @param  value: the firing row's index in app_mode_pages[], which is also the
  *                mode number
  * @retval none
  * @note   being told its row's index is what lets all four mode rows share
  *         this one function.
  */
static void ui_mode_select(int16_t value)
{
  /* 0 bluetooth, 1 aux. usb and sd are not selectable here - the module picks
     them up on its own when something is inserted. */
  if((value < 0) || (value > 1)) return;

  /* remember it before sending. the page list marks the mode in force from the
     stored value, and it has to survive a power cycle so the unit comes back
     the way it was left - app_ui_init() sends it again for that reason. */
  ui_values[PARAM_MODE] = value;

  app_backend_set_mode(value);
}

/**
  * @brief  say the menu has moved and a frame is owed
  * @param  none
  * @retval none
  * @note   nothing is drawn here. the event handlers that call this may run
  *         several times per main loop pass during a spin, and only the state
  *         they leave behind is worth painting - app_ui_poll() takes the flag
  *         and draws one frame. see the note on ui_need_draw.
  */
static void ui_refresh(void)
{
  ui_need_draw = 1u;
}

/**
  * @brief  hand the current state to the display
  * @param  none
  * @retval none
  */
static void ui_draw(void)
{
  const app_book_type *book;
  const app_page_type *page;
  app_display_view_type view;
  int16_t shown;

  book = &app_books[ui_book];

  /* at book level most of the view is deliberately empty, so the display can
     tell the levels apart without a flag hunt */
  view.level      = APP_DISPLAY_BOOK;
  view.book       = book->name;
  view.book_index = ui_book;
  view.book_count = APP_BOOK_COUNT;
  view.page       = NULL;
  view.page_index = 0;
  view.page_count = book->page_count;
  view.value      = 0;
  view.value_text = NULL;

  if(ui_level != UI_LEVEL_BOOK)
  {
    page = &book->pages[ui_page];

    view.page       = page->name;
    view.page_index = ui_page;

    if(page->kind == APP_PAGE_ACTION)
    {
      /* a button has no value of its own to show. it does carry a pointer to
         the setting it belongs to, though, which is how the row whose index
         matches that setting is known to be the one in force. that pointer is
         the only reason this branch can tell a mode row from a preset row.

         the mode book is the exception: the stored value is only the manual
         choice, while the module may be playing usb or sd - selected by itself
         on insertion. the marker follows the module, so neither manual row is
         marked while an automatic source is live. */
      view.level = APP_DISPLAY_ACTION;
      view.value = *page->value;

      if(book->pages == app_mode_pages)
      {
        view.value_text = ((int16_t)ui_page == app_ui_mode_get()) ? "in use" : NULL;
      }
      else
      {
        view.value_text = (ui_page == (uint8_t)(*page->value)) ? "in use" : NULL;
      }
    }
    else
    {
      /* browsing shows what is stored, adjusting shows the candidate - which
         for a named choice is not stored anywhere until the short press
         confirms it */
      shown = (ui_level == UI_LEVEL_EDIT) ? ui_edit_value : *page->value;

      view.level = (ui_level == UI_LEVEL_EDIT) ? APP_DISPLAY_EDIT : APP_DISPLAY_PAGE;
      view.value = shown;

      /* a named choice is shown by name; a number page leaves this NULL and the
         display prints the number */
      if(page->kind == APP_PAGE_ENUM) view.value_text = page->names[shown];
    }
  }

  app_display_refresh(&view);
}

/**
  * @brief  put one of the two screens up
  * @param  layer: which one
  * @retval none
  * @note   the only thing that crosses between the two screens, and it carries
  *         three things with it: which screen is showing, how wide the input
  *         layer's double click window should be, and the first frame.
  *
  *         the window is the one that is easy to miss. the playing screen is the
  *         only screen with a double click on it, so it is the only one that
  *         can afford to hold every short press back waiting for a second one.
  *         the menu cannot: its short press is "one level deeper" and it has
  *         never had a delay, so it gets the window shut and keeps the feel it
  *         has always had.
  */
static void ui_layer_show(app_ui_layer_type layer)
{
  ui_layer = layer;

  if(layer == UI_LAYER_PLAY)
  {
    app_input_click_window_set((uint16_t)DOUBLE_CLICK_MS);
    app_player_refresh();
    return;
  }

  app_input_click_window_set(0u);

  /* the cursor comes back to the top of the book list rather than to wherever
     it happened to be left. the press that got here means "out", and landing
     back inside a book would make getting out again depend on remembering where
     you were. */
  ui_level = UI_LEVEL_BOOK;

  ui_refresh();
}

/* add user code end 1 */

/**
  * @brief  bring the menu up
  * @param  none
  * @retval none
  */
void app_ui_init(void)
{
  /* add user code begin app_ui_init 0 */

  /* add user code end app_ui_init 0 */

  const app_page_type *page;
  uint8_t b, p;

  ui_level = UI_LEVEL_BOOK;
  ui_book  = 0;
  ui_page  = 0;

  /* nothing is being adjusted yet. both are set again on the way into edit
     level, this is only here so they start from a known place. */
  ui_edit_value = 0;
  ui_edit_entry = 0;

  /* pull the stored settings in over the defaults above, before the loop below
     pushes them out to hardware. an erased, damaged or foreign record leaves
     the defaults standing, and it is not written back - the first save only
     happens once something has actually been changed. */
  (void)app_param_load(ui_values, (uint8_t)PARAM_COUNT);

  /* the stored mode used to be a four way index that included the two
     automatic sources. the menu now offers only bluetooth and aux, so migrate
     an old record: 3 was aux and becomes 1; 1 and 2 were usb and sd, which are
     no longer selectable by hand, and fall back to bluetooth. */
  if(ui_values[PARAM_MODE] == 3)      ui_values[PARAM_MODE] = 1;
  else if(ui_values[PARAM_MODE] != 0) ui_values[PARAM_MODE] = 0;

  app_display_init();

  /* push every stored value to its backend once, so the hardware agrees with
     ram from the first frame. app_ui_init() has to run after wk_tmr1_init()
     for this to stick, which is why main() calls it late. */
  for(b = 0; b < APP_BOOK_COUNT; b++)
  {
    for(p = 0; p < app_books[b].page_count; p++)
    {
      page = &app_books[b].pages[p];

      /* an action page carries no value, and letting it through here would
         fire every mode command in turn on the way up. */
      if(page->kind == APP_PAGE_ACTION) continue;

      /* the bluetooth module owns its own output level. the boot state machine
         reads it back with AT+SPKVOL, and pushing a stored value at it here
         would overwrite the level it actually came up at with one from an
         older record - which is how a page that should say 8 ended up saying
         0. the page follows the read-back instead, see app_ui_poll(). */
      if(page->value == &ui_values[PARAM_BT_VOLUME]) continue;

      /* a second line of defence on the ranges. a record can be perfectly
         valid and still hold something out of bounds - a brightness of 0 from
         a build without the floor, say - and that must not reach the hardware
         as it stands. */
      if(*page->value < page->min) *page->value = page->min;
      if(*page->value > page->max) *page->value = page->max;

      if(page->apply != NULL) page->apply(*page->value);
    }
  }

  /* the amplifier's level has no page any more, so the walk above cannot
     deliver it. clamp it the same way and push it once, or the chip would come
     up at whatever its own registers reset to while the playing screen shows
     the stored number. the clamp is to the whole 0..100 - what makes the bottom
     of the knob audible is the gain floor in app_amp.h, not a floor here. */
  if(ui_values[PARAM_AMP_VOLUME] < APP_UI_VOLUME_MIN)
    ui_values[PARAM_AMP_VOLUME] = APP_UI_VOLUME_MIN;
  if(ui_values[PARAM_AMP_VOLUME] > APP_UI_VOLUME_MAX)
    ui_values[PARAM_AMP_VOLUME] = APP_UI_VOLUME_MAX;
  app_backend_set_amp_volume(ui_values[PARAM_AMP_VOLUME]);

  /* and put the unit back into the input it was left in. the mode is the one
     setting the walk above cannot deliver: its pages are actions rather than
     values, and firing every row on the way up would walk the module through
     all of them. the two EQ pages are values and were already pushed there. */
  app_backend_set_mode(ui_values[PARAM_MODE]);

  /* then put the panel straight back out. boot is not "on" yet: the unit only
     stays up once the key has held the power latch for two seconds, and until
     that happens a tap that never latches must not flash the screen. the walk
     above has already told app_backend what the stored brightness is, and
     app_backend_backlight_off() deliberately does not forget it - that is the
     pair to the restore the latch does. */
  app_backend_backlight_off();

  /* the playing screen's own state - playing, knob on the volume - and it has
     to be set before the layer below draws its first frame from it */
  app_player_init();

  /* and bring up the playing screen, which is where the unit lives. note this
     is not ui_refresh(): the menu above is built and ready, but it is not what
     the unit shows at boot, and drawing a menu frame on the way past would only
     be painted over - at the cost of a whole panel write on every power-up. */
  ui_layer_show(UI_LAYER_PLAY);

  /* add user code begin app_ui_init 1 */

  /* add user code end app_ui_init 1 */
}

/**
  * @brief  short press: go one step in
  * @param  none
  * @retval none
  */
void app_key_short_press(void)
{
  const app_book_type *book;
  const app_page_type *page;

  /* the playing screen has it mean pause or resume; the menu keeps the meaning
     it has always had. routing is the whole of this function. */
  if(ui_layer == UI_LAYER_PLAY)
  {
    app_player_short_press();
    return;
  }

  book = &app_books[ui_book];

  switch(ui_level)
  {
    case UI_LEVEL_BOOK:
      /* entering a book normally lands on its first page, with no memory of
         where the cursor was last time. a book flagged to skip the page list
         goes straight into adjusting that page instead, so the one setting
         behind it is a press away rather than two. */
      ui_page = 0;
      page = &book->pages[0];

      /* the volume book is the module's level: ask for it now and not only at
         boot, because the phone may have moved it since. this book goes straight
         into the adjust level, where app_ui_poll() drops the read-back - so the
         answer refreshes the stored level for the next entry, and the value this
         edit opens on is the level the module last reported. */
      if(book->pages == app_volume_pages) app_bt_query_volume();

      if((book->skip_page != 0u) && (page->kind != APP_PAGE_ACTION))
      {
        ui_edit_entry = *page->value;
        ui_edit_value = ui_edit_entry;
        ui_level = UI_LEVEL_EDIT;
      }
      else
      {
        ui_level = UI_LEVEL_PAGE;
      }
      break;

    case UI_LEVEL_PAGE:
      page = &book->pages[ui_page];

      if(page->kind == APP_PAGE_ACTION)
      {
        /* a mode row is a button rather than a value: firing it is the whole
           interaction, and once it has fired the choice is made - so this
           steps back out of the book instead of into an adjust level that
           would have nothing to adjust. */
        if(page->apply != NULL) page->apply((int16_t)ui_page);
        ui_level = UI_LEVEL_BOOK;
      }
      else
      {
        /* start adjusting. the value on the way in is kept so a long press can
           put it back again. */
        ui_edit_entry = *page->value;
        ui_edit_value = ui_edit_entry;
        ui_level = UI_LEVEL_EDIT;
      }
      break;

    case UI_LEVEL_EDIT:
      /* keep the change. a number page already went out as it was turned, so
         there is nothing left to send; a named choice only reaches its backend
         now. */
      page = &book->pages[ui_page];
      if(page->kind == APP_PAGE_ENUM) ui_value_write(page, ui_edit_value);

      /* a book that skipped the page list going in has to skip it coming out
         as well, or the user would land on a level they never entered. */
      ui_level = (book->skip_page != 0u) ? UI_LEVEL_BOOK : UI_LEVEL_PAGE;
      break;

    default:
      break;
  }

  ui_refresh();
}

/**
  * @brief  long press: go one step back
  * @param  none
  * @retval none
  */
void app_key_long_press(void)
{
  const app_book_type *book;
  const app_page_type *page;

  /* the only gesture that crosses between the two screens, and it crosses in
     both directions: this is what makes them read as two sides of the unit
     rather than as a screen with a submenu hanging off it. */
  if(ui_layer == UI_LAYER_PLAY)
  {
    ui_layer_show(UI_LAYER_MENU);
    return;
  }

  /* the top of the menu. this used to be deliberately silent, on the grounds
     that there was nothing above the book list to go back to - now there is. */
  if(ui_level == UI_LEVEL_BOOK)
  {
    ui_layer_show(UI_LAYER_PLAY);
    return;
  }

  book = &app_books[ui_book];

  if(ui_level == UI_LEVEL_EDIT)
  {
    /* drop the change. a number page went out live as it was turned, so the
       entry value has to be written back; a named choice never left its
       candidate, so there is nothing to undo there. */
    page = &book->pages[ui_page];
    if(page->kind == APP_PAGE_NUM) ui_value_write(page, ui_edit_entry);

    /* back to wherever the book was entered from, which for a book that skips
       the page list is the book list itself */
    ui_level = (book->skip_page != 0u) ? UI_LEVEL_BOOK : UI_LEVEL_PAGE;
  }
  else if(ui_level == UI_LEVEL_PAGE)
  {
    ui_level = UI_LEVEL_BOOK;
  }
  else
  {
    /* the book level, which the check at the top of this function has already
       taken. nothing left reaches here. */
    return;
  }

  ui_refresh();
}

/**
  * @brief  one detent of the encoder
  * @param  delta: always +1 or -1, never a magnitude
  * @retval none
  */
void app_encoder_step(int8_t delta)
{
  int16_t idx;

  /* the playing screen decides for itself what the knob is pointing at, so all
     that is asked of it here is the turn - it reads the key state on its own
     for the held case, which is why delta is all that crosses. */
  if(ui_layer == UI_LAYER_PLAY)
  {
    app_player_encoder(delta);
    return;
  }

  if(ui_level == UI_LEVEL_BOOK)
  {
    /* books wrap: the list has no meaningful end */
    idx = (int16_t)ui_book + (int16_t)delta;
    if(idx < 0) idx = (int16_t)APP_BOOK_COUNT - 1;
    if(idx >= (int16_t)APP_BOOK_COUNT) idx = 0;
    ui_book = (uint8_t)idx;
  }
  else if(ui_level == UI_LEVEL_PAGE)
  {
    /* the pages of a book wrap for the same reason */
    idx = (int16_t)ui_page + (int16_t)delta;
    if(idx < 0) idx = (int16_t)app_books[ui_book].page_count - 1;
    if(idx >= (int16_t)app_books[ui_book].page_count) idx = 0;
    ui_page = (uint8_t)idx;
  }
  else
  {
    ui_edit_step(delta);
  }

  ui_refresh();
}

/**
  * @brief  the power is on its way down: write the settings away
  * @param  none
  * @retval none
  * @note   handed over from app_input_poll(), so it runs in the main loop and
  *         is allowed to block - and it does. a page erase stops the whole chip
  *         for tens of milliseconds while the flash is unreadable, which is
  *         exactly why it cannot be done in the interrupt that noticed the
  *         shutdown. the rail is still up for the duration: the key that
  *         triggered the shutdown is also what is holding the rail.
  */
void app_power_down(void)
{
  /* the module goes to sleep first, and on purpose: saving the parameters
     blocks for the length of a page erase, and the module should not still be
     playing into a rail that is already dropping. it is one short command on
     the polling transmitter, so the wait is a millisecond. */
  app_bt_power_down();

  app_param_save();
}

/**
  * @brief  the power latch is on: start what was deliberately held off
  * @param  none
  * @retval none
  * @note   handed over from app_input_poll(), so it runs in the main loop and
  *         is allowed to block. the bluetooth module has been in reset since
  *         power-up and is released here, which is the first moment its rail
  *         is known to be staying up. every setting the ui pushed at boot was
  *         recorded by the driver and is delivered once the module answers.
  */
void app_power_on(void)
{
  app_bt_start();
}

/* add user code begin 2 */
/* everything below is reached from the main loop rather than from the input
   layer, and none of it has a slot of its own in the work bench template - so it
   lives here, inside the block the generator leaves alone. */

/**
  * @brief  a confirmed double click
  * @param  none
  * @retval none
  * @note   a playing-screen gesture only. the menu never opens a click window,
  *         so two quick presses there arrive as two short presses and walk two
  *         levels - which is what they have always done, and is why the menu
  *         needs nothing here.
  *
  *         it belongs with the short and long press callbacks above, and lives
  *         down here because those two have a slot in the generated template and
  *         this one does not.
  */
void app_key_double_click(void)
{
  if(ui_layer == UI_LAYER_PLAY) app_player_double_click();
}

/**
  * @brief  keep the playing screen up to date
  * @param  none
  * @retval none
  * @note   both screens are painted from here. the playing screen also changes
  *         on its own - the pack is read once a second and the lyrics arrive
  *         whenever the module feels like sending them - so it runs on its own
  *         clock; the menu only changes when an event says so, and this paints
  *         the one frame its handlers asked for.
  *
  *         calling this every pass of the main loop is fine: app_player_poll()
  *         paints at most once per frame period, and the menu at most once per
  *         pass, however many detents or presses landed in between.
  */
void app_ui_poll(void)
{
  /* the module is the authority on its own volume - the phone's volume keys can
     move it, and a stored value says nothing about what it holds now. follow
     its read-back so the menu page opens on the real level instead of on
     whatever was written to flash last. skipped while the knob is turning:
     that value is a candidate the user is choosing, and it is the one that
     goes out over the bus. */
  if(ui_level != UI_LEVEL_EDIT)
  {
    int16_t v = app_bt_volume();

    if((v >= 0) && (v <= (int16_t)APP_BT_VOL_MAX) &&
       (v != ui_values[PARAM_BT_VOLUME]))
    {
      ui_values[PARAM_BT_VOLUME] = v;

      /* and if that page is the one on the glass, redraw it with the module's
         answer instead of waiting for the next key press. the volume book skips
         its page list, so nothing on the glass shows this one while it moves -
         the answer still lands in ui_values, which is what the next edit opens
         on, and that is the part that matters. */
      if((ui_layer == UI_LAYER_MENU) && (ui_level == UI_LEVEL_PAGE) &&
         (app_books[ui_book].pages[ui_page].value == &ui_values[PARAM_BT_VOLUME]))
      {
        ui_refresh();
      }
    }
  }

  /* one menu frame at most per pass, however many events landed since the
     last one. this is where the menu's painting happens now - see ui_refresh()
     for why it is not done from the handlers any more. */
  if(ui_layer == UI_LAYER_PLAY)
  {
    app_player_poll();
  }
  else if(ui_need_draw != 0u)
  {
    ui_need_draw = 0u;
    ui_draw();
  }
}

/**
  * @brief  the source the unit is actually playing
  * @param  none
  * @retval APP_BT_SOURCE_*, with the manual setting as the fallback
  * @note   this is not the same as the stored setting. the menu only holds the
  *         two sources the user can choose - bluetooth and aux - while the
  *         module switches to usb or sd by itself when something is inserted
  *         and reports that with +MODE. so the module's answer wins when it has
  *         one, and the stored setting answers before the first reply.
  */
int16_t app_ui_mode_get(void)
{
  switch(app_bt_source())
  {
    case APP_BT_SOURCE_BT:  return (int16_t)APP_BT_SOURCE_BT;
    case APP_BT_SOURCE_AUX: return (int16_t)APP_BT_SOURCE_AUX;
    case APP_BT_SOURCE_USB: return (int16_t)APP_BT_SOURCE_USB;
    case APP_BT_SOURCE_SD:  return (int16_t)APP_BT_SOURCE_SD;
    default: break;
  }

  return (ui_values[PARAM_MODE] != 0) ? (int16_t)APP_BT_SOURCE_AUX
                                     : (int16_t)APP_BT_SOURCE_BT;
}

/**
  * @brief  the label of the source in force
  * @param  none
  * @retval a utf-8 label, never NULL
  * @note   four possible answers, because the module can be in a mode the menu
  *         cannot ask for. the manual table only names the two that are
  *         selectable; usb and tf card are words for this function.
  */
const char *app_ui_text_mode(void)
{
  switch(app_bt_source())
  {
    case APP_BT_SOURCE_USB: return "USB";
    case APP_BT_SOURCE_SD:  return "TF\xe5\x8d\xa1";
    case APP_BT_SOURCE_BT:  return app_mode_pages[0].name;
    case APP_BT_SOURCE_AUX: return app_mode_pages[1].name;
    default: break;
  }

  return app_mode_pages[(ui_values[PARAM_MODE] != 0) ? 1 : 0].name;
}

/**
  * @brief  the bluetooth EQ name in force
  * @param  none
  * @retval a utf-8 label, never NULL
  * @note   the module's own +EQ value wins when it has reported one; before the
  *         first answer the stored setting is the best answer there is. this
  *         is what the playing screen shows in place of the old mix label.
  */
const char *app_ui_text_bt_eq(void)
{
  uint8_t eq;

  eq = app_bt_eq_get();
  if(eq == APP_BT_EQ_UNKNOWN) eq = (uint8_t)ui_values[PARAM_BT_EQ];

  if(eq >= (uint8_t)APP_BT_EQ_COUNT) eq = 0u;

  return app_bt_eq_names[eq];
}

/**
  * @brief  the amplifier EQ name in force
  * @param  none
  * @retval a utf-8 label, never NULL
  * @note   the stored preset, which is also what app_amp.c was last asked for.
  *         the amplifier has no preset read-back, so this is the setting rather
  *         than the chip's answer - unlike the bluetooth side above.
  */
const char *app_ui_text_amp_eq(void)
{
  int16_t mix = ui_values[PARAM_MIX];

  if(mix < 0) mix = 0;
  if(mix > 4) mix = 0;

  return app_amp_eq_names[mix];
}

/**
  * @brief  the amplifier volume
  * @param  none
  * @retval APP_UI_VOLUME_MIN..APP_UI_VOLUME_MAX
  * @note   the amplifier's gain, which is the number the playing screen's knob
  *         drives and shows. it is deliberately not in the volume book any
  *         more - the menu's volume is the module's output level - so this and
  *         app_ui_volume_set() are the only way to move it.
  */
int16_t app_ui_volume_get(void)
{
  return ui_values[PARAM_AMP_VOLUME];
}

/**
  * @brief  set the amplifier volume
  * @param  v: APP_UI_VOLUME_MIN..APP_UI_VOLUME_MAX, clamped
  * @retval none
  * @note   this used to go through a page row; with the row gone from the book
  *         it goes to the backend directly, keeping the row's write-on-change
  *         rule so a detent at the end of the range does not poke i2c for
  *         nothing. the value is still the stored setting it always was.
  */
void app_ui_volume_set(int16_t v)
{
  if(v < APP_UI_VOLUME_MIN) v = APP_UI_VOLUME_MIN;
  if(v > APP_UI_VOLUME_MAX) v = APP_UI_VOLUME_MAX;

  if(v == ui_values[PARAM_AMP_VOLUME]) return;

  ui_values[PARAM_AMP_VOLUME] = v;
  app_backend_set_amp_volume(v);
}

/* add user code end 2 */
