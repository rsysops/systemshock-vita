/*

Copyright (C) 2015-2018 Night Dive Studios, LLC.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.

*/
/*
 * $Source: r:/prj/cit/src/RCS/wrapper.c $
 * $Revision: 1.146 $
 * $Author: dc $
 * $Date: 1994/11/28 06:40:50 $
 */

#include <limits.h>
#include <strings.h>
#include <unistd.h>

#include <psp2/shellutil.h>

#include "newmfd.h"
#include "wrapper.h"
#include "tools.h"
#include "invent.h"
#include "invpages.h"
#include "gamescr.h"
#include "mainloop.h"
#include "hkeyfunc.h"
#include "gamewrap.h"
#include "colors.h"
#include "cybstrng.h"
#include "fullscrn.h"
#include "game_screen.h"
#include "render.h"
#include "gametime.h"
#include "musicai.h"
#include "input.h"
#include "gamestrn.h"
#include "mfdext.h"
#include "miscqvar.h"
#include "cit2d.h"
#include "rendtool.h"
#include "sideicon.h"
#include "sndcall.h"
#include "sfxlist.h"
#include "criterr.h"
#include "gr2ss.h"
#include "player.h"
#include "popups.h"
#include "olhext.h"
#include "Xmi.h"
#include "Prefs.h"
#include "Shock.h"



#include "audiolog.h"
#include "resimage.h"
#include "sliderbar.h"

#include "mfdart.h" // for the slider bar

#include "MacTune.h"

#define LOAD_BUTTON          0
#define SAVE_BUTTON          1
#define AUDIO_BUTTON         2
#define INPUT_BUTTON         3
#define OPTIONS_BUTTON       4
#define PROFILER_BUTTON      5 // the profile build's
#define QUIT_BUTTON          7

#define MOUSE_DOWN (MOUSE_LDOWN | MOUSE_RDOWN | UI_MOUSE_LDOUBLE)
#define MOUSE_UP   (MOUSE_LUP | MOUSE_RUP)
#define MOUSE_LEFT (MOUSE_LDOWN | UI_MOUSE_LDOUBLE)
#define MOUSE_WHEEL (MOUSE_WHEELUP | MOUSE_WHEELDN)

#define STATUS_X      4
#define STATUS_Y      1
#define STATUS_HEIGHT 20
#define STATUS_WIDTH  312

#include "sdl_events.h"

LGCursor option_cursor;
grs_bitmap option_cursor_bmap;

extern LGRegion *inventory_region;
int wrap_id = -1, wrapper_wid, wrap_key_id;
uchar clear_panel = TRUE, wrapper_panel_on = FALSE;
grs_font *opt_font;
uchar olh_temp;
static bool digi_gain = true; // enable sfx volume slider
static uchar cursor_loaded = FALSE;

errtype music_slots();
errtype wrapper_do_save();
errtype wrapper_panel_close(uchar clear_message);
errtype do_savegame_guts(uchar slot);
void quit_verify_pushbutton_handler(uchar butid);
uchar quit_verify_slorker(uchar butid);
void save_verify_pushbutton_handler(uchar butid);
uchar save_verify_slorker(uchar butid);
void free_options_cursor(void);

void input_screen_init(void);
void sound_screen_init(void);

uint multi_get_curval(uchar type, void *p);
void multi_set_curval(uchar type, void *p, uint val, void *deal);

extern LGCursor slider_cursor;
extern grs_bitmap slider_cursor_bmap;
extern char which_lang;

void options_screen_init(void);
#ifdef VITA_PROFILE
void profiler_screen_init(void);
#endif
void wrapper_init(void);
void load_screen_init(void);
void save_screen_init(void);

// screen Back (circle) goes back to; NULL on the top-level screen, where it closes the panel
static void (*wrapper_return_screen)(void) = NULL;

// Keyboard / D-pad navigation: one focused widget per screen, moved with the arrow keys or by
// hovering it with the cursor; Enter activates it, Home goes back, PgUp/PgDn switch page.
enum {
    PAGE_SAVE,
    PAGE_LOAD,
    PAGE_AUDIO,
    PAGE_INPUT,
    PAGE_OPTIONS,
#ifdef VITA_PROFILE
    PAGE_PROFILER, // the profile build's
#endif
    NUM_PAGES
};

#define PAGE_NONE -1           // main list: PgUp/PgDn do nothing there
#define OPANEL_SLIDER_STEP 5   // pixels a grabbed bar moves per Left/Right press (same as the mouse wheel), but see SLIDERBAR_FINE_MAX
#define OPANEL_ALIGN_SLACK 8   // alignment tolerance, in doubled-centre units (4 px): bars sit lower in their slot than buttons
#define FOCUS_BUTTON_COLOR (BUTTON_COLOR - 2) // focused widget: lighter green
// current choice (e.g. the resolution in use): gold matching the button green's brightness,
// text/border (171,151,0) vs green (95,167,43), fill (59,39,0) vs green's (23,59,27)
#define CURRENT_CHOICE_COLOR (GREEN_YELLOW_BASE + 4)
#define CURRENT_CHOICE_SHADOW 6
#define GRABBED_BAR_COLOR GREEN_YELLOW_BASE   // bar grabbed with Enter: Left/Right move it

static void (*opanel_screen)(void) = NULL; // init function of the current screen, NULL for the verify screen
static int opanel_page = PAGE_NONE;        // top-level page the current screen belongs to
static uchar opanel_entry_button = 0;      // parent's button that opened this screen, focused again on Back
static int opanel_focus = -1;              // focused button, -1 = not chosen yet
static int opanel_prev_focus = -1;         // focus before the last clear_obuttons(), kept on a same-screen re-init
static uchar (*opanel_verify_no)(uchar) = NULL; // a confirmation's "No", which Back also answers
static int opanel_queued_focus = -1;       // focus the next screen should start on
static uchar opanel_slider_editing = FALSE; // focused bar grabbed with Enter: Left/Right move it
static int opanel_save_armed_line = -1;    // save slot whose name keyboard was opened by Enter; next Enter saves
static uchar opanel_save_keyboard_up = FALSE; // a save slot's keyboard opened, not yet seen closed (wrapper_keyboard_check)
static uchar opanel_tip_on = FALSE;        // SELECT (F3) turned settings' descriptions on (opanel_draw_hints)
static uchar opanel_tip_drawn = FALSE;     // and one is on the screen, over the view

static uchar opanel_screen_begin(void (*self)(void), void (*parent)(void), int page, uchar entry_button);
static void opanel_go_back(void);
static void opanel_draw_hints(void);
void opanel_redraw(uchar back);
uchar textlist_handler(uiEvent *ev, uchar butid);

void draw_button(uchar butid);

#define SLOTNAME_HEIGHT 6
#define PANEL_MARGIN_Y 3
#define WRAPPER_PANEL_HEIGHT (INVENTORY_PANEL_HEIGHT - 2 * PANEL_MARGIN_Y)

#define OPTIONS_FONT RES_tinyTechFont

char savegame_verify;
char comments[NUM_SAVE_SLOTS + 1][SAVE_COMMENT_LEN];
uchar pause_game_func(ushort keycode, uint32_t context, intptr_t data);
uchar really_quit_key_func(ushort keycode, uint32_t context, intptr_t data);


char save_game_name[] = "savgam00.dat";

extern grs_canvas *pinv_canvas;
extern grs_canvas inv_norm_canvas;
extern grs_canvas inv_fullscrn_canvas;
extern grs_canvas inv_view360_canvas;

#define FULL_BACK_X (GAME_MESSAGE_X - INVENTORY_PANEL_X)
#define FULL_BACK_Y (GAME_MESSAGE_Y - INVENTORY_PANEL_Y)

#define BUTTON_COLOR GREEN_BASE + 2
#define BUTTON_SHADOW 7

// SLIDER WIDGETS:
// structure for slider widget.  The slider has a pointer to a uchar,
// ushort, or uint, which it sets to a value in the range [0,maxval].
// It recalculates this value based on interpolation from the actual
// size of the slider.  The function dealfunc (if not NULL) is called
// when the value changes, and is passed the new value.  The value is
// updated continuously if smooth==TRUE; otherwise it is updated upon
// mouse-up.
// The pixel and the value are converted by sliderbar.h: to the nearest
// both ways, and the default's mark (baseval) gives the default (defval)
// exactly, even where it falls between two pixels.
//
typedef struct {
    uchar color;
    uchar bvalcol;
    uchar sliderpos;
    uchar active;
    uchar dragging; // press started on this slider; only then does it follow the pointer
    Ref descrip;
    uint maxval;
    uchar baseval; // the default's mark, a pixel
    uint defval;   // the default, a value
    uchar type;
    uchar smooth;
    void *curval;
    void *dealfunc;
} opt_slider_state;

// PUSHBUTTON WIDGETS:
// the simplest widgets.  Calls pushfunc, passing in its own button ID,
// upon mouse left-click upon it, or on a keyboard event corresponding
// to keyeq.
//
typedef struct {
    uchar keyeq;
    Ref descrip;
    uchar fcolor;
    uchar shadow;
    void (*pushfunc)(uchar butid);
} opt_pushbutton_state;

// MULTI_STATE WIDGETS:
// these are much like pushbuttons, but also have a pointer to a uchar,
// ushort, or uint, which takes on a value in the range [0,num_opts-1].
// The button is labelled both with its description string (descrip) and
// with a string offset from optbase by an amount equal to the current
// value of its associated variable.  Whenever its value changes, it calls
// dealfunc, and message-lines a string offset from feedbackbase by an
// amount equal to its current value.
//
typedef struct {
    uchar keyeq;
    uchar type;
    uchar num_opts;
    Ref optbase;
    Ref descrip;
    Ref feedbackbase;
    void *curval;
    void *dealfunc;
} opt_multi_state;

// TEXT WIDGET
// nothing but a piece of text, folks.  No handler, simple draw func.
//
typedef struct {
    Ref descrip;
    uchar color;
} opt_text_state;

// TEXTLIST WIDGET
// used for editing and selecting (and responding to the editing and
// selecting of) a list of text strings.  You provide a block of text,
// which is assumed to be a 2-D array of chars (you inform the widget
// of the dimension of the subarrays).  The widget may either be edit-
// allowing or not.  If not, then it calls its dealfunc whenever a
// text string is selected (by mouse-clicking on it or by using the
// keyboard to move the highlight to it and hitting ENTER).  If the
// strings are editable, it calls its dealfunc only when you are done
// selecting and editing one.  A mask may be provided of what entries
// on the list are valid candidates for selection, and a string resource
// is given to display in the place of uninitialized selections.  Different
// colors are provided for selectable text, currently selected text,
// and non-selectable text.  Note that the user is responsible for
// providing space for one more line of text than the widget uses, for
// the purposes of saving string information.
//
typedef struct {
    char *text;
    uchar numblocks;
    uchar blocksiz;

    char currstring;
    char index;
    uchar modified;

    uchar editable;
    ushort editmask;
    ushort selectmask;
    ushort initmask;
    Ref invalidstr;

    Ref selectprompt;

    uchar validcol;
    uchar selectcol;
    uchar invalidcol;

    void (*dealfunc)(uchar butid, uchar index);
} opt_textlist_state;

// SLORKER WIDGET
// used to implement default actions in the keyboard interface to options
// screens, slorker widgets respond to no mouse events, but will respond
// to any keyboard events which actually reach them by calling their function
// with their button id as an argument.  Thus, any keypress which is not
// handled by another gadget is taken by the slorker.
//
typedef uchar (*slorker)(uchar butid);

typedef struct {
    LGRect rect;
    union {
        opt_slider_state     slider_st;
        opt_pushbutton_state pushbutton_st;
        opt_text_state       text_st;
        opt_multi_state      multi_st;
        opt_textlist_state   textlist_st;
        slorker              sl;
    } user;
    ulong evmask;
    void (*drawfunc)(uchar butid);
    uchar (*handler)(uiEvent *ev, uchar butid);
} opt_button;

void verify_screen_init(void (*verify)(uchar butid), slorker slork);
// void verify_screen_init(void (*verify)(uchar butid), void (*slork)(uchar butid));

#define OPT_SLIDER_BAR REF_IMG_BeamSetting

#define MAX_OPTION_BUTTONS 12
#define BR(i) (OButtons[i].rect)

extern grs_canvas _offscreen_mfd;
opt_button *OButtons;
uchar fv;

#define OPTIONS_COLOR RED_BROWN_BASE + 4

// Every options screen places its widgets in one 3x3 grid of slots snapped to the panel
// background (REF_IMG_bmBlankInventoryPanel), whose 1-px grid lines are every 8 px at
// x = 8k, y = 1 + 8k (18 x 6 cells). A slot is 6 x 2 cells; widgets sit 1 px inside its grid
// lines, so the line shows between neighbours. Slot n is column n % 3, row n / 3; screens
// with two rows of widgets use the top two rows.
#define OPANEL_GRID_CELL 8
#define OPANEL_GRID_Y0 1
#define OPANEL_SLOT_W (6 * OPANEL_GRID_CELL)
#define OPANEL_SLOT_H (2 * OPANEL_GRID_CELL)

// override get_temp_string() to support hard-coded custom strings without
// providing an actual resource file

// In English, French and German (which_lang), in the fonts' CP437: \x82 is e acute, \x8a e grave.
// Arrays rather than literals, since pushbutton_draw_func() wraps its label in place.
static struct {
    int num;
    char text[3][32];
} custom_strings[] = {
    {REF_STR_GyroAiming, {"Gyro Aiming", "Vis\x82" "e gyro", "Gyro-Zielen"}},
    {REF_STR_GyroOn, {"Enabled", "Activ\x82" "e", "An"}},
    {REF_STR_GyroOff, {"Disabled", "D\x82sactiv\x82" "e", "Aus"}},
    {REF_STR_ControllerLookSpeed, {"Look Speed", "Vitesse vue", "Blicktempo"}},
    {REF_STR_GyroLookSpeed, {"Gyro Speed", "Vitesse gyro", "Gyro-Tempo"}},
    {REF_STR_Cursor, {"Menu Curs.", "Curs. menu", "Men\x81zeiger"}},
    // the game's Popup Cursor, too wide in English and German (French has "Curseur")
    {REF_STR_OptionsText + 0, {"Popup Curs.", "", "Popup-Info"}},
    // the message line of the confirmation before loading a save
    {REF_STR_LoadConfirm, {"Load this save?", "Charger cette sauvegarde ?", "Diesen Spielstand laden?"}},
    // and before quitting: an empty text is the game's own (in English, "Do you really want to exit?")
    {REF_STR_QuitConfirm, {"", "Quitter la partie ?", "Spiel beenden?"}},
    // a button's label fits 42 px of the small font (tinyTech, about 10 letters), measured
    // with the font: it isn't wrapped, and a wider one reaches the button's border
    {REF_STR_AutoplayLogs, {"Log Auto", "Lect. journ.", "Auto-Logs"}},
    {REF_STR_SaveTemplate, {"Save Templ.", "Mod\x8a" "le Sauv", "Sp.-Vorlage"}},
    {REF_STR_Profiler, {"Profiler", "Profileur", "Profiler"}},
    {REF_STR_Profile, {"Profile", "Profil", "Profil"}},
    {REF_STR_ProfileTimings, {"Timings", "Temps", "Zeiten"}},
    {REF_STR_ProfileChecks, {"Checks", "Contr\x93les", "Pr\x81" "fungen"}},
    {REF_STR_Variants, {"Variants", "Variantes", "Varianten"}},
    {REF_STR_VariantsOne, {"1 only", "1 seule", "Nur 1"}},
    {REF_STR_VariantsAlternate, {"Alternate", "Altern\x82" "es", "Wechsel"}},

    {REF_STR_Help, {"Help", "Aide", "Hilfe"}},
    {REF_STR_Info, {"Info", "Infos", "Info"}},
    // the game's Off/On, which its French data leaves in English
    {REF_STR_OffonText, {"", "Non", ""}},
    {REF_STR_OffonText + 1, {"", "Oui", ""}},
};

static char *_get_temp_string(int num) {
    int i;

    for (i = 0; i < sizeof(custom_strings) / sizeof(custom_strings[0]); i++) {
        if (custom_strings[i].num == num) {
            char *text = custom_strings[i].text[(which_lang >= 0 && which_lang < 3) ? which_lang : 0];
            if (text[0] != '\0')
                return text;
            break;
        }
    }

    return get_temp_string(num);
}

#define get_temp_string _get_temp_string

//#ifdef NOT_YET //

// colour a widget is drawn in: lighter when it has the keyboard / D-pad focus
static uchar opanel_widget_color(uchar butid, uchar normal) {
    return (butid == opanel_focus) ? FOCUS_BUTTON_COLOR : normal;
}

void draw_button(uchar butid) {
    if (OButtons[butid].drawfunc) {
        uchar old_over;
        old_over = gr2ss_override;
        gr2ss_override = OVERRIDE_ALL;
        uiHideMouse(NULL);
        gr_push_canvas(&inv_norm_canvas);
        gr_set_font(opt_font);
        OButtons[butid].drawfunc(butid);
        gr_pop_canvas();
        uiShowMouse(NULL);
    }
}

void wrapper_draw_background(short ulx, short uly, short lrx, short lry) {
    short cx1, cx2, cy1, cy2;
    extern grs_bitmap inv_backgnd;
    short a1, a2, a3, a4;

    uchar old_over;
    old_over = gr2ss_override;
    gr2ss_override = OVERRIDE_ALL;
    // draw background behind the slider.
    STORE_CLIP(cx1, cy1, cx2, cy2);
    ss_safe_set_cliprect(ulx, uly, lrx, lry);
    if (full_game_3d) {
        //      gr_bitmap(&inv_view360_canvas.bm,FULL_BACK_X,FULL_BACK_Y);
        gr_get_cliprect(&a1, &a2, &a3, &a4);
        ss_noscale_bitmap(&inv_view360_canvas.bm, FULL_BACK_X, FULL_BACK_Y);
    } else
        ss_bitmap(&inv_backgnd, 0, 0);
    RESTORE_CLIP(cx1, cy1, cx2, cy2);
    gr2ss_override = old_over;
}

void slider_draw_func(uchar butid) {
    opt_slider_state *st = &(OButtons[butid].user.slider_st);
    short w, h, sw;
    char *title;
    uchar col;

    uchar old_over;
    old_over = gr2ss_override;
    gr2ss_override = OVERRIDE_ALL;

    if (butid == opanel_focus && opanel_slider_editing)
        col = GRABBED_BAR_COLOR;
    else
        col = opanel_widget_color(butid, st->color);

    sw = res_bm_width(OPT_SLIDER_BAR);
    gr_set_fcolor(col);
    title = get_temp_string(st->descrip);
    gr_string_size(title, &w, &h);

    // draw background behind the slider
    wrapper_draw_background(BR(butid).ul.x - sw / 2, BR(butid).ul.y - h, BR(butid).lr.x + sw / 2, BR(butid).lr.y);
    draw_shadowed_string(title, BR(butid).ul.x, BR(butid).ul.y - h, full_game_3d);

    // The default's mark, on the middle pixel of the handle drawn for that
    // value: worked out on the screen, where the handle is scaled, since its
    // middle falls between two of the panel's units.
    gr_set_fcolor(st->bvalcol);
    {
        short left = BR(butid).ul.x + st->baseval + 1 - sw / 2;
        if (perform_svga_conversion(OVERRIDE_SCALE))
            gr_vline(SCONV_X(left) + (SCONV_X(sw) - 1) / 2, SCONV_Y(BR(butid).ul.y), SCONV_Y(BR(butid).lr.y - 1));
        else
            gr_vline(left + (sw - 1) / 2, BR(butid).ul.y, BR(butid).lr.y - 1);
    }

    gr_set_fcolor(col);
    ss_box(BR(butid).ul.x, BR(butid).ul.y, BR(butid).lr.x, BR(butid).lr.y);

    if (!(st->active))
        draw_raw_resource_bm(OPT_SLIDER_BAR, BR(butid).ul.x + st->sliderpos + 1 - sw / 2, BR(butid).ul.y);

    gr2ss_override = old_over;
}

void slider_deal(uchar butid, uchar deal) {
    opt_slider_state *st = &(OButtons[butid].user.slider_st);
    uint val;

    deal = deal || st->smooth;

    val = sliderbar_val(st->sliderpos, st->maxval, BR(butid).lr.x - BR(butid).ul.x - 3, st->baseval, st->defval);

    multi_set_curval(st->type, st->curval, val, deal ? st->dealfunc : NULL);
}

//
// every time you find yourself,
// you lose a little bit of me, from within
//

uchar slider_handler(uiEvent *ev, uchar butid) {
    opt_slider_state *st = &(OButtons[butid].user.slider_st);

    switch (ev->type) {
    case UI_EVENT_MOUSE_MOVE:
        // ignore drags that began elsewhere, e.g. the rest of a tap on the menu button
        // that was just replaced by this slider
        if (st->dragging && ev->mouse_data.buttons) {
            st->sliderpos = ev->pos.x - BR(butid).ul.x;
            slider_deal(butid, TRUE);
            draw_button(butid);
        }
        break;
    case UI_EVENT_MOUSE:
        if (ev->mouse_data.action & MOUSE_WHEELUP) {
            st->sliderpos = st->sliderpos <= 5 ? 0 : st->sliderpos - 5;
        } else if (ev->mouse_data.action & MOUSE_WHEELDN) {
            uchar max = BR(butid).lr.x - BR(butid).ul.x - 3;
            st->sliderpos = lg_min(st->sliderpos + 5, max);
        } else if (ev->subtype & MOUSE_DOWN) {
            st->dragging = TRUE;
            st->sliderpos = ev->pos.x - BR(butid).ul.x;
        } else if ((ev->subtype & MOUSE_UP) && st->dragging) {
            st->dragging = FALSE;
            st->sliderpos = ev->pos.x - BR(butid).ul.x;
        } else {
            return FALSE;
        }
        slider_deal(butid, TRUE);
        draw_button(butid);
        return TRUE;
    default:
        break;
    }
    return FALSE;
}

// defval: the setting's default, whose mark the bar shows
void slider_init(uchar butid, Ref descrip, uchar type, uchar smooth, void *var, uint maxval, uint defval,
                 void *dealfunc, LGRect *r) {
    opt_slider_state *st = &OButtons[butid].user.slider_st;
    uint span = r->lr.x - r->ul.x - 3;
    uint val, base;

    if (maxval)
    {
        val = sliderbar_pos(multi_get_curval(type, var), maxval, span);
        base = sliderbar_pos(defval, maxval, span);
    }
    else
    {
        // just put it in the middle
        val = base = span / 2;
    }

    st->color = BUTTON_COLOR;
    st->bvalcol = GREEN_YELLOW_BASE + 1;
    st->sliderpos = val;
    st->baseval = base;
    st->defval = defval;
    st->maxval = maxval;
    st->active = FALSE;
    st->dragging = FALSE;
    st->descrip = descrip;
    st->type = type;
    // note that in these settings, we don't care what size of
    // variable we're dealing with, 'cause we secretly know that
    // all pointers are represented the same and we don't
    // have to actually dereference these.
    st->dealfunc = dealfunc;
    st->curval = var;
    st->smooth = smooth;

    OButtons[butid].evmask = UI_EVENT_MOUSE | UI_EVENT_MOUSE_MOVE;
    OButtons[butid].drawfunc = slider_draw_func;
    OButtons[butid].handler = slider_handler;
    OButtons[butid].rect = *r;
}

void pushbutton_draw_func(uchar butid) {
    char *btext;
    short w, h;
    opt_pushbutton_state *st = &OButtons[butid].user.pushbutton_st;

    w = BR(butid).lr.x - BR(butid).ul.x;
    h = BR(butid).lr.y - BR(butid).ul.y;

    btext = get_temp_string(st->descrip);
    gr_string_wrap(btext, BR(butid).lr.x - BR(butid).ul.x - 3);
    text_button(btext, BR(butid).ul.x, BR(butid).ul.y, opanel_widget_color(butid, st->fcolor), st->shadow, -w, -h);
    gr_font_string_unwrap(btext);
}

uchar pushbutton_handler(uiEvent *ev, uchar butid) {
    if (((ev->type == UI_EVENT_MOUSE) && (ev->subtype & MOUSE_DOWN)) ||
        ((ev->type == UI_EVENT_KBD_COOKED) &&
         ((ev->cooked_key_data.code & 0xFF) == OButtons[butid].user.pushbutton_st.keyeq))) {
        OButtons[butid].user.pushbutton_st.pushfunc(butid);
        return TRUE;
    }
    return FALSE;
}

void pushbutton_init(uchar butid, uchar keyeq, Ref descrip, void (*pushfunc)(uchar butid), LGRect *r) {
    opt_pushbutton_state *st = &OButtons[butid].user.pushbutton_st;

    OButtons[butid].rect = *r;
    OButtons[butid].evmask = UI_EVENT_MOUSE | UI_EVENT_KBD_COOKED;
    OButtons[butid].drawfunc = pushbutton_draw_func;
    OButtons[butid].handler = pushbutton_handler;
    st->fcolor = BUTTON_COLOR;
    st->shadow = BUTTON_SHADOW;
    st->keyeq = keyeq;
    st->descrip = descrip;
    st->pushfunc = pushfunc;
}

void dim_pushbutton(uchar butid) {
    opt_pushbutton_state *st = &OButtons[butid].user.pushbutton_st;
    OButtons[butid].evmask = 0;
    st->fcolor += 4;
    st->shadow -= 3;
}

void bright_pushbutton(uchar butid) {
    opt_pushbutton_state *st = &OButtons[butid].user.pushbutton_st;
    OButtons[butid].evmask = 0;
    st->fcolor = CURRENT_CHOICE_COLOR;
    st->shadow = CURRENT_CHOICE_SHADOW;
}

// text widget
void text_draw_func(uchar butid) {
    opt_text_state *st = &OButtons[butid].user.text_st;
    char *s = get_temp_string(st->descrip);

    gr_string_wrap(s, BR(butid).lr.x - BR(butid).ul.x);
    gr_set_fcolor(st->color);
    draw_shadowed_string(s, BR(butid).ul.x, BR(butid).ul.y, full_game_3d);
    gr_font_string_unwrap(s);
}

void textwidget_init(uchar butid, uchar color, Ref descrip, LGRect *r) {
    opt_text_state *st = &OButtons[butid].user.text_st;

    OButtons[butid].rect = *r;
    st->descrip = descrip;
    st->color = color;
    OButtons[butid].drawfunc = text_draw_func;
    OButtons[butid].handler = NULL;
    OButtons[butid].evmask = 0;
}

// a keywidget is just like a pushbutton, but invisible.
//
void keywidget_init(uchar butid, uchar keyeq, void (*pushfunc)(uchar butid)) {
    opt_pushbutton_state *st = &OButtons[butid].user.pushbutton_st;

    OButtons[butid].evmask = UI_EVENT_KBD_COOKED;
    OButtons[butid].drawfunc = NULL;
    OButtons[butid].handler = pushbutton_handler;
    st->keyeq = keyeq;
    st->pushfunc = pushfunc;
}

// gets the current "value" of a multi-option widget, whatever size
// thing that may be.
uint multi_get_curval(uchar type, void *p) {
    uint val = 0;

    switch (type) {
    case sizeof(uchar):
        val = *((uchar *)p);
        break;
    case sizeof(ushort):
        val = *((ushort *)p);
        break;
    case sizeof(uint):
        val = *((uint *)p);
        break;
    }
    return val;
}

// sets the current value pointed to by a multi-option widget.
void multi_set_curval(uchar type, void *p, uint val, void *deal) {
    switch (type) {
    case sizeof(uchar):
        *((uchar *)p) = (uchar)val;
        if (deal)
            ((void (*)(uchar))deal)((uchar)val);
        break;
    case sizeof(ushort):
        *((ushort *)p) = (ushort)val;
        if (deal)
            ((void (*)(ushort))deal)((ushort)val);
        break;
    case sizeof(uint):
        *((uint *)p) = (uint)val;
        if (deal)
            ((void (*)(uint))deal)((uint)val);
        break;
    }
}

void multi_draw_func(uchar butid) {
    char *btext;
    short w, h, x, y;
    uint val = 0;
    opt_multi_state *st = &OButtons[butid].user.multi_st;
    uchar col = opanel_widget_color(butid, BUTTON_COLOR);

    gr_set_fcolor(col);
    ss_rect(BR(butid).ul.x, BR(butid).ul.y, BR(butid).lr.x, BR(butid).lr.y);
    gr_set_fcolor(col + BUTTON_SHADOW);
    ss_rect(BR(butid).ul.x + 1, BR(butid).ul.y + 1, BR(butid).lr.x - 1, BR(butid).lr.y - 1);
    gr_set_fcolor(col);
    x = (BR(butid).lr.x + BR(butid).ul.x) / 2;
    y = (BR(butid).lr.y + BR(butid).ul.y) / 2;
    btext = get_temp_string(st->descrip);
    gr_string_size(btext, &w, &h);
    ss_string(btext, x - w / 2, y - h);
    val = multi_get_curval(st->type, st->curval);
    btext = get_temp_string(st->optbase + val);
    gr_string_size(btext, &w, &h);
    ss_string(btext, x - w / 2, y);
}

// advance a multi-choice option by delta (num_opts - 1 goes back one)
static void multi_cycle(uchar butid, uint delta) {
    opt_multi_state *st = &OButtons[butid].user.multi_st;
    uint val;

    val = multi_get_curval(st->type, st->curval);
    val = (val + delta) % (st->num_opts);
    multi_set_curval(st->type, st->curval, val, st->dealfunc);
    draw_button(butid);
    if (st->feedbackbase) {
        string_message_info(st->feedbackbase + val);
    }
}

uchar multi_handler(uiEvent *ev, uchar butid) {
    uint delta = 0;
    opt_multi_state *st = &OButtons[butid].user.multi_st;

    if (ev->type == UI_EVENT_MOUSE) {
        if (ev->subtype & MOUSE_LEFT)
            delta = 1;
        else if (ev->subtype & MOUSE_RDOWN)
            delta = st->num_opts - 1;
    } else if (ev->type == UI_EVENT_KBD_COOKED) {
	short code = ev->cooked_key_data.code;
        if (tolower(code & 0xFF) == st->keyeq) {
            if (isupper(code & 0xFF))
                delta = st->num_opts - 1;
            else
                delta = 1;
        }
    }

    if (delta) {
        multi_cycle(butid, delta);
        return TRUE;
    }
    return FALSE;
}

void multi_init(uchar butid, uchar key, Ref descrip, Ref optbase, Ref feedbase, uchar type, void *var, uchar num_opts,
                void *dealfunc, LGRect *r) {
    opt_multi_state *st = &OButtons[butid].user.multi_st;

    OButtons[butid].rect = *r;
    OButtons[butid].drawfunc = multi_draw_func;
    OButtons[butid].handler = multi_handler;
    OButtons[butid].evmask = UI_EVENT_MOUSE | UI_EVENT_KBD_COOKED;
    st->descrip = descrip;
    st->optbase = optbase;
    st->feedbackbase = feedbase;
    st->type = type;
    st->keyeq = key;
    st->num_opts = num_opts;
    // note that in these settings, we don't care what size of
    // variable we're dealing with, 'cause we secretly know that
    // all pointers are represented the same and we don't
    // have to actually dereference these.
    st->dealfunc = dealfunc;
    st->curval = var;
}

#pragma disable_message(202)
uchar keyslork_handler(uiEvent *ev, uchar butid) {
    slorker *slork = &OButtons[butid].user.sl;

    return ((*slork)(butid));
}
#pragma enable_message(202)

void slork_init(uchar butid, slorker slork) {
    LG_memset(&OButtons[butid].rect, 0, sizeof(LGRect));
    OButtons[butid].user.sl = slork;
    OButtons[butid].evmask = UI_EVENT_KBD_COOKED;
    OButtons[butid].drawfunc = NULL;
    OButtons[butid].handler = keyslork_handler;
}

char *textlist_string(opt_textlist_state *st, int ind) { return (st->text + ind * (st->blocksiz)); }

// A save's name, offered when saving: "Save N (Medical)", N one more than
// the highest such number among the slots' names, in any of the languages
// (and the "Save #N" of the first builds). In plain ASCII: the keyboard
// gives the game nothing else. Cyberspace, where nothing is saved, has no
// floor name.
static const char *const save_word[3] = {"Save", "Sauvegarde", "Spielstand"};
static const char *const floor_names[3][14] = {
    {"Reactor", "Medical", "Research", "Maintenance", "Storage", "Flight", "Executive", "Engineering", "Security",
     "Bridge", NULL, "Delta Grove", "Alpha Grove", "Beta Grove"},
    {"Reacteur", "Medical", "Recherche", "Maintenance", "Stockage", "Hangar", "Direction", "Ingenierie", "Securite",
     "Passerelle", NULL, "Serre Delta", "Serre Alpha", "Serre Beta"},
    {"Reaktor", "Medizin", "Forschung", "Wartung", "Lager", "Flugdeck", "Verwaltung", "Technik", "Sicherheit",
     "Bruecke", NULL, "Garten Delta", "Garten Alpha", "Garten Beta"},
};

static void save_name_template(char *buf, size_t size) {
    extern uchar valid_save;
    int lang = (which_lang >= 0 && which_lang < 3) ? which_lang : 0;
    int i, top = 0;
    const char *floor = NULL;

    for (i = 0; i < NUM_SAVE_SLOTS * 3; i++) {
        const char *name = comments[i / 3], *word = save_word[i % 3];
        size_t len = strlen(word);

        // (in any case: the keyboard's capitals reach a slot's name in lower
        // case, with a shift flag the name doesn't keep; see sdl_events.c)
        if (!(valid_save & (1 << (i / 3))) || strncasecmp(name, word, len) != 0 || name[len] != ' ')
            continue;
        name += len + 1 + (name[len + 1] == '#');
        if (isdigit((unsigned char)name[0]) && atoi(name) > top)
            top = atoi(name);
    }
    if (player_struct.level >= 0 && player_struct.level < 14)
        floor = floor_names[lang][player_struct.level];
    if (floor != NULL)
        snprintf(buf, size, "%s %d (%s)", save_word[lang], top + 1, floor);
    else
        snprintf(buf, size, "%s %d", save_word[lang], top + 1);
}

// The keyboard for a save slot's name: it opens on the template, or the name
// the slot has. Closed unchanged, the slot keeps its name.
static void textlist_keyboard(opt_textlist_state *st, int line) {
    char name[SAVE_COMMENT_LEN];

    if (gShockPrefs.goSaveTemplate)
        save_name_template(name, sizeof(name));
    else
        strcpy(name, (st->initmask & (1 << line)) ? textlist_string(st, line) : "");
    VitaStartTextInput(0, name, 1, st->blocksiz - 1);
    opanel_save_keyboard_up = TRUE;
}

// The save slots' keyboard closed with ○ gives the game nothing (see VitaPollKeyboard),
// so the line over the slots goes back from "Type name..." to its own prompt here.
// Closed with Enter, the line is left: the Enter that follows saves, or opens the
// keyboard again.
void wrapper_keyboard_check(void) {
    if (!wrapper_panel_on || !opanel_save_keyboard_up || VitaKeyboardOpen())
        return;
    opanel_save_keyboard_up = FALSE;
    if (!VitaKeyboardEntered())
        string_message_info(REF_STR_SaveSlot);
}

void textlist_draw_line(opt_textlist_state *st, int line, uchar butid) {
    short w, h;
    LGRect scrrect;
    LGRect r;
    char *s;
    uchar col;
    uchar old_over;

    scrrect = BR(butid);
    scrrect.ul.x += INVENTORY_PANEL_X;
    scrrect.ul.y += INVENTORY_PANEL_Y;
    scrrect.lr.x += INVENTORY_PANEL_X;
    scrrect.lr.y += INVENTORY_PANEL_Y;

    if (((1 << line) & (st->initmask)) || (line == st->currstring && st->index >= 0))
        s = textlist_string(st, line);
    else
        s = get_temp_string(st->invalidstr);

    if (line == st->currstring)
        col = st->selectcol;
    else if (st->selectmask & (1 << line))
        col = st->validcol;
    else
        col = st->invalidcol;
    gr_push_canvas(&inv_norm_canvas);
    gr_set_fcolor(col);

    gr_set_font(opt_font);
    gr_string_size(s, &w, &h);
    r.ul.x = BR(butid).ul.x;
    r.ul.y = BR(butid).ul.y + h * line;
    r.lr.x = BR(butid).lr.x;
    r.lr.y = r.ul.y + h;

    uiHideMouse(&scrrect);
    old_over = gr2ss_override;
    gr2ss_override = OVERRIDE_ALL;
    wrapper_draw_background(r.ul.x, r.ul.y, r.lr.x, r.lr.y);
    draw_shadowed_string(s, r.ul.x, r.ul.y, full_game_3d);
    gr2ss_override = old_over;
    uiShowMouse(&scrrect);
    gr_pop_canvas();
}

void textlist_draw_func(uchar butid) {
    int i;
    opt_textlist_state *st = &OButtons[butid].user.textlist_st;

    for (i = 0; i < st->numblocks; i++) {
        textlist_draw_line(st, i, butid);
    }
}

void textlist_cleanup(opt_textlist_state *st) {
    if (st->editable && st->currstring >= 0 && st->index >= 0) {
        strcpy(textlist_string(st, st->currstring), textlist_string(st, st->numblocks));
        st->index = -1;
    }
}

void textlist_select_line(opt_textlist_state *st, uchar butid, uchar line, uchar deal) {
    char tmp;

    gr_push_canvas(&inv_norm_canvas);
    tmp = st->currstring;
    st->currstring = line;
    st->index = -1;
    if (tmp >= 0)
        textlist_draw_line(st, tmp, butid);
    textlist_draw_line(st, line, butid);
    gr_pop_canvas();
    if (deal)
        st->dealfunc(butid, line);
}

uchar textlist_handler(uiEvent *ev, uchar butid) {
    uchar line;
    opt_textlist_state *st = &OButtons[butid].user.textlist_st;

    if ((ev->type == UI_EVENT_MOUSE) && (ev->subtype & MOUSE_DOWN)) {
        short w, h;

        gr_set_font(opt_font);
        gr_char_size('X', &w, &h);

        line = (ev->pos.y - BR(butid).ul.y) / h;

        if (st->editable && (st->editmask & (1 << line))) {
            // this is how you would do this if you wanted right-click to select
            // a line w/ confirm, which would be the right thing to do, instead
            // of confirm without selection, which is what Harvey at Origin wants.
            //
            //          if(st->selectprompt)
            //             textlist_select_line(st,butid,line,FALSE);
            //          textlist_select_line(st,butid,line,(ev->subtype&MOUSE_RDOWN)!=0);
            //
            if (ev->subtype & MOUSE_RDOWN) {
                if (st->currstring >= 0)
                    st->dealfunc(butid, st->currstring);
            } else if (!st->modified) {
                // savegame text input
                textlist_keyboard(st, line);
                string_message_info(st->selectprompt);
                if (st->selectprompt)
                    textlist_select_line(st, butid, line, FALSE);
            }
        } else if (st->selectmask & (1 << line)) {
            textlist_select_line(st, butid, line, TRUE);
        }
        return TRUE;
    } else if (ev->type == UI_EVENT_KBD_COOKED) {
	short code = ev->cooked_key_data.code;
        char k = code & 0xFF;
        uint keycode = code & ~KB_FLAG_DOWN;
        uchar special = ((code & KB_FLAG_SPECIAL) != 0);
        char *s;
        char upness = 0;
        char cur = st->currstring;

        // explicitly do not deal with alt-x, but leave
        // it to more capable hands.
        if (keycode == (KB_FLAG_ALT | 'x'))
            return FALSE;
        if (cur >= 0)
            s = textlist_string(st, cur);
        if (st->editable && cur >= 0 && !special && kb_isprint(keycode)) {
            if (st->index < 0) {
                strcpy(textlist_string(st, st->numblocks), textlist_string(st, st->currstring));
                st->index = 0;
            }
            if (st->index + 1 < st->blocksiz) {
                s[st->index] = k;
                st->index++;
                s[st->index] = '\0';
                textlist_draw_line(st, cur, butid);
            }
            st->modified = TRUE;
            return TRUE;
        }
        switch (keycode) {
        case KEY_BS:
            if (st->editable && cur >= 0) {
                if (st->index < 0) {
                    strcpy(textlist_string(st, st->numblocks), textlist_string(st, st->currstring));
                    st->index = strlen(s);
                }
                if (st->index > 0)
                    st->index--;
                s[st->index] = '\0';
                textlist_draw_line(st, cur, butid);
            }
            break;
        case KEY_UP:
            upness = st->numblocks - 1;
            break;
        case KEY_DOWN:
            upness = 1;
            break;
        case KEY_ENTER:
            if (st->currstring >= 0) {
                st->dealfunc(butid, cur);
                return TRUE;
            }
            break;
        case KEY_ESC:
            // on ESC, clean up but pass the event through.
            textlist_cleanup(st);
            wrapper_panel_close(TRUE);
            return FALSE;
        }
        if (upness != 0) {
            char newstring;
            uchar safety = 0;

            newstring = cur;
            if (newstring < 0)
                newstring = (upness == 1) ? st->numblocks - 1 : 0;
            do {
                newstring = (newstring + upness) % st->numblocks;
                safety++;
            } while (safety < st->numblocks && !((1 << newstring) & st->selectmask));
            if (safety >= st->numblocks)
                newstring = cur;
            if (newstring != cur) {
                textlist_cleanup(st);
                st->currstring = newstring;
                if (cur >= 0 && cur < st->numblocks)
                    textlist_draw_line(st, cur, butid);
                textlist_draw_line(st, newstring, butid);
            }
        }
        return TRUE;
    }
    return TRUE;
}

void textlist_init(uchar butid, char *text, uchar numblocks, uchar blocksiz, uchar editable, ushort editmask,
                   ushort selectmask, ushort initmask, Ref invalidstr, uchar validcol, uchar selectcol,
                   uchar invalidcol, Ref selectprompt, void (*dealfunc)(uchar butid, uchar index), LGRect *r) {
    opt_textlist_state *st = &OButtons[butid].user.textlist_st;

    if (r == NULL) {
        BR(butid).ul.x = 2;
        BR(butid).ul.y = 2;
        BR(butid).lr.x = INVENTORY_PANEL_WIDTH;
        BR(butid).lr.y = INVENTORY_PANEL_HEIGHT;
    } else
        OButtons[butid].rect = *r;
    OButtons[butid].drawfunc = textlist_draw_func;
    OButtons[butid].handler = textlist_handler;
    OButtons[butid].evmask = UI_EVENT_MOUSE | UI_EVENT_KBD_COOKED;
    st->text = text;
    st->numblocks = numblocks;
    st->blocksiz = blocksiz;
    st->editable = editable;
    st->editmask = editmask;
    st->selectmask = selectmask;
    st->initmask = initmask;
    st->invalidstr = invalidstr;
    st->validcol = validcol;
    st->selectcol = selectcol;
    st->invalidcol = invalidcol;
    st->dealfunc = dealfunc;
    st->selectprompt = selectprompt;

    st->currstring = -1;
    st->index = -1;
    st->modified = FALSE;
}

//
// KEYBOARD / D-PAD NAVIGATION
//

void wrapper_pushbutton_func(uchar butid);
uchar can_save();
static uchar can_save_now(uchar say);

// Every screen init calls this right after clear_obuttons(): it records where Back goes
// (parent, focusing entry_button there) and which page L/R switch from. A screen other
// than the last one starts with the message line clear (the last one's title or prompt
// would stay over it), and TRUE says so; the same screen rebuilding itself keeps its
// message, and a question (self NULL) gets its own from its caller.
static uchar opanel_screen_begin(void (*self)(void), void (*parent)(void), int page, uchar entry_button) {
    uchar entering = self != NULL && self != opanel_screen;

    // the same screen rebuilding itself (e.g. after a setting change) keeps its focus
    if (self != NULL && self == opanel_screen && opanel_queued_focus < 0)
        opanel_queued_focus = opanel_prev_focus;

    opanel_screen = self;
    wrapper_return_screen = parent;
    opanel_page = page;
    opanel_entry_button = entry_button;
    opanel_verify_no = NULL;
    if (entering)
        message_info("");
    return entering;
}

static uchar opanel_focusable(int b) {
    opt_button *ob = &OButtons[b];

    if (ob->drawfunc == NULL || !(ob->evmask & UI_EVENT_MOUSE)) // hidden, or dimmed
        return FALSE;
    return ob->handler == pushbutton_handler || ob->handler == multi_handler || ob->handler == slider_handler ||
           ob->handler == textlist_handler;
}

// a slot list needs a current line for Enter to act on
static void opanel_textlist_preselect(int b) {
    opt_textlist_state *st = &OButtons[b].user.textlist_st;
    int line;

    if (st->currstring >= 0)
        return;
    for (line = 0; line < st->numblocks; line++) {
        if (st->selectmask & (1 << line)) {
            st->currstring = line;
            st->index = -1;
            return;
        }
    }
}

// pick the focus of a freshly built screen: the queued one if usable, else the first focusable button
static void opanel_focus_initial(void) {
    int b = opanel_queued_focus;

    opanel_queued_focus = -1;
    if (b < 0 || b >= MAX_OPTION_BUTTONS || !opanel_focusable(b)) {
        // top-left control on screen: button ids don't follow the layout. Rows are compared by
        // bottom edge, which bars share with buttons.
        int i;

        b = -1;
        for (i = 0; i < MAX_OPTION_BUTTONS; i++) {
            if (!opanel_focusable(i))
                continue;
            if (b < 0 || BR(i).lr.y < BR(b).lr.y - OPANEL_ALIGN_SLACK / 2 ||
                (abs(BR(i).lr.y - BR(b).lr.y) <= OPANEL_ALIGN_SLACK / 2 && BR(i).ul.x < BR(b).ul.x))
                b = i;
        }
    }
    if (b < 0)
        return;

    opanel_focus = b;
    if (OButtons[b].handler == textlist_handler)
        opanel_textlist_preselect(b);
}

static void opanel_set_focus(int b) {
    int old = opanel_focus;

    if (b == old)
        return;
    opanel_focus = b;
    opanel_slider_editing = FALSE;
    if (old >= 0) {
        draw_button(old);
    }
    if (b >= 0) {
        if (OButtons[b].handler == textlist_handler)
            opanel_textlist_preselect(b);
        draw_button(b);
    }
    if (opanel_tip_on) // the new focus's description, or none
        opanel_draw_hints();
}

// Move to the nearest focusable button in the arrow's direction, by rectangle centres.
// Buttons more in that direction than off to the side (a 45 degree cone) are preferred; the
// rest of the half-plane is only a fallback, so sparse layouts stay fully reachable.
// Offsets up to OPANEL_ALIGN_SLACK are ignored, so a bar and a button in the same row count as level.
static void opanel_move_focus(int key) {
    int b, best = -1, best_cone = -1;
    long best_score = 0, best_cone_score = 0;
    int cx0, cy0;

    if (opanel_focus < 0)
        return;
    cx0 = BR(opanel_focus).ul.x + BR(opanel_focus).lr.x; // doubled centres, no rounding
    cy0 = BR(opanel_focus).ul.y + BR(opanel_focus).lr.y;

    for (b = 0; b < MAX_OPTION_BUTTONS; b++) {
        int dx, dy, primary, secondary;
        long score;

        if (b == opanel_focus || !opanel_focusable(b))
            continue;
        dx = BR(b).ul.x + BR(b).lr.x - cx0;
        dy = BR(b).ul.y + BR(b).lr.y - cy0;
        switch (key) {
        case KEY_LEFT:
            primary = -dx;
            secondary = abs(dy);
            break;
        case KEY_RIGHT:
            primary = dx;
            secondary = abs(dy);
            break;
        case KEY_UP:
            primary = -dy;
            secondary = abs(dx);
            break;
        default: // KEY_DOWN
            primary = dy;
            secondary = abs(dx);
            break;
        }
        if (primary <= OPANEL_ALIGN_SLACK)
            continue;
        score = primary + 2L * secondary;
        if (primary > secondary) {
            if (best_cone < 0 || score < best_cone_score) {
                best_cone = b;
                best_cone_score = score;
            }
        } else if (best < 0 || score < best_score) {
            best = b;
            best_score = score;
        }
    }
    if (best_cone >= 0)
        opanel_set_focus(best_cone);
    else if (best >= 0)
        opanel_set_focus(best);
}

// dir: -1 left, 1 right. A bar of few values moves one a press (the look
// speeds: in pixels, some values would be out of the D-pad's reach)
static void opanel_slider_step(int b, int dir) {
    opt_slider_state *st = &OButtons[b].user.slider_st;
    int max = BR(b).lr.x - BR(b).ul.x - 3;
    int pos = st->sliderpos + dir * OPANEL_SLIDER_STEP;

    if (st->maxval && sliderbar_fine(st->maxval)) {
        int val = (int)multi_get_curval(st->type, st->curval) + dir;

        if (val < 0)
            val = 0;
        else if (val > (int)st->maxval)
            val = st->maxval;
        st->sliderpos = sliderbar_pos(val, st->maxval, max);
        multi_set_curval(st->type, st->curval, val, st->dealfunc);
        draw_button(b);
        return;
    }

    // a step over the default's mark stops on it, the next one goes on
    if ((st->sliderpos < st->baseval && pos > st->baseval) || (st->sliderpos > st->baseval && pos < st->baseval))
        pos = st->baseval;
    if (pos < 0)
        pos = 0;
    else if (pos > max)
        pos = max;
    st->sliderpos = pos;
    slider_deal(b, TRUE);
    draw_button(b);
}

static void opanel_textlist_enter(int b) {
    opt_textlist_state *st = &OButtons[b].user.textlist_st;
    char cur = st->currstring;

    if (cur < 0)
        return;
    if (st->editable && (st->editmask & (1 << cur)) && !(opanel_save_armed_line == cur && VitaKeyboardEntered())) {
        // a press on a save slot opens the name keyboard, like tapping the slot does: the
        // first, and one after the keyboard was closed with ○, which saves nothing. Only
        // its Enter, which comes here too, saves
        opanel_save_armed_line = cur;
        textlist_keyboard(st, cur);
        string_message_info(st->selectprompt);
        textlist_select_line(st, b, cur, FALSE);
        return;
    }
    opanel_save_armed_line = -1;
    st->dealfunc(b, cur);
}

static void opanel_activate(int b) {
    opt_button *ob = &OButtons[b];

    if (ob->handler == pushbutton_handler) {
        ob->user.pushbutton_st.pushfunc(b);
    } else if (ob->handler == multi_handler) {
        multi_cycle(b, 1);
    } else if (ob->handler == slider_handler) {
        opanel_slider_editing = !opanel_slider_editing;
        draw_button(b); // its colour shows whether the bar is grabbed
    } else if (ob->handler == textlist_handler) {
        opanel_textlist_enter(b);
    }
}

// throw away a half-typed save name before leaving the slot list
static void opanel_leave_textlist(void) {
    if (opanel_focus >= 0 && OButtons[opanel_focus].handler == textlist_handler)
        textlist_cleanup(&OButtons[opanel_focus].user.textlist_st);
}

// back one screen; closes the panel from the main list
static void opanel_go_back(void) {
    opanel_leave_textlist();
    if (wrapper_return_screen) {
        opanel_queued_focus = opanel_entry_button;
        wrapper_return_screen();
    } else {
        wrapper_panel_close(TRUE);
    }
}

static void opanel_open_page(int page) {
    switch (page) {
    case PAGE_LOAD:
        wrapper_pushbutton_func(LOAD_BUTTON);
        break;
    case PAGE_SAVE:
        wrapper_pushbutton_func(SAVE_BUTTON);
        break;
    case PAGE_AUDIO:
        wrapper_pushbutton_func(AUDIO_BUTTON);
        break;
    case PAGE_INPUT:
        wrapper_pushbutton_func(INPUT_BUTTON);
        break;
    case PAGE_OPTIONS:
        wrapper_pushbutton_func(OPTIONS_BUTTON);
        break;
#ifdef VITA_PROFILE
    case PAGE_PROFILER:
        wrapper_pushbutton_func(PROFILER_BUTTON);
        break;
#endif
    }
}

// L/R: previous/next top-level page, wrapping; Save is skipped where saving isn't allowed
static void opanel_switch_page(int dir) {
    int page;

    // a confirmation is answered No first, as START does: nothing of it is
    // left over, and the page is the one that asked
    if (opanel_verify_no)
        opanel_verify_no(0);
    page = opanel_page;
    if (page == PAGE_NONE)
        return;
    do {
        page = (page + dir + NUM_PAGES) % NUM_PAGES;
    } while (page == PAGE_SAVE && !can_save_now(FALSE));

    opanel_leave_textlist();
    opanel_open_page(page);
}

// the cursor moves the focus too, so Enter (cross) acts on whatever is under it
static void opanel_hover(LGPoint pos) {
    int b;

    if (opanel_slider_editing)
        return;
    for (b = 0; b < MAX_OPTION_BUTTONS; b++) {
        if (opanel_focusable(b) && RECT_TEST_PT(&BR(b), pos))
            break;
    }
    if (b >= MAX_OPTION_BUTTONS)
        return;

    opanel_set_focus(b);

    if (OButtons[b].handler == textlist_handler) {
        opt_textlist_state *st = &OButtons[b].user.textlist_st;
        short w, h;
        int line;
        char old = st->currstring;

        if (st->index >= 0) // a name is being typed into the current slot
            return;
        gr_set_font(opt_font);
        gr_char_size('X', &w, &h);
        line = (pos.y - BR(b).ul.y) / h;
        if (line >= 0 && line < st->numblocks && line != old && (st->selectmask & (1 << line))) {
            st->currstring = line;
            if (old >= 0)
                textlist_draw_line(st, old, b);
            textlist_draw_line(st, line, b);
        }
    }
}

// top left of the paused 3D view: the options panel's 3x3 grid has no room for them
#define OPANEL_HINT_X (SCREEN_VIEW_X + 2)
#define OPANEL_HINT_Y (SCREEN_VIEW_Y + 2)
#define OPANEL_HINT_PAD 2 // between the box border, glyphs and labels

// A setting's description, shown under the hints while SELECT has them on (opanel_tip_on),
// for the focused bar or switch, found by its label. In English, French and German, in
// the fonts' CP437 (see custom_strings).
static const struct {
    Ref descrip;
    const char *text[3];
} setting_texts[] = {
    // Audio
    {REF_STR_MusicText, {"Volume of the music.", "Volume de la musique.", "Lautst\x84rke der Musik."}},
    {REF_STR_MusicText + 1,
     {"Volume of the sound effects.", "Volume des effets sonores.", "Lautst\x84rke der Soundeffekte."}},
    {REF_STR_MusicText + 4,
     {"Volume of the audio logs and e-mails.", "Volume des journaux et e-mails audio.",
      "Lautst\x84rke der Audio-Logs und E-Mails."}},
    // Input
    {REF_STR_GyroAiming,
     {"Controls the view by tilting the Vita, as well as with the right stick.",
      "Contr\x93le la vue en inclinant la Vita, en plus du stick droit.",
      "Steuert den Blick durch Neigen der Vita, zus\x84tzlich zum rechten Stick."}},
    {REF_STR_Cursor, {"Shows the cursor in menus.", "Affiche le curseur dans les menus.", "Zeigt den Cursor in Men\x81s."}},
    {REF_STR_OptionsText + 0,
     {"Shows the name of the MFD interface's buttons and icons when the cursor is over them.",
      "Affiche le nom des boutons et ic\x93nes de l'interface MFD au survol du curseur.",
      "Zeigt den Namen der Kn\x94pfe und Symbole der MFD-Oberfl\x84" "che, wenn der Cursor dar\x81" "ber ist."}},
    {REF_STR_GyroLookSpeed,
     {"How fast the view turns when you tilt the Vita.", "Vitesse de rotation de la vue quand on incline la Vita.",
      "Wie schnell sich der Blick beim Neigen der Vita dreht."}},
    {REF_STR_ControllerLookSpeed,
     {"How fast the right stick turns the view.", "Vitesse de rotation de la vue au stick droit.",
      "Wie schnell der rechte Stick den Blick dreht."}},
    {REF_STR_DoubleClick,
     {"Time between two clicks that counts as a double click.", "D\x82lai entre deux clics comptant pour un double-clic.",
      "Zeit zwischen zwei Klicks, die als Doppelklick z\x84hlt."}},
    // Options
    {REF_STR_MusicText + 3,
     {"Plays messages as text, as audio logs, or both at the same time.",
      "Joue les messages sous forme de texte, de journaux audio ou les deux en m\x88me temps.",
      "Spielt Nachrichten als Text, als Audio-Logs oder beides gleichzeitig ab."}},
    {REF_STR_OptionsText + 2,
     {"Show e-mails and logs in full, or shortened.", "E-mails et journaux en entier, ou abr\x82g\x82s.",
      "E-Mails und Logs vollst\x84ndig oder gek\x81rzt anzeigen."}},
    {REF_STR_Language,
     {"Selects the language of the game's texts, menus and voices.",
      "S\x82lectionne la langue des textes, des menus et des voix du jeu.",
      "W\x84hlt die Sprache der Texte, Men\x81s und Stimmen des Spiels."}},
    {REF_STR_OnlineHelp,
     {"Describes what you can see in the game world (objects, doors, enemies, ...).",
      "D\x82" "crit les \x82l\x82ments du monde visible en jeu (objets, portes, ennemis, ...).",
      "Beschreibt die sichtbaren Dinge der Spielwelt (Objekte, T\x81ren, Gegner, ...)."}},
    {REF_STR_OptionsText + 3, {"Brightness of the picture.", "Luminosit\x82 de l'image.", "Helligkeit des Bildes."}},
    {REF_STR_AutoplayLogs,
     {"New messages are played automatically.", "Les nouveaux messages sont lus automatiquement.",
      "Neue Nachrichten werden automatisch abgespielt."}},
    {REF_STR_SaveTemplate,
     {"Uses a template to name saves, for example: Save 3 (Medical)",
      "Utilise un mod\x8ale pour nommer les sauvegardes, par exemple : Sauvegarde 3 (Medical)",
      "Benennt Spielst\x84nde nach einer Vorlage, zum Beispiel: Spielstand 3 (Medizin)"}},
    // the profile build's (docs/PROFILING.md)
    {REF_STR_Profile,
     {"The timings alone, or with the self-checks and frame dumps, which hitch. From the next second.",
      "Les temps seuls, ou avec les auto-contr\x93les et captures, qui saccadent. D\x8as la seconde suivante.",
      "Nur die Zeiten, oder mit Selbstpr\x81" "fungen und Bild-Dumps, die ruckeln. Ab der n\x84" "chsten Sekunde."}},
    {REF_STR_Variants,
     {"Variant 1 only, or variants 0 and 1 of the code under test in turn, 20 s each (var= in the log).",
      "La variante 1 seule, ou les variantes 0 et 1 du code test\x82 tour \x85 tour, 20 s chacune (var= du journal).",
      "Nur Variante 1, oder die Varianten 0 und 1 des getesteten Codes im Wechsel, je 20 s (var= im Log)."}},
};

#define OPANEL_TIP_LINES 3 // the most a description takes

// the focused bar's or switch's description, NULL if it has none
static const char *opanel_tip_text(void) {
    Ref descrip;
    int i;

    if (opanel_focus < 0)
        return NULL;
    if (OButtons[opanel_focus].handler == slider_handler)
        descrip = OButtons[opanel_focus].user.slider_st.descrip;
    else if (OButtons[opanel_focus].handler == multi_handler)
        descrip = OButtons[opanel_focus].user.multi_st.descrip;
    else
        return NULL;
    for (i = 0; i < sizeof(setting_texts) / sizeof(setting_texts[0]); i++)
        if (setting_texts[i].descrip == descrip)
            return setting_texts[i].text[(which_lang >= 0 && which_lang < 3) ? which_lang : 0];
    return NULL;
}

static void opanel_render_view(void);

// "PAUSED" is drawn by game_loop() when this is set; a render_run() paints over it
extern uchar redraw_paused;

// "(triangle) Help (square) Music (select) Info": the pad's F1 / F2 / F3 in opanel_nav_key(),
// drawn in the button style, and under them the focused setting's description while F3 has
// them on. The 3D view doesn't redraw while the panel keeps the game paused, so this only
// needs drawing again after an explicit render_run() (see opanel_render_view()), when the
// focus moves, and to take a description away, which needs the view drawn again under it.
static void opanel_draw_hints(void) {
    char *help = get_temp_string(REF_STR_Help), *music = get_temp_string(REF_STR_MusicText);
    char *info = get_temp_string(REF_STR_Info);
    const char *tip = opanel_tip_on ? opanel_tip_text() : NULL;
    short hw, mw, iw, th, g, w, h, x, y;
    LGRect r;
    uchar old_over;

    if (tip == NULL && opanel_tip_drawn) {
        opanel_tip_drawn = FALSE;
        opanel_render_view(); // which draws the hints again, without it
        if (full_game_3d)
            opanel_redraw(FALSE); // the panel is over the view
        return;
    }

    old_over = gr2ss_override;
    gr2ss_override = OVERRIDE_ALL;
    gr_push_canvas(grd_screen_canvas);
    gr_set_font(opt_font);
    gr_string_size(help, &hw, &th);
    gr_string_size(music, &mw, &th);
    gr_string_size(info, &iw, &th);
    g = th | 1; // odd, so the triangle's apex is centred
    w = OPANEL_HINT_PAD + g + OPANEL_HINT_PAD + hw + 2 * OPANEL_HINT_PAD + g + OPANEL_HINT_PAD + mw +
        2 * OPANEL_HINT_PAD + 2 * g + OPANEL_HINT_PAD + iw + OPANEL_HINT_PAD;
    h = g + 2 * OPANEL_HINT_PAD;
    x = OPANEL_HINT_X;
    y = OPANEL_HINT_Y;
    RECT_FILL(&r, x, y, x + w, y + h);
    uiHideMouse(&r);

    gr_set_fcolor(BUTTON_COLOR);
    ss_rect(x, y, x + w, y + h);
    gr_set_fcolor(BUTTON_COLOR + BUTTON_SHADOW);
    ss_rect(x + 1, y + 1, x + w - 1, y + h - 1);
    gr_set_fcolor(BUTTON_COLOR);

    x += OPANEL_HINT_PAD;
    y += OPANEL_HINT_PAD;
    draw_pad_glyph('t', x, y, g);
    x += g + OPANEL_HINT_PAD;
    ss_string(help, x, y);
    x += hw + 2 * OPANEL_HINT_PAD;
    draw_pad_glyph('s', x, y, g);
    x += g + OPANEL_HINT_PAD;
    ss_string(music, x, y);
    x += mw + 2 * OPANEL_HINT_PAD;
    draw_pad_glyph('e', x, y, g);
    x += 2 * g + OPANEL_HINT_PAD;
    ss_string(info, x, y);
    uiShowMouse(&r);

    if (tip != NULL) {
        // the view's width, under the hints, its lines wrapped to fit; filled, so a
        // description drawn over another leaves nothing of it
        char text[256];
        short x0 = OPANEL_HINT_X, y0 = OPANEL_HINT_Y + h + OPANEL_HINT_PAD;
        short x1 = SCREEN_VIEW_X + SCREEN_VIEW_WIDTH - 2, y1 = y0 + OPANEL_TIP_LINES * th + 2 * OPANEL_HINT_PAD;

        strncpy(text, tip, sizeof(text) - 1);
        text[sizeof(text) - 1] = '\0';
        gr_string_wrap(text, x1 - x0 - 2 * OPANEL_HINT_PAD);
        RECT_FILL(&r, x0, y0, x1, y1);
        uiHideMouse(&r);
        gr_set_fcolor(BUTTON_COLOR);
        ss_rect(x0, y0, x1, y1);
        gr_set_fcolor(BUTTON_COLOR + BUTTON_SHADOW);
        ss_rect(x0 + 1, y0 + 1, x1 - 1, y1 - 1);
        gr_set_fcolor(BUTTON_COLOR);
        ss_string(text, x0 + OPANEL_HINT_PAD, y0 + OPANEL_HINT_PAD);
        uiShowMouse(&r);
        opanel_tip_drawn = TRUE;
    }

    gr_pop_canvas();
    gr2ss_override = old_over;
}

// render_run() repaints the 3D view, over the hints (and a description) and "PAUSED",
// which game_loop() draws again
static void opanel_render_view(void) {
    opanel_tip_drawn = FALSE;
    render_run();
    opanel_draw_hints();
    redraw_paused = TRUE;
}

// the help / controls screen, over the whole screen; returns once it's closed
static void opanel_show_help(void) {
    short page = inv_last_page; // page shown before the panel opened

    if (global_fullmap->cyber) {
        string_message_info(REF_STR_NotAvailCspace);
        return;
    }

    // it labels the HUD underneath: show the inventory instead of the panel, and the 3D view
    // without the hints (in fullscreen, render_run() repaints the whole screen, panel included)
    render_run();
    if (!full_game_3d) {
        if (page >= 0) {
            inventory_page = page;
            inv_last_page = -1; // draw it whole
            inventory_draw();
            inventory_page = -1;
            inv_last_page = page;
        } else {
            inventory_clear();
        }
    }

    olh_overlay_on = TRUE;
    olh_overlay();
    // it redraws the normal HUD, but not the 3D view, the panel or "Pause"
    render_run();
    if (full_game_3d) {
        // the panel's background is the view under it (see wrapper_start())
        ss_get_bitmap(&inv_view360_canvas.bm, GAME_MESSAGE_X, GAME_MESSAGE_Y);
        opanel_redraw(FALSE);
    } else {
        // and the MFDs only blank: their pages are drawn by game_loop(), which doesn't
        // while the panel keeps the game paused. They're drawn in _offscreen_mfd, where
        // the panel keeps its buttons (see wrapper_start()): those are put back after.
        opt_button buttons[MAX_OPTION_BUTTONS];

        memcpy(buttons, OButtons, sizeof(buttons));
        chg_unset_flg(MFD_UPDATE);
        mfd_update();
        memcpy(OButtons, buttons, sizeof(buttons));
        opanel_redraw(TRUE);
    }
    redraw_paused = TRUE;
}

// Arrows, Enter, Home (back), PgUp/PgDn (page), F1 (help), F2 (music) and F3 (the focused
// setting's description, on or off) are handled here
// before the widgets see them: the slot list would swallow them, and the verify screen's
// slorker takes any key as No. So is Esc (START) on the verify screen, which would only
// go back there; elsewhere it closes the panel further on.
static uchar opanel_nav_key(uiEvent *ev, int key) {
    int b = opanel_focus;

    switch (key) {
    case KEY_UP:
    case KEY_DOWN:
    case KEY_LEFT:
    case KEY_RIGHT:
        if (b >= 0 && OButtons[b].handler == textlist_handler) {
            if (key == KEY_UP || key == KEY_DOWN)
                textlist_handler(ev, b); // moves between slots
        } else if (b >= 0 && opanel_slider_editing) {
            if (key == KEY_LEFT || key == KEY_RIGHT)
                opanel_slider_step(b, key == KEY_LEFT ? -1 : 1);
        } else {
            opanel_move_focus(key);
        }
        return TRUE;

    case KEY_ENTER:
        if (b >= 0)
            opanel_activate(b);
        return TRUE;

    case KEY_HOME:
        if (b >= 0 && opanel_slider_editing) {
            opanel_slider_editing = FALSE;
            draw_button(b);
        } else if (opanel_verify_no) {
            opanel_verify_no(0); // answers No, which goes back
        } else {
            opanel_go_back();
        }
        return TRUE;

    case KEY_ESC:
        if (!opanel_verify_no)
            return FALSE;
        // No first, which undoes what the confirmation holds, then the whole panel
        // (unless No closed it already: a confirmation with nothing to go back to)
        opanel_verify_no(0);
        wrapper_panel_close(TRUE);
        return TRUE;

    case KEY_PGUP:
    case KEY_PGDN:
        opanel_switch_page(key == KEY_PGUP ? -1 : 1);
        return TRUE;

    case KEY_F1:
        opanel_show_help();
        return TRUE;

    case KEY_F2:
        toggle_music_func(0, 0, 0);
        return TRUE;

    case KEY_F3:
        opanel_tip_on = !opanel_tip_on;
        opanel_draw_hints();
        return TRUE;
    }
    return FALSE;
}

// One, true mouse handler for all options panel mouse events.
// checks all options panel widgets which enclose point of mouse
// event to see if they want to deal with it.
//
#pragma disable_message(202)
uchar opanel_mouse_handler(uiEvent *ev, LGRegion *r, intptr_t user_data) {
    int b;
    uiEvent mev = *ev;

    if (!(ev->type & (UI_EVENT_MOUSE | UI_EVENT_MOUSE_MOVE)))
        return FALSE;
    if (ev->type == UI_EVENT_MOUSE && !(ev->subtype & (MOUSE_DOWN | MOUSE_UP | MOUSE_WHEEL)))
        return FALSE;

    mev.pos.x -= inventory_region->r->ul.x;
    mev.pos.y -= inventory_region->r->ul.y;

    if (ev->type == UI_EVENT_MOUSE_MOVE)
        opanel_hover(mev.pos);

    for (b = 0; b < MAX_OPTION_BUTTONS; b++) {
        if (RECT_TEST_PT(&BR(b), mev.pos) && (ev->type & OButtons[b].evmask)) {
            if (OButtons[b].handler && OButtons[b].handler((uiEvent *)(&mev), b))
                break;
        }
    }

    // a release outside a slider never reaches its handler, so end any drag here
    if (ev->type == UI_EVENT_MOUSE && (ev->subtype & MOUSE_UP)) {
        for (b = 0; b < MAX_OPTION_BUTTONS; b++) {
            if (OButtons[b].handler == slider_handler)
                OButtons[b].user.slider_st.dragging = FALSE;
        }
    }
    return TRUE;
}

// One, true keyboard handler for all options mode events.
// checks all options panel widgets to see if they want to deal.
//
uchar opanel_kb_handler(uiEvent *ev, LGRegion *r, intptr_t user_data) {
    int b;
    short code = ev->cooked_key_data.code;

    if (!(code & KB_FLAG_DOWN))
        return TRUE;

    if (opanel_nav_key(ev, code & ~KB_FLAG_DOWN))
        return TRUE;

    for (b = 0; b < MAX_OPTION_BUTTONS; b++) {
        if ((ev->type & OButtons[b].evmask) && OButtons[b].handler && OButtons[b].handler(ev, b))
            return TRUE;
    }
    // if no-one else has hooked KEY_ESC, it defaults to closing
    // the wrapper panel.
    //
    if ((code & 0xFF) == KEY_ESC)
        wrapper_panel_close(TRUE);
    return TRUE;
}
#pragma enable_message(202)

void clear_obuttons() {
    uiCursorStack *cs;
    extern uiSlab *uiCurrentSlab;

    uiGetSlabCursorStack(uiCurrentSlab, &cs);
    uiPopCursorEvery(cs, &slider_cursor);
    mouse_unconstrain();
    LG_memset(OButtons, 0, MAX_OPTION_BUTTONS * sizeof(opt_button));

    // new screen: focus is picked again by opanel_redraw()
    opanel_prev_focus = opanel_focus;
    opanel_focus = -1;
    opanel_slider_editing = FALSE;
    opanel_save_armed_line = -1;
    opanel_save_keyboard_up = FALSE;
}

void opanel_redraw(uchar back) {
    extern grs_bitmap inv_backgnd;
    int but;
    LGRect r = {{INVENTORY_PANEL_X, INVENTORY_PANEL_Y},
                {INVENTORY_PANEL_X + INVENTORY_PANEL_WIDTH, INVENTORY_PANEL_Y + INVENTORY_PANEL_HEIGHT}};
    uchar old_over = gr2ss_override;
    gr2ss_override = OVERRIDE_ALL; // Since we are really going straight to screen in our heart of hearts
    if (!full_game_3d)
        inventory_clear();
    gr_push_canvas(&inv_norm_canvas);
    uiHideMouse(NULL);
    gr_set_font(opt_font);
    if (back) {
        if (full_game_3d)
            ss_noscale_bitmap(&inv_view360_canvas.bm, FULL_BACK_X, FULL_BACK_Y);
        else
            ss_bitmap(&inv_backgnd, 0, 0);
    }

    if (opanel_focus < 0)
        opanel_focus_initial();

    for (but = 0; but < MAX_OPTION_BUTTONS; but++) {
        if (OButtons[but].drawfunc) {
            OButtons[but].drawfunc(but);
        }
    }
    uiShowMouse(&r);
    gr_pop_canvas();
    gr2ss_override = old_over;
    opanel_draw_hints();
}

// fills in the Rect r with one of the "standard" button rects,
// assuming buttons in three columns, ro rows, high enough for
// a specified number of lines of text.
//
// rect of grid slot "slot" (see OPANEL_GRID_CELL); lr is exclusive, so the slot's grid lines stay visible
void standard_button_rect(LGRect *r, uchar slot) {
    int col = slot % 3, row = slot / 3;

    r->ul.x = col * OPANEL_SLOT_W + 1;
    r->lr.x = (col + 1) * OPANEL_SLOT_W;
    r->ul.y = OPANEL_GRID_Y0 + row * OPANEL_SLOT_H + 1;
    r->lr.y = OPANEL_GRID_Y0 + (row + 1) * OPANEL_SLOT_H;
}

// a bar sits at the bottom of its slot, its title drawn above it
void standard_slider_rect(LGRect *r, uchar slot) {
    short sh, sw;

    standard_button_rect(r, slot);

    sh = res_bm_height(OPT_SLIDER_BAR);
    sw = res_bm_height(OPT_SLIDER_BAR);
    r->ul.x += sw / 2;
    r->lr.x -= sw / 2;
    r->ul.y = r->lr.y - sh;
}

errtype wrapper_panel_close(uchar clear_message) {
    uiCursorStack *cs;
    extern uiSlab *uiCurrentSlab;
    int i;

    if (!wrapper_panel_on)
        return ERR_NOEFFECT;
    mouse_unconstrain();
    if (clear_message)
        message_info("");
    wrapper_panel_on = FALSE;
    // the next opening starts fresh on the main list
    opanel_screen = NULL;
    opanel_focus = -1;
    opanel_queued_focus = -1;
    opanel_slider_editing = FALSE;
    // the game draws the view again once it runs
    opanel_tip_on = FALSE;
    opanel_tip_drawn = FALSE;
    SavePrefs();
    inventory_page = inv_last_page;
    if (inventory_page < 0 && inventory_page != INV_3DVIEW_PAGE)
        inventory_page = 0;
    pause_game_func(0, 0, 0);
    uiGetSlabCursorStack(uiCurrentSlab, &cs);
    uiPopCursorEvery(cs, &slider_cursor);
    uiReleaseFocus(inventory_region, UI_EVENT_KBD_COOKED | UI_EVENT_MOUSE);
    uiRemoveRegionHandler(inventory_region, wrap_id);
    uiRemoveRegionHandler(inventory_region, wrap_key_id);
    full_visible = fv;
    inventory_clear();
    inventory_draw();
    mfd_clear_all();
    for (i = 0; i < NUM_MFDS; i++)
        mfd_force_update_single(i);
    ResUnlock(OPTIONS_FONT);
    resume_game_time();
    return (OK);
}

extern uchar game_paused;

// Whether the game can be saved now; if not and `say`, the message line says
// why. L/R skip the Save page without a word.
static uchar can_save_now(uchar say) {
    uchar gp = game_paused;
    if (global_fullmap->cyber) {
        if (say) {
            // spoof the game as not being paused so that the message won't go to the
            // phantom message line in full screen mode, where it will stay only for a frame.
            game_paused = FALSE;
            string_message_info(REF_STR_NoCyberSave);
            game_paused = gp;
        }
        return (FALSE);
    }
    if (input_cursor_mode == INPUT_OBJECT_CURSOR) {
        if (say)
            string_message_info(REF_STR_CursorObjSave);
        return (FALSE);
    }
    return (TRUE);
}

uchar can_save() { return can_save_now(TRUE); }

//
// THE TOP LEVEL OPTIONS: Initialization, handler
//

void wrapper_pushbutton_func(uchar butid) {
    switch (butid) {
    case LOAD_BUTTON: // Load Game
        load_screen_init();
        break;
    case SAVE_BUTTON: // Save Game
        if (can_save()) {
            save_screen_init();
        } else
            wrapper_panel_close(FALSE);
        break;
    case AUDIO_BUTTON: // Audio
        sound_screen_init();
        break;
    case INPUT_BUTTON: // Input
        input_screen_init();
        break;
    case OPTIONS_BUTTON: // Options
        options_screen_init();
        break;
#ifdef VITA_PROFILE
    case PROFILER_BUTTON: // the profile build's Profiler
        profiler_screen_init();
        break;
#endif
    case QUIT_BUTTON: // Quit
        verify_screen_init(quit_verify_pushbutton_handler, quit_verify_slorker);
        message_info(get_temp_string(REF_STR_QuitConfirm));
        break;
    }
    return;
}

// the main list's buttons, slot by slot
static const uchar main_list[] = {SAVE_BUTTON, LOAD_BUTTON, AUDIO_BUTTON, INPUT_BUTTON, OPTIONS_BUTTON, QUIT_BUTTON};

void wrapper_init(void) {
    LGRect r;
    int i;
    char *keyequivs;

    keyequivs = get_temp_string(REF_STR_KeyEquivs0);

    clear_obuttons();
    opanel_screen_begin(wrapper_init, NULL, PAGE_NONE, 0); // top level: Back closes the panel
    // two rows: Save, Load, Audio / Input, Options, Quit (each button keeps its id, and so its
    // label, REF_STR_WrapperText + id)
    for (i = 0; i < (int)(sizeof(main_list) / sizeof(main_list[0])); i++) {
        uchar id = main_list[i];

        standard_button_rect(&r, i);
        pushbutton_init(id, keyequivs[id], REF_STR_WrapperText + id, wrapper_pushbutton_func, &r);
    }
#ifdef VITA_PROFILE
    // the profile build's, alone on a third row: the game's two stay as they are
    standard_button_rect(&r, 6);
    pushbutton_init(PROFILER_BUTTON, 'p', REF_STR_Profiler, wrapper_pushbutton_func, &r);
#endif

    opanel_redraw(TRUE);
}

    //
    // THE VERIFY SCREEN: Initialization, handlers
    //

#pragma disable_message(202)
void quit_verify_pushbutton_handler(uchar butid) { really_quit_key_func(0, 0, 0); }

uchar quit_verify_slorker(uchar butid) {
    message_info("");
    opanel_go_back();
    return TRUE;
}

void save_verify_pushbutton_handler(uchar butid) { do_savegame_guts(savegame_verify); }

uchar save_verify_slorker(uchar butid) {
    strcpy(comments[savegame_verify], comments[NUM_SAVE_SLOTS]);
    opanel_go_back();
    return TRUE;
}
#pragma enable_message(202)

void verify_screen_init(void (*verify)(uchar butid), slorker slork) {
    LGRect r;
    // Back ("no") returns to the screen that asked, e.g. the main list for Quit or the save slots
    void (*parent)(void) = opanel_screen;
    int page = opanel_page;

    clear_obuttons();
    opanel_screen_begin(NULL, parent, page, opanel_prev_focus < 0 ? 0 : opanel_prev_focus);

    // No above Yes, so the focus lands on No
    standard_button_rect(&r, 1);
    pushbutton_init(1, tolower(get_temp_string(REF_STR_VerifyText + 1)[0]), (REF_STR_VerifyText + 1), (void (*)(uchar))slork, &r);

    standard_button_rect(&r, 4);
    pushbutton_init(0, tolower(get_temp_string(REF_STR_VerifyText)[0]), REF_STR_VerifyText, verify, &r);

    slork_init(2, slork);
    opanel_verify_no = slork;

    opanel_redraw(TRUE);
}

void quit_verify_init(void) { verify_screen_init(quit_verify_pushbutton_handler, quit_verify_slorker); }

//
// THE SOUND OPTIONS SCREEN: Initialization, update funcs

// The music's volume as it plays, the bar's (0 to 100) or lowered under a log; the
// player's is gShockPrefs.soMusicVolume. The effects' and the logs' are the player's.
uchar curr_vol_lev = 100;
uchar curr_sfx_vol = 100;
uchar curr_alog_vol = 100;

// The player's volumes (prefs.txt) into the game's quest variables, which the bars
// show and a save keeps: at New Game and at each load, the volumes a save holds
// being no choice. The effects' is 0 when they are off, as prefs.txt has it.
void volumes_to_qvars(void) {
    QUESTVAR_SET(MUSIC_VOLUME_QVAR, VOLUME_TO_QVAR(gShockPrefs.soMusicVolume));
    QUESTVAR_SET(SFX_VOLUME_QVAR, VOLUME_TO_QVAR(sfx_on ? curr_sfx_vol : 0));
    QUESTVAR_SET(ALOG_VOLUME_QVAR, VOLUME_TO_QVAR(curr_alog_vol));
}

void recompute_music_level(ushort vol) {
    //   curr_vol_lev=long_sqrt(100*vol);
    curr_vol_lev = QVAR_TO_VOLUME(vol);
    gShockPrefs.soMusicVolume = curr_vol_lev;
    if (vol == 0) {
        music_on = FALSE;
        // stop_music_func(0,0,0);
    } else {
        if (!music_on) {
            music_on = TRUE;
            // start_music_func(0,0,0);
        }
        // mlimbs_change_master_volume(curr_vol_lev);
    }
    // as □ does: what the bar turned on or off is kept for the next launch
    gShockPrefs.soBackMusic = music_on;
    MacTuneUpdateVolume();
}

// The music's volume at a load, the player's (volumes_to_qvars). Unlike the bar's
// recompute_music_level, it leaves on or off to the player (□ or the bar, kept in
// prefs.txt): a load doesn't turn the music on.
void load_music_level(ushort vol) {
    curr_vol_lev = QVAR_TO_VOLUME(vol);
    music_on = gShockPrefs.soBackMusic && vol != 0;
    MacTuneUpdateVolume();
}

void recompute_digifx_level(ushort vol) {
    sfx_on = (vol != 0);
    curr_sfx_vol = QVAR_TO_VOLUME(vol);
    if (sfx_on) {
        // play a sample (if not alreay playing)
        if (!digi_fx_playing(SFX_NEAR_1, NULL))
            play_digi_fx(SFX_NEAR_1, 1);
        // update volume (main loop is not running at this point)
        sound_frame_update();
    } else {
        audiolog_stop();
        stop_digi_fx();
    }
}

void recompute_audiolog_level(ushort vol) {
    curr_alog_vol = QVAR_TO_VOLUME(vol);
    sound_frame_update();
}

#pragma disable_message(202)
void digi_toggle_deal(uchar offon) {
    int vol;
    vol = (sfx_on) ? 100 : 0;
    recompute_digifx_level(vol);
    QUESTVAR_SET(SFX_VOLUME_QVAR, vol);
}

void audiolog_dealfunc(short val) {
    if (!val)
        audiolog_stop();
    QUESTVAR_SET(ALOG_OPT_QVAR, audiolog_setting);
}

#pragma enable_message(202)

void sound_screen_init(void) {
    LGRect r;

    clear_obuttons();
    opanel_screen_begin(sound_screen_init, wrapper_init, PAGE_AUDIO, AUDIO_BUTTON);

    // one bar per row, each the full width of the page
    standard_slider_rect(&r, 0);
    r.lr.x += 2 * OPANEL_SLOT_W; // spans three slots
    // the bars hold quest variables, a volume's square over 100 (VOLUME_TO_QVAR); each
    // one's default, 100, is its end (the music's plays as loud as MUSIC_VOLUME_FULL)
    if (music_card) {
        slider_init(0, REF_STR_MusicText, sizeof(ushort), TRUE, &player_struct.questvars[MUSIC_VOLUME_QVAR], 100,
                    100, recompute_music_level, &r);
    } else {
        standard_button_rect(&r, 0);
        r.lr.x += 2 * OPANEL_SLOT_W;
        textwidget_init(0, BUTTON_COLOR, REF_STR_MusicFeedbackText + 2, &r);
    }

    if (digi_gain) {
        standard_slider_rect(&r, 3);
        r.lr.x += 2 * OPANEL_SLOT_W;
        slider_init(1, REF_STR_MusicText + 1, sizeof(ushort), FALSE, &player_struct.questvars[SFX_VOLUME_QVAR], 100,
                    100, recompute_digifx_level, &r);
    } else {
        standard_button_rect(&r, 3);
        multi_init(1, get_temp_string(REF_STR_MusicText + 1)[0], REF_STR_MusicText + 1, REF_STR_OffonText,
                   REF_STR_MusicFeedbackText + 5, sizeof(sfx_on), &sfx_on, 2, digi_toggle_deal, &r);
    }

    standard_slider_rect(&r, 6);
    r.lr.x += 2 * OPANEL_SLOT_W;
    slider_init(2, REF_STR_MusicText + 4, sizeof(ushort), FALSE, &player_struct.questvars[ALOG_VOLUME_QVAR], 100,
                100, recompute_audiolog_level, &r);

    // FIXME: Cannot pass a keycode with modifier flags as uchar
    keywidget_init(QUIT_BUTTON, /*KB_FLAG_ALT |*/ 'x', wrapper_pushbutton_func);

    opanel_redraw(TRUE);
}

    //
    // THE OPTIONS SCREEN: Initialization, update funcs
    //

    /*void gamma_dealfunc(ushort gamma_qvar)
    {
       fix gamma;

    //   gamma=FIX_UNIT-fix_make(0,gamma_qvar);
    //   gamma=fix_mul(gamma,gamma)+(FIX_UNIT/2);
       gamma=QVAR_TO_GAMMA(gamma_qvar);
       gr_set_gamma_pal(0,256,gamma);
    }*/

void language_change(uchar lang) {
    extern int string_res_file, mfdart_res_file;
    extern char *mfdart_files[];
    extern char *language_files[];

    ResCloseFile(string_res_file);
    resimage_release_all(mfdart_res_file);
    ResCloseFile(mfdart_res_file);

    mfdart_res_file = ResOpenFile(mfdart_files[lang]);
    if (mfdart_res_file < 0)
        critical_error(CRITERR_RES | 2);
    resimage_hold_all(mfdart_res_file);

    string_res_file = ResOpenFile(language_files[lang]);
    if (string_res_file < 0)
        critical_error(CRITERR_RES | 0);

    QUESTVAR_SET(LANGUAGE_QVAR, lang);

    // in case we got here from interpret_qvars, and thus
    // haven't set this yet
    which_lang = lang;
    audiolog_open_files(); // this language's, not at the first log

    invent_language_change();
    mfd_language_change();
    side_icon_language_change();
    // free_options_cursor();
    make_options_cursor();
}

void language_dealfunc(uchar lang) {
    language_change(lang);

    render_run();
    opanel_redraw(FALSE);
    redraw_paused = TRUE; // render_run() painted over "PAUSED"
}

// The double-click bar (0 to USHRT_MAX) to one of the UI's two timings, in
// ticks of 1/280 s: the wait before a single click is acted on
// (uiDoubleClickDelay, counted in fives) and how long a first click is
// remembered after its release (uiDoubleClickTime). The bar's default
// (DCLICK_DEFAULT) gives the timing the game has always started with; its
// left end half of it, its right end three times.
static ushort dclick_scale(ushort at_default, ushort bar) {
    if (bar <= DCLICK_DEFAULT)
        return at_default / 2 + (ushort)((ulong)(at_default - at_default / 2) * bar / DCLICK_DEFAULT);
    return at_default + (ushort)(2UL * at_default * (bar - DCLICK_DEFAULT) / (USHRT_MAX - DCLICK_DEFAULT));
}

void dclick_dealfunc(ushort bar) {
    uiDoubleClickDelay = dclick_scale(8, bar); // 0.14 s at the default
    uiDoubleClickTime = dclick_scale(45, bar); // 0.16 s
}

#pragma disable_message(202)
void olh_dealfunc(uchar olh) {
    toggle_olh_func(0, 0, 0);
}
#pragma enable_message(202)

// draw or erase the cursor right away (see VitaMenuCursorHidden() in sdl_events.c)
static void cursor_dealfunc(uchar unused) {
    uiHideMouse(NULL);
    uiShowMouse(NULL);
    (void)unused;
}

void input_screen_init(void) {
    LGRect r;
    char *keys;

    keys = get_temp_string(REF_STR_KeyEquivs1);
    clear_obuttons();
    opanel_screen_begin(input_screen_init, wrapper_init, PAGE_INPUT, INPUT_BUTTON);

    // (no Mouselook: a hidden setting, "invert-mousey" in the prefs file)

    // row 1: the switches
    standard_button_rect(&r, 0);
    multi_init(0, keys[3], REF_STR_GyroAiming, REF_STR_GyroOff, ID_NULL,
               sizeof(gShockPrefs.gyroAiming), &gShockPrefs.gyroAiming, 2, NULL, &r);

    // the cursor in menus
    standard_button_rect(&r, 1);
    multi_init(1, keys[1], REF_STR_Cursor, REF_STR_GyroOff, ID_NULL,
               sizeof(gShockPrefs.showCursor), &gShockPrefs.showCursor, 2, cursor_dealfunc, &r);

    standard_button_rect(&r, 2);
    multi_init(2, keys[0], REF_STR_OptionsText + 0, REF_STR_OffonText, REF_STR_PopupCursFeedback, sizeof(popup_cursors),
               &popup_cursors, 2, NULL, &r);

    // row 2: the bars
    // (the defaults are those of ResetDefaults in Prefs.c)
    standard_slider_rect(&r, 3);
    slider_init(3, REF_STR_GyroLookSpeed, sizeof(ushort), FALSE, &gShockPrefs.gyroAimingSpeed, 15, 5, NULL, &r);

    standard_slider_rect(&r, 4);
    slider_init(4, REF_STR_ControllerLookSpeed, sizeof(ushort), FALSE, &gShockPrefs.controllerAimingSpeed, 25, 10,
                NULL, &r);

    standard_slider_rect(&r, 5);
    slider_init(5, REF_STR_DoubleClick, sizeof(ushort), FALSE, &gShockPrefs.goDoubleClick, USHRT_MAX, DCLICK_DEFAULT,
                dclick_dealfunc, &r);

    // FIXME: Cannot pass a keycode with modifier flags as uchar
    keywidget_init(QUIT_BUTTON, /*KB_FLAG_ALT |*/ 'x', wrapper_pushbutton_func);

    opanel_redraw(TRUE);
}

//gamma param not used here; see SetSDLPalette() in Shock.c
void gamma_slider_dealfunc(ushort gamma_qvar) {
    gr_set_gamma_pal(0, 256, 0);

    uiHideMouse(NULL);
    opanel_render_view();
    if (full_game_3d)
        opanel_redraw(FALSE);
    uiShowMouse(NULL);
}

void options_screen_init(void) {
    LGRect r;
    char *keys;

    keys = get_temp_string(REF_STR_KeyEquivs2);
    clear_obuttons();
    opanel_screen_begin(options_screen_init, wrapper_init, PAGE_OPTIONS, OPTIONS_BUTTON);

    // olh_temp=(QUESTBIT_GET(OLH_QBIT)==0);

    olh_temp = olh_active;

    // row 1: how logs and e-mails are given, and the language
    // Messages: text, speech or both
    standard_button_rect(&r, 0);
    multi_init(0, tolower(get_temp_string(REF_STR_MusicText + 3)[0]), REF_STR_MusicText + 3, REF_STR_AudiologState,
               ID_NULL, sizeof(audiolog_setting), &audiolog_setting, 3, audiolog_dealfunc, &r);

    standard_button_rect(&r, 1);
    multi_init(1, keys[0], REF_STR_OptionsText + 2, REF_STR_TerseText, REF_STR_TerseFeedback,
               sizeof(gShockPrefs.goMsgLength), &(gShockPrefs.goMsgLength), 2, NULL, &r);

    standard_button_rect(&r, 2);
    multi_init(2, keys[4], REF_STR_Language, REF_STR_Languages, ID_NULL, sizeof(which_lang), &which_lang, 3,
               language_dealfunc, &r);

    // row 2: the screen, and auto-play
    standard_button_rect(&r, 3);
    multi_init(3, keys[2], REF_STR_OnlineHelp, REF_STR_OffonText, ID_NULL, sizeof(olh_temp), &olh_temp, 2,
               olh_dealfunc, &r);

    standard_slider_rect(&r, 4);
    slider_init(4, REF_STR_OptionsText + 3, sizeof(ushort), TRUE, &(gShockPrefs.doGamma), 100, 29,
                gamma_slider_dealfunc, &r);

    // a new e-mail or log plays on arrival (see select_email in email.c)
    standard_button_rect(&r, 5);
    multi_init(5, tolower(get_temp_string(REF_STR_AutoplayLogs)[0]), REF_STR_AutoplayLogs, REF_STR_OffonText, ID_NULL,
               sizeof(gShockPrefs.goAutoplayLogs), &gShockPrefs.goAutoplayLogs, 2, NULL, &r);

    // row 3: a save is offered "Save N (floor)" as its name (see save_name_template)
    standard_button_rect(&r, 6);
    multi_init(6, tolower(get_temp_string(REF_STR_SaveTemplate)[0]), REF_STR_SaveTemplate, REF_STR_OffonText, ID_NULL,
               sizeof(gShockPrefs.goSaveTemplate), &gShockPrefs.goSaveTemplate, 2, NULL, &r);

    // FIXME: Cannot pass a keycode with modifier flags as uchar
    keywidget_init(QUIT_BUTTON, /*KB_FLAG_ALT |*/ 'x', wrapper_pushbutton_func);

    opanel_redraw(TRUE);
}

#ifdef VITA_PROFILE
// The profile build's page: what it profiles, and whether two variants take
// turns. vprof.c takes them between two of its 1 s windows; they are saved
// with the other settings when the panel closes (docs/PROFILING.md).
void profiler_screen_init(void) {
    LGRect r;

    clear_obuttons();
    opanel_screen_begin(profiler_screen_init, wrapper_init, PAGE_PROFILER, PROFILER_BUTTON);

    standard_button_rect(&r, 0);
    multi_init(0, tolower(get_temp_string(REF_STR_Profile)[0]), REF_STR_Profile, REF_STR_ProfileTimings, ID_NULL,
               sizeof(gShockPrefs.profChecks), &gShockPrefs.profChecks, 2, NULL, &r);

    standard_button_rect(&r, 1);
    multi_init(1, tolower(get_temp_string(REF_STR_Variants)[0]), REF_STR_Variants, REF_STR_VariantsOne, ID_NULL,
               sizeof(gShockPrefs.profAlternate), &gShockPrefs.profAlternate, 2, NULL, &r);

    // FIXME: Cannot pass a keycode with modifier flags as uchar
    keywidget_init(QUIT_BUTTON, /*KB_FLAG_ALT |*/ 'x', wrapper_pushbutton_func);

    opanel_redraw(TRUE);
}
#endif

#pragma disable_message(202)
uchar wrapper_options_func(ushort keycode, uint32_t context, intptr_t data) {
    wrapper_start(wrapper_init);
    return (OK);
}
#pragma enable_message(202);

//
// THE LOAD GAME SCREEN: Initialization, update funcs
//

#pragma disable_message(202)
void load_dealfunc(uchar butid, uchar index) {
    begin_wait();
    Poke_SaveName(index);
    // Spew(DSRC_EDITOR_Save,("attempting to load from %s\n",save_game_name));

    if (load_game(save_game_name) != OK) {
        WARN("%s: Load game failed!", __FUNCTION__);
    } else {
        INFO("Game %d loaded!", index);
        // Spew(DSRC_EDITOR_Restore,("Game %d loaded!\n",index));
    }
    end_wait();
    // spoof_mouse_event();
    wrapper_panel_close(TRUE);
}

// the slot waiting for the answer to "Load this save?"; -1 once answered
static char load_verify_slot = -1;

static void load_verify_yes(uchar butid) {
    message_info("");
    load_dealfunc(butid, load_verify_slot);
    load_verify_slot = -1;
}

// No: back to the slots, on the one chosen
static uchar load_verify_no(uchar butid) {
    opanel_go_back();
    return TRUE;
}

static void load_slot_chosen(uchar butid, uchar index) {
    load_verify_slot = index;
    verify_screen_init(load_verify_yes, load_verify_no);
    message_info(get_temp_string(REF_STR_LoadConfirm));
}
#pragma enable_message(202)

void load_screen_init(void) {
    extern uchar valid_save;

    clear_obuttons();
    if (opanel_screen_begin(load_screen_init, wrapper_init, PAGE_LOAD, LOAD_BUTTON))
        string_message_info(REF_STR_LoadSlot);

    textlist_init(0, *comments, NUM_SAVE_SLOTS, SAVE_COMMENT_LEN, FALSE, 0, valid_save, valid_save, REF_STR_UnusedSave,
                  BUTTON_COLOR, WHITE, BUTTON_COLOR + 2, 0, load_slot_chosen, NULL);
    if (load_verify_slot >= 0) { // back from the confirmation: the chosen slot stays current
        OButtons[0].user.textlist_st.currstring = load_verify_slot;
        load_verify_slot = -1;
    }

    // FIXME: Cannot pass a keycode with modifier flags as uchar
    keywidget_init(QUIT_BUTTON, /*KB_FLAG_ALT |*/ 'x', wrapper_pushbutton_func);

    opanel_redraw(TRUE);
}

//
// THE SAVE GAME SCREEN: Initialization, update funcs
//

// the slot whose save just failed: it stays current on the slots shown again
static char save_failed_slot = -1;

// a name with something to see in it: not empty, not only spaces
static uchar save_name_shows(const char *name) {
    for (; *name != '\0'; name++)
        if (*name != ' ')
            return TRUE;
    return FALSE;
}

void save_dealfunc(uchar butid, uchar index) {
    opt_textlist_state *st = &OButtons[butid].user.textlist_st;

    // No save without a name (an empty slot whose keyboard was closed
    // unchanged would be saved under its own, ""): the keyboard again, as
    // the first × opens it, on the name typed over if only spaces were
    if (!save_name_shows(comments[index])) {
        textlist_cleanup(st);
        opanel_save_armed_line = index;
        textlist_keyboard(st, index);
        string_message_info(st->selectprompt);
        textlist_select_line(st, butid, index, FALSE);
        return;
    }

    // No, or a save that fails, puts back the name kept aside: the one typed
    // over, or this one if none was (× saves a slot under its name without any
    // typing)
    if (st->index < 0 || st->currstring != index)
        strcpy(comments[NUM_SAVE_SLOTS], comments[index]);
    if (!ObjSysOkay()) {
        string_message_info(REF_STR_ObjSysBad);
        savegame_verify = index;
        verify_screen_init(save_verify_pushbutton_handler, save_verify_slorker);
    } else {
        message_info("");
        do_savegame_guts(index);
    }
}

void save_screen_init(void) {
    extern uchar valid_save;

    clear_obuttons();
    if (opanel_screen_begin(save_screen_init, wrapper_init, PAGE_SAVE, SAVE_BUTTON))
        string_message_info(REF_STR_SaveSlot);

    textlist_init(0, *comments, NUM_SAVE_SLOTS, SAVE_COMMENT_LEN, TRUE, 0xFFFF, 0xFFFF, valid_save, REF_STR_UnusedSave,
                  BUTTON_COLOR, WHITE, BUTTON_COLOR + 2, REF_STR_EnterSaveString, save_dealfunc, NULL);
    if (save_failed_slot >= 0) { // back from a failed save: its slot stays current
        OButtons[0].user.textlist_st.currstring = save_failed_slot;
        save_failed_slot = -1;
    }

    // FIXME: Cannot pass a keycode with modifier flags as uchar
    keywidget_init(QUIT_BUTTON, /*KB_FLAG_ALT |*/ 'x', wrapper_pushbutton_func);

    opanel_redraw(TRUE);
}

void wrapper_start(void (*init)(void)) {
    if (wrapper_panel_on)
        return;
    inv_last_page = inventory_page;
    if (!game_paused)
        pause_game_func(0, 0, 0);
    if (!full_game_3d)
        message_info("");
    inventory_page = -1;
    wrapper_panel_on = TRUE;
    suspend_game_time();
    opt_font = ResLock(OPTIONS_FONT);
    OButtons = (opt_button *)(_offscreen_mfd.bm.bits);
    fv = full_visible;
    full_visible = 0;
    render_run(); //move here to fix ghost mouse cursor
    uiHideMouse(NULL);
    if (full_game_3d) {
        uchar old_over = gr2ss_override;
        gr_push_canvas(grd_screen_canvas);
        gr2ss_override = OVERRIDE_ALL;
        ss_get_bitmap(&inv_view360_canvas.bm, GAME_MESSAGE_X, GAME_MESSAGE_Y);
        gr2ss_override = old_over;
        gr_pop_canvas();
    } else
        inventory_clear();
    uiShowMouse(NULL);
    uiInstallRegionHandler(inventory_region, UI_EVENT_MOUSE | UI_EVENT_MOUSE_MOVE, opanel_mouse_handler, 0,
                           &wrap_id);
    uiInstallRegionHandler(inventory_region, UI_EVENT_KBD_COOKED, opanel_kb_handler, 0, &wrap_key_id);
    uiGrabFocus(inventory_region, UI_EVENT_KBD_COOKED | UI_EVENT_MOUSE);
    region_set_invisible(inventory_region, FALSE);
    reset_input_system();
    init();
}

#define NEEDED_DISKSPACE 630000
errtype check_free_diskspace(int *needed) {
    /*struct diskfree_t freespace;
    _dos_getdiskfree(0, &freespace);
    if (freespace.avail_clusters * freespace.sectors_per_cluster * freespace.bytes_per_sector < NEEDED_DISKSPACE)
    {
       *needed = NEEDED_DISKSPACE - (freespace.avail_clusters * freespace.sectors_per_cluster *
    freespace.bytes_per_sector); return(ERR_NOMEM);
    }
    *needed = 0;*/
    return (OK);
}

// What a save holds back: the PS button, the quick menu and the power menu,
// whose LiveArea could close the game in the middle of it. (A short press of
// power still suspends: file_replace keeps the slot whole then.)
#define SAVE_SHELL_LOCK \
    (SCE_SHELL_UTIL_LOCK_TYPE_PS_BTN | SCE_SHELL_UTIL_LOCK_TYPE_QUICK_MENU | SCE_SHELL_UTIL_LOCK_TYPE_POWEROFF_MENU)

// The system's box when a save fails, in UTF-8 as it wants (the game's own
// REF_STR_SaveGameFail has its font's codes for accents). "Not altered" holds
// but for a last rename that failed: then the slot gets the new save, whole,
// at the next save or start (see filecopy.h), and still nothing is lost.
static const char *const save_failed_text[3] = {
    "The game couldn't be saved.\n\n"
    "Check that the memory card isn't full, then try again. Existing saves have not been altered.",
    "Impossible de sauvegarder la partie.\n\n"
    "Vérifiez que la carte mémoire n'est pas pleine, puis réessayez. Les sauvegardes existantes n'ont pas été "
    "modifiées.",
    "Das Spiel konnte nicht gespeichert werden.\n\n"
    "Prüfen Sie, ob die Speicherkarte voll ist, und versuchen Sie es erneut. Vorhandene Spielstände wurden nicht "
    "verändert.",
};

errtype do_savegame_guts(uchar slot) {
    extern uchar valid_save;
    errtype retval = OK;

    begin_wait();
    if (sceShellUtilLock(SAVE_SHELL_LOCK) < 0)
        WARN("%s: sceShellUtilLock failed, saving anyway", __FUNCTION__);
    if (!(valid_save & (1 << slot))) {
        int needed;
        //      char buf1[128],buf2[128];
        if (check_free_diskspace(&needed) == ERR_NOMEM) {
            //         lg_sprintf(buf2, get_string(REF_STR_InsufficientDisk, buf1, 128), needed);
            string_message_info(REF_STR_InsufficientDisk);
            retval = ERR_NOMEM;
        }
    }
    if (retval == OK) {
        Poke_SaveName(slot);
        if (save_game(save_game_name, comments[slot]) != OK) {
            ERROR("Save game failed!");
            // the slot keeps its game (see file_replace), and so its name
            strcpy(comments[slot], comments[NUM_SAVE_SLOTS]);
            retval = ERR_NOEFFECT;
            if (access(save_game_name, F_OK) != 0)
                valid_save &= ~(1 << slot);
            save_failed_slot = slot;
        } else
            // Spew(DSRC_EDITOR_Save, ("Game %d saved!\n", slot));
            if (retval == OK)
            valid_save |= 1 << slot;
    }
    sceShellUtilUnlock(SAVE_SHELL_LOCK);
    end_wait();
    // spoof_mouse_event();
    if (retval == OK)
        wrapper_panel_close(TRUE);
    else if (save_failed_slot >= 0) {
        // the slots again, for another try (from the object system's
        // confirmation too), and why, over them
        save_screen_init();
        VitaAlert(save_failed_text[(which_lang >= 0 && which_lang < 3) ? which_lang : 0]);
    }
    return (retval);
}

    //#endif // NOT_YET

#pragma disable_message(202)
uchar wrapper_region_mouse_handler(uiEvent *ev, LGRegion *r, intptr_t data) {
    /*if (global_fullmap->cyber)
    {
       uiSetRegionDefaultCursor(r,NULL);
       return FALSE;
    }
    else*/

    uiSetRegionDefaultCursor(r, &option_cursor);

    if (ev->mouse_data.action & MOUSE_DOWN) {
        wrapper_options_func(0, 0, TRUE);
        return TRUE;
    }
    return FALSE;
}
#pragma enable_message(202)

errtype make_options_cursor(void) {
    char *s;
    short w, h;
    LGPoint hot = {0, 0};
    grs_canvas cursor_canv;
    short orig_w;
    extern uchar svga_options_cursor_bits[];
    uchar old_over = gr2ss_override;
    gr2ss_override = OVERRIDE_ALL;

    orig_w = w = res_bm_width(REF_IMG_bmOptionCursor);
    h = res_bm_height(REF_IMG_bmOptionCursor);
    ss_point_convert(&w, &h, FALSE);
    gr_init_bm(&option_cursor_bmap, svga_options_cursor_bits, BMT_FLAT8, BMF_TRANS, w, h);
    gr_make_canvas(&option_cursor_bmap, &cursor_canv);
    gr_push_canvas(&cursor_canv);
    gr_clear(0);
    s = get_temp_string(REF_STR_ClickForOptions);
    gr_set_font(ResLock(OPTIONS_FONT));
    gr_string_wrap(s, orig_w - 3);
    gr_string_size(s, &w, &h);
    gr_set_fcolor(0xB8);
    ss_rect(1, 1, w + 2, h + 2);
    gr_set_fcolor(0xD3);
    ss_string(s, 2, 1);
    gr_font_string_unwrap(s);
    uiMakeBitmapCursor(&option_cursor, &option_cursor_bmap, hot);
    gr_pop_canvas();
    ResUnlock(OPTIONS_FONT);
    cursor_loaded = TRUE;
    gr2ss_override = old_over;

    return OK;
}

/*void free_options_cursor(void)
{
#ifndef SVGA_SUPPORT
   if(cursor_loaded)
      Free(option_cursor_bmap.bits);
#endif
}*/

errtype wrapper_create_mouse_region(LGRegion *root) {
    // no "Click for Options" corner: START opens the options, and the cursor stuck
    // against the top-left screen edge would keep showing it
    (void)root;
    return OK;
}

//#ifdef NOT_YET //
#pragma disable_message(202)
uchar saveload_hotkey_func(ushort keycode, uint32_t context, intptr_t data) {
    if ((!data) && (!can_save()))
        return (TRUE);
    wrapper_start(data ? load_screen_init : save_screen_init);
    return (TRUE);
}

uchar demo_quit_func(ushort keycode, uint32_t context, intptr_t data) {
    wrapper_start(quit_verify_init);
    message_info(get_temp_string(REF_STR_QuitConfirm));
    return (TRUE);
}
#pragma enable_message(202)

//#endif // NOT_YET
