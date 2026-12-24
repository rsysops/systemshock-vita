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
 * $Source: r:/prj/cit/src/RCS/tools.c $
 * $Revision: 1.94 $
 * $Author: dc $
 * $Date: 1994/11/25 16:58:28 $
 */

// Source code from random useful tools and utilities

#include <string.h>
#include <ctype.h>
#include <SDL.h>

#include "criterr.h"
#include "gr2ss.h"
#include "tools.h"
#include "mainloop.h"
#include "gamescr.h"
#include "musicai.h"
#include "colors.h"
#include "gamestrn.h"
#include "invdims.h"
#include "fullscrn.h"
#include "hud.h"
#include "canvchek.h"
#include "palfx.h"
#include "player.h"
#include "faketime.h"
#include "cit2d.h"

#include "Shock.h"
#include "VitaGpu.h"
#include "hudkeep.h"
#include "Prefs.h"
#include "vprof.h"

//------------
//  PROTOTYPES
//------------
void Rect_gr_rect(LGRect *r);
void Rect_gr_box(LGRect *r);
char *itoa_2_10(char *s, int val);

int str_to_hex(char val) {
    int retval = 0;
    if ((val >= '0') && (val <= '9'))
        retval = val - '0';
    else if ((val >= 'A') && (val <= 'F'))
        retval = 10 + val - 'A';
    else if ((val >= 'a') && (val <= 'f'))
        retval = 10 + val - 'a';
    return (retval);
}

void strtoupper(char *text) {
    for (; *text; text++) {
        if (islower(*text))
            (*text) += 'A' - 'a';
    }
}

uchar shadow_scale = TRUE;
void draw_shadowed_string(char *s, short x, short y, uchar shadow) {
    LGPoint npt;
    ubyte color = gr_get_fcolor();
    npt.x = x;
    npt.y = y;
    if (shadow && FONT_IS_MONO(gr_get_font())) // draw a black box
    {
        extern char convert_use_mode;
        VPROF_MARK_BEGIN(VPROF_OUTLINED);
        if ((convert_use_mode > 0) && (perform_svga_conversion(OVERRIDE_FONT))) {
            if (shadow_scale)
                ss_point_convert(&(npt.x), &(npt.y), FALSE);
            // the same nine draws, kept as a picture from one frame to the next
            if (hudkeep_outlined(s, npt.x, npt.y, shadow)) {
                VPROF_MARK_END(VPROF_OUTLINED);
                return;
            }
            gr_set_fcolor(shadow);
            ss_scale_string(s, npt.x - 1, npt.y - 1);
            ss_scale_string(s, npt.x, npt.y - 1);
            ss_scale_string(s, npt.x + 1, npt.y - 1);
            ss_scale_string(s, npt.x, npt.y + 1);
            ss_scale_string(s, npt.x - 1, npt.y + 1);
            ss_scale_string(s, npt.x + 1, npt.y + 1);
            ss_scale_string(s, npt.x - 1, npt.y);
            ss_scale_string(s, npt.x + 1, npt.y);
            gr_set_fcolor(color);
            ss_scale_string(s, npt.x, npt.y);
        } else
        {
            gr_set_fcolor(shadow);
            gr_string(s, npt.x - 1, npt.y - 1);
            gr_string(s, npt.x, npt.y - 1);
            gr_string(s, npt.x + 1, npt.y - 1);
            gr_string(s, npt.x, npt.y + 1);
            gr_string(s, npt.x - 1, npt.y + 1);
            gr_string(s, npt.x + 1, npt.y + 1);
            gr_string(s, npt.x - 1, npt.y);
            gr_string(s, npt.x + 1, npt.y);
            gr_set_fcolor(color);
            gr_string(s, npt.x, npt.y);
        }
        VPROF_MARK_END(VPROF_OUTLINED);
    } else {
        gr_set_fcolor(color);
        //      gr_string(s,npt.x,npt.y);
        ss_string(s, npt.x, npt.y);
    }
}

void draw_hires_resource_bm(Ref id, int x, int y) {
    FrameDesc *f = RefLock(id);
    if (f == NULL)
        critical_error(CRITERR_MEM | 9);
    gr_bitmap(&f->bm, x, y);
    RefUnlock(id);
}

errtype draw_raw_res_bm_temp(Ref id, int x, int y) {
    FrameDesc *f = RefLock(id);
    if (f == NULL) {
	return ERR_FREAD;
    }
    ss_bitmap(&f->bm, x, y);
    RefUnlock(id);
    return OK;
}

errtype draw_raw_resource_bm(Ref id, int x, int y) {
    FrameDesc *f;

    f = RefLock(id);
    if (f == NULL)
        critical_error(CRITERR_MEM | 9);
    ss_bitmap(&f->bm, x, y);
    RefUnlock(id);
    return (OK);
}

errtype draw_res_bm_core(Ref id, int x, int y, uchar scale) {
    FrameDesc *f;
    LGRect mouse_rect;

    f = RefLock(id);
    if (f == NULL)
        critical_error(CRITERR_MEM | 9);
    mouse_rect.ul.x = x;
    mouse_rect.ul.y = y;
    mouse_rect.lr.x = x + f->bm.w;
    mouse_rect.lr.y = y + f->bm.h;

    // Set the palette right, if one is provided....
    if (is_onscreen())
        uiHideMouse(&mouse_rect);
    if (scale)
        ss_bitmap(&f->bm, x, y);
    else
        ss_noscale_bitmap(&f->bm, x, y);
    if (is_onscreen())
        uiShowMouse(&mouse_rect);
    RefUnlock(id);
    return (OK);
}

errtype draw_res_bm(Ref id, int x, int y) { return (draw_res_bm_core(id, x, y, TRUE)); }

// Note, does no mouse code!
errtype draw_full_res_bm(Ref id, int x, int y, uchar fade_in) {
    FrameDesc *f;
    short *temp_pall = NULL;
    byte pal_id;

    f = RefLock(id);
    if (f == NULL)
        critical_error(CRITERR_MEM | 9);

    // Set the palette right, if one is provided....
    if (f->pallOff) {
	// FIXME nasty hack to get at the private palette; the private palette
	// is an offset from the start of the raw on-disc resource, so it
	// includes the (raw) reftable as well as any previous ref entries.
	RefTable *prt = (RefTable *)ResGet(REFID(id));
	// Raw reftable size
        size_t tabsize = sizeof(RefIndex) + (prt->numRefs+1) * sizeof(uint32_t);
        temp_pall = (short *)((uchar *)prt->raw_data - tabsize + f->pallOff);
        gr_set_pal(*temp_pall, *(temp_pall + 1), (uchar *)(temp_pall + 2));
    }

    if (fade_in && temp_pall != NULL) {
        pal_id = palfx_start_fade_up((uchar *)(temp_pall + 2));
    }

    f->bm.bits = (uchar *)(f + 1);
    ss_bitmap(&f->bm, x, y); // KLC  ss_bitmap(&f->bm, x, y);
    RefUnlock(id);
    if (fade_in && temp_pall != NULL)
        finish_pal_effect(pal_id);
    ResDrop(REFID(id));
    return (OK);
}

int res_bm_width(Ref id) {
    FrameDesc *f;
    int n;

    f = RefLock(id);
    if (f == NULL)
        critical_error(CRITERR_MEM | 9);
    n = f->bm.w;
    RefUnlock(id);
    return (n);
}

int res_bm_height(Ref id) {
    FrameDesc *f;
    int n;

    f = RefLock(id);
    if (f == NULL)
        critical_error(CRITERR_MEM | 9);
    n = f->bm.h;
    RefUnlock(id);
    return (n);
}

errtype res_draw_text_shadowed(Id id, char *text, int x, int y, uchar shadow) {
    gr_set_font(ResLock(id));
    draw_shadowed_string(text, x, y, shadow);
    ResUnlock(id);
    return (OK);
}

errtype res_draw_string(Id font, int strid, int x, int y) { return res_draw_text(font, get_temp_string(strid), x, y); }

// have some god damn parameters
// xc,yc is position, usually text center
// w.h. is rectangle wid+hgt, note <0 means that the x|yc is the upper left, not the center
// shad is how much to shade down color (-1 is no shadow)
// col is color of rectangle and text
void text_button(char *text, int xc, int yc, int col, int shad, int w, int h) {
    int ux, uy;
    short tw, th;

    gr_string_size(text, &tw, &th);

    // do wacked out conversionitis
    if (w < 0) {
        ux = xc;
        w = -w;
        xc = ux + (w >> 1);
    } else
        ux = xc - (w >> 1);
    if (h < 0) {
        uy = yc;
        h = -h;
        yc = uy + (h >> 1);
    } else
        uy = yc - (h >> 1);

    // two rectangles...
    gr_set_fcolor(col);
    ss_rect(ux, uy, ux + w, uy + h);
    if (shad >= 0) {
        gr_set_fcolor(col + shad);
        ss_rect(ux + 1, uy + 1, ux + w - 1, uy + h - 1);
        gr_set_fcolor(col);
    }
    // some text, eh?
    ss_string(text, xc - (tw >> 1), yc - (th >> 1));
}

void Rect_gr_rect(LGRect *r) { ss_rect(r->ul.x, r->ul.y, r->lr.x, r->lr.y); }

// ring filling the logical square x,y,size, one logical pixel thick; plotted per screen pixel,
// since a circle this small drawn with lines reads as a square
static void pad_glyph_ring(short x, short y, short size) {
    int x0 = x, y0 = y, x1 = x + size, y1 = y + size; // screen rect, lr exclusive
    int d, t, cx2, cy2, px, py;
    long color = gr_get_fcolor();

    if (perform_svga_conversion(OVERRIDE_SCALE)) {
        x0 = SCONV_X(x);
        y0 = SCONV_Y(y);
        x1 = SCONV_X(x + size);
        y1 = SCONV_Y(y + size);
    }
    d = (x1 - x0 < y1 - y0) ? x1 - x0 : y1 - y0; // diameter
    t = (d / size > 1) ? d / size : 1;            // one logical pixel
    cx2 = x0 + x1 - 1;                            // doubled centre
    cy2 = y0 + y1 - 1;
    for (py = y0; py < y1; py++)
        for (px = x0; px < x1; px++) {
            int dx = 2 * px - cx2, dy = 2 * py - cy2, r2 = dx * dx + dy * dy;
            if (r2 <= d * d && r2 >= (d - 2 * t) * (d - 2 * t))
                gr_set_pixel(color, px, py);
        }
}

// pill filling the logical rect x,y,w,h, one logical pixel thick, its ends half circles as
// high as it is; plotted per screen pixel like the ring, for the same reason
static void pad_glyph_pill(short x, short y, short w, short h) {
    int x0 = x, y0 = y, x1 = x + w, y1 = y + h; // screen rect, lr exclusive
    int d, t, cy2, left2, right2, px, py;
    long color = gr_get_fcolor();

    if (perform_svga_conversion(OVERRIDE_SCALE)) {
        x0 = SCONV_X(x);
        y0 = SCONV_Y(y);
        x1 = SCONV_X(x + w);
        y1 = SCONV_Y(y + h);
    }
    d = y1 - y0;                       // the ends' diameter
    t = (d / h > 1) ? d / h : 1;       // one logical pixel
    cy2 = y0 + y1 - 1;                 // doubled centre line
    left2 = 2 * x0 + d - 1;            // and doubled centres of the ends
    right2 = 2 * x1 - d - 1;
    for (py = y0; py < y1; py++)
        for (px = x0; px < x1; px++) {
            // distance to the segment between the ends' centres
            int dx = 2 * px, dy = 2 * py - cy2, r2;

            dx = dx < left2 ? dx - left2 : dx > right2 ? dx - right2 : 0;
            r2 = dx * dx + dy * dy;
            if (r2 <= d * d && r2 >= (d - 2 * t) * (d - 2 * t))
                gr_set_pixel(color, px, py);
        }
}

// outline of a pad button in the current colour, size x size at x,y: 'x' cross, 'o' circle,
// 't' triangle, 's' square; 'e' select, a pill twice as wide and two thirds as high, in the
// middle of the row; '^' 'v' '<' '>' the D-pad's arrows. Lines are one
// logical pixel thick, so they scale like the rest.
void draw_pad_glyph(char button, short x, short y, short size) {
    short r = x + size - 1, b = y + size - 1;

    switch (button) {
    case 'x':
        ss_thick_int_line(x, y, r, b);
        ss_thick_int_line(r, y, x, b);
        break;
    case 'o':
        pad_glyph_ring(x, y, size);
        break;
    case 't':
        ss_thick_int_line(x + size / 2, y, x, b);
        ss_thick_int_line(x + size / 2, y, r, b);
        ss_thick_int_line(x, b, r, b);
        break;
    case 's':
        ss_thick_int_line(x, y, r, y);
        ss_thick_int_line(r, y, r, b);
        ss_thick_int_line(x, b, r, b);
        ss_thick_int_line(x, y, x, b);
        break;
    case 'e': {
        short h = (2 * size / 3 > 3) ? 2 * size / 3 : 3;

        pad_glyph_pill(x, y + (size - h) / 2, 2 * size, h);
        break;
    }
    case '^':
    case 'v': {
        short mx = x + size / 2, my = y + size / 2, tip = button == '^' ? y : b;

        ss_thick_int_line(mx, y, mx, b);
        ss_thick_int_line(mx, tip, x, my);
        ss_thick_int_line(mx, tip, r, my);
        break;
    }
    case '<':
    case '>': {
        short mx = x + size / 2, my = y + size / 2, tip = button == '<' ? x : r;

        ss_thick_int_line(x, my, r, my);
        ss_thick_int_line(tip, my, mx, y);
        ss_thick_int_line(tip, my, mx, b);
        break;
    }
    }
}

void Rect_gr_box(LGRect *r) { ss_box(r->ul.x, r->ul.y, r->lr.x, r->lr.y); }

char *itoa_2_10(char *s, int val) {
    s[0] = '0' + (val / 10);
    s[1] = '0' + (val % 10);
    s[2] = '\0';
    return s;
}

// max 99 hours...
void second_format(int sec_remain, char *s) {
    int c_l;
    if (sec_remain >= 3600) {
        itoa_2_10(s, sec_remain / 3600);
        sec_remain %= 3600;
        c_l = 3;
        s[2] = ':';
    } else
        c_l = 0;
    itoa_2_10(s + c_l, sec_remain / 60);
    s[c_l + 2] = ':';
    sec_remain %= 60;
    itoa_2_10(s + c_l + 3, sec_remain);
    if (s[0] == '0')
        s[0] = ' ';
}

#define FULLSCREEN_MESSAGE_X 125
#define FULLSCREEN_MESSAGE_Y 8

#define MESSAGE_BUFSZ 128

errtype string_message_info(int strnum) {
    char buf[MESSAGE_BUFSZ];
    get_string(strnum, buf, MESSAGE_BUFSZ);
    return message_info(buf);
}

char last_message[128];
ulong message_clear_time;

#define MESSAGE_INTERVAL 1200
#define CHAR_SOFTCR 0x01 // soft carriage return (wrapped text)
#define CHAR_SOFTSP 0x02 // soft space (wrapped text)
#define MESSAGE_LEN 80

LGRect msg_rect[2] = {
    {GAME_MESSAGE_X, GAME_MESSAGE_Y, GAME_MESSAGE_X + GAME_MESSAGE_W, GAME_MESSAGE_Y + GAME_MESSAGE_H},
    {FULLSCREEN_MESSAGE_X, FULLSCREEN_MESSAGE_Y, FULLSCREEN_MESSAGE_X + GAME_MESSAGE_W,
     FULLSCREEN_MESSAGE_Y + GAME_MESSAGE_H}};

uchar message_resend = FALSE;
extern uchar game_paused;
extern uchar view360_message_obscured;

// Use the string wrapper's secret characters to delete newlines and double spaces.
void strip_newlines(char *buf) {
    char *s;
    for (s = buf; *s != '\0'; s++) {
        if (*s == '\n')
            *s = CHAR_SOFTSP;
        if (isspace(*s) && isspace(*(s + 1)))
            *s = CHAR_SOFTSP;
    }
}

errtype message_info(const char *info_text) {
    int x, y;
    char buf[MESSAGE_LEN];

    if (info_text != NULL) {
        strncpy(buf, info_text, MESSAGE_LEN);
        strip_newlines(buf);
    } else
        buf[0] = '\0';
    if (_current_loop <= FULLSCREEN_LOOP) {
        short a, b, c, d;
        LGRect *r = &msg_rect[(full_game_3d && !game_paused) ? 1 : 0];

        x = r->ul.x;
        y = r->ul.y;
        if (is_onscreen())
            uiHideMouse(r);
        gr_push_canvas(grd_screen_canvas);
        STORE_CLIP(a, b, c, d);

        ss_safe_set_cliprect(r->ul.x, r->ul.y, r->lr.x, r->lr.y);
        if (!full_game_3d) {
            y += 1;
            if (!view360_message_obscured || game_paused) {
                draw_raw_resource_bm(REF_IMG_bmBlankMessageLine, x, y);
                // draw_hires_resource_bm(REF_IMG_bmBlankMessageLine,
                //										 SCONV_X(x),
                //SCONV_Y(y));
            }
            x += 2;
        } else if (game_paused) {
            extern grs_canvas inv_view360_canvas;
            ss_noscale_bitmap(&inv_view360_canvas.bm, x, y);
            x += 2;
            y += 1;
        }
        if (!message_resend && info_text != last_message && strcmp(last_message, info_text) == 0) {
            message_resend = TRUE;
            message_clear_time = *tmd_ticks + CIT_CYCLE / 10;
            hud_unset(HUD_MSGLINE);
        } else {
            message_resend = FALSE;
            if ((!full_game_3d && !view360_message_obscured) || game_paused) {
                gr_set_fcolor(WHITE);
                res_draw_text_shadowed(RES_tinyTechFont, buf, x, y, full_game_3d);
                hud_unset(HUD_MSGLINE);
            } else if (full_game_3d || view360_message_obscured) {
                if (buf[0] != '\0') {
                    hud_set_time(HUD_MSGLINE, 5 << APPROX_CIT_CYCLE_SHFT);
                }
            }
        }
        RESTORE_CLIP(a, b, c, d);
        gr_pop_canvas();
        if (is_onscreen())
            uiShowMouse(r);
    }
    if (!message_resend && info_text != last_message) {
        message_clear_time = *tmd_ticks + MESSAGE_INTERVAL;
        strcpy(last_message, info_text);
    }
    return (OK);
}

uchar message_clear_on = TRUE;

errtype message_clear_check() {
    // much as I like spews that print every frame.......
    //   Spew(DSRC_GAMESYS_Messages, ("%d >? %d\n",player_struct.game_time,message_clear_time));
    if (*tmd_ticks < message_clear_time)
        return OK;
    if (message_resend) {
        char buf[sizeof(last_message)];
        strcpy(buf, last_message);
        return message_info(buf);
    }
    if (message_clear_on && !full_game_3d && !view360_message_obscured) {
        errtype retval = message_info("");
        return retval;
    }
    return (OK);
}

errtype tight_loop(uchar check_input) {
    if (music_on)
        mlimbs_do_ai();

    // KLC - does nothing!
    //   if (music_on || sfx_on)
    //      synchronous_update();

    if (check_input) {
        uiPoll();
        kb_flush_bios();
    }
    return (OK);
}

// --------------------------------------------------
// STRING WRAPPER

#define HYPHEN '-'

// FIXME This code duplicates gr_font_string_wrap()
int hyphenated_wrap_text(char *ps, char *out, short width) {
    char *psbase;
    char *p;
    char *pmark;
    short numLines;
    short currWidth;

    //      Set up to do wrapping

    psbase = ps;  // psbase = string beginning
    numLines = 0; // ps = base of current line

    //      Do wrapping for each line till hit end

    while (*ps) {
        pmark = NULL;  // no SOFTCR insert LGPoint yet
        currWidth = 0; // and zero width so far
        p = ps;

        //      Loop thru each word

        while (*p) {

            //      Skip through to next CR or space or '\0', keeping track of width

            while ((*p != 0) && (*p != '\n') && (*p != ' ') && (*p != CHAR_SOFTSP)) {
                currWidth += gr_char_width(*p);
                p++;
            }

            //      If bypassed width, break out of word loop

            if (currWidth > width ||
                (*p == CHAR_SOFTSP && (currWidth + gr_char_width(HYPHEN)) > width)) {
                if ((pmark == NULL) && (*p != 0) && (*p != '\n'))
                    pmark = p;
                break;
            }

            //      Else set new mark LGPoint (unless eol or eos, then bust out)

            else {
                if ((*p == 0) || (*p == '\n')) // hit end of line, wipe marker
                {
                    pmark = NULL;
                    break;
                }
                pmark = p;                      // else advance marker
                currWidth += gr_char_width(*p); // and account for space
                p++;
            }
        }

        //      Now insert soft cr if marked one

        if (pmark) {
            strncpy(out, ps, pmark - ps);
            out += pmark - ps;
            if (*pmark == CHAR_SOFTSP)
                *out++ = HYPHEN;
            *out++ = CHAR_SOFTCR;
            ps = pmark + 1;
            if (*ps == ' ') // if wrapped and following space,
                ps++;       // turn into (ignored) soft space
        }

        //      Otherwise, bump past cr
        else {
            strncpy(out, ps, p - ps + 1);
            out += p - ps + 1;

            if (*p)
                ++p;
            ps = p;
        }

        //      Bump line counter in any case

        ++numLines;
    }

    //      When hit end of string, return # lines encountered

    return (numLines);
}

// --------------------------------------------------------------------
// WAIT CURSOR

char wait_count = 0;

errtype begin_wait() {
    extern LGCursor wait_cursor;
    errtype retval;
    if (wait_count == 0) {
        SavePrefsIfWanted(); // a save put off from the middle of the game: here the game waits anyway
        VitaSyncView(); // the cursor is drawn on the screen buffer
        uiHideMouse(NULL);
        retval = uiPushGlobalCursor(&wait_cursor);
        uiShowMouse(NULL);

        // a whole frame presented, and waited for: the profiler's note
        // says who asked for the wait cursor
        VPROF_NOTE("wait_cursor", __builtin_return_address(0), 0, 0, SDLDraw());
    }
    wait_count++;

    return (retval);
}

errtype end_wait() {
    errtype retval;
    wait_count--;
    if (wait_count <= 0) {
        uiHideMouse(NULL);
        retval = uiPopGlobalCursor();
        uiShowMouse(NULL);
        wait_count = 0;
        uiFlush();
        //      spoof_mouse_event();
    }
    return (retval);
}

// --------------------------------------------------------------------
// ZOOM BOXES

/*
 * Original zoom timing was 8 * 10 ticks at a timer frequency of 280 Hz, i.e.
 * around 286 milliseconds. Assuming a refresh rate of 60 Hz that's around 17
 * frames.
 */

#define ZOOM_MS  286

#define INTERP(s, f, i) (((f) * (i) + (s) * (ZOOM_MS - (i)-1)) / (ZOOM_MS - 1))

bool ZoomEnable;
LGRect ZoomStart, ZoomEnd;
Uint32 ZoomTicks, ZoomI;

void zoom_rect(LGRect *start, LGRect *end)
{
  //set global variables used by ZoomProc()
  ZoomEnable = TRUE;
  ZoomStart = *start;
  ZoomEnd = *end;
  ZoomTicks = SDL_GetTicks();
}

//called just before and after SDLDraw() in mainloop()
//
// The box is plain white in both views (the game drew it in XOR, its colour
// changing with what was under it; the full-screen look below was preferred,
// 2026-11-21, docs/PERFORMANCE.md S14). How it goes away:
// - in full screen the view is shown from a GPU canvas, over the screen
//   buffer, which would hide a box drawn there: it goes into the picture the
//   screen shows this frame (VitaShownViewPixels: the HUD's overlay, or the
//   view's canvas), the screen canvas's pixels pointed at it for that time,
//   so that it is scaled as on the screen. That picture is drawn afresh each
//   frame: nothing to erase.
// - otherwise it goes on the screen buffer, whose pixels under it are kept
//   before and put back after SDLDraw. Without room to keep them, it is
//   drawn and erased in XOR as the game did.
void ZoomDrawProc(int erase)
{
  enum { ZOOM_NONE, ZOOM_IN_VIEW, ZOOM_KEPT, ZOOM_XOR };
  static int drawn = ZOOM_NONE; // how this frame's box was drawn
  static uchar *kept;           // the screen canvas's pixels under it
  static size_t kept_size;
  uchar *view = NULL, *screen_bits = NULL;
  int view_row = 0, y;
  ushort screen_row = 0;
  grs_bitmap *bm;

  if (!ZoomEnable) return;

  if (erase)
  {
    int how = drawn;

    drawn = ZOOM_NONE;
    if (how == ZOOM_NONE || how == ZOOM_IN_VIEW)
      return;
    bm = &grd_canvas->bm;
    if (how == ZOOM_KEPT)
    {
      for (y = 0; y < bm->h; y++)
        memcpy(bm->bits + (size_t)y * bm->row, kept + (size_t)y * bm->w, bm->w);
      return;
    }
    // ZOOM_XOR: drawn again below, which takes it away
  }
  else
  {
    ZoomI = SDL_GetTicks() - ZoomTicks;
    if (ZoomI >= ZOOM_MS) {ZoomEnable = 0; drawn = ZOOM_NONE; return;}
    view = full_game_3d ? VitaShownViewPixels(&view_row) : NULL;
    if (view != NULL)
    {
      drawn = ZOOM_IN_VIEW;
    }
    else
    {
      size_t need;

      bm = &grd_canvas->bm;
      need = (size_t)bm->w * bm->h;
      if (need > kept_size)
      {
        free(kept);
        kept = malloc(need);
        kept_size = kept != NULL ? need : 0;
      }
      if (kept != NULL)
      {
        for (y = 0; y < bm->h; y++)
          memcpy(kept + (size_t)y * bm->w, bm->bits + (size_t)y * bm->row, bm->w);
        drawn = ZOOM_KEPT;
      }
      else
      {
        drawn = ZOOM_XOR;
      }
    }
  }

  if (view != NULL)
  {
    screen_bits = grd_screen_canvas->bm.bits;
    screen_row = grd_screen_canvas->bm.row;
    grd_screen_canvas->bm.bits = view;
    grd_screen_canvas->bm.row = (ushort)view_row;
    gr_push_canvas(grd_screen_canvas);
  }

  int ft = gr_get_fill_type();
  int c = gr_get_fcolor();
  gr_set_fill_type(drawn == ZOOM_XOR || erase ? FILL_XOR : FILL_NORM);
  gr_set_fcolor(WHITE);

  short ulx = INTERP(ZoomStart.ul.x, ZoomEnd.ul.x, ZoomI);
  short uly = INTERP(ZoomStart.ul.y, ZoomEnd.ul.y, ZoomI);
  short lrx = INTERP(ZoomStart.lr.x, ZoomEnd.lr.x, ZoomI);
  short lry = INTERP(ZoomStart.lr.y, ZoomEnd.lr.y, ZoomI);
  ss_box(ulx, uly, lrx, lry);
  ss_box(ulx - 1, uly - 1, lrx + 1, lry + 1);

  gr_set_fill_type(ft);
  gr_set_fcolor(c);

  if (view != NULL)
  {
    gr_pop_canvas();
    grd_screen_canvas->bm.bits = screen_bits;
    grd_screen_canvas->bm.row = screen_row;
  }
}

// Returns the angle of difference between look_facing and the true direction
// that looker would have to be facing in order to see target, and puts that
// true direction into real_dir.

// Wow, I really ought to someday make this not use icky trig
// but instead write some fast simple version
fixang point_in_view_arc(fix target_x, fix target_y, fix looker_x, fix looker_y, fixang look_facing, fixang *real_dir) {
    fix x_diff, y_diff;
    fixang retval;

    x_diff = target_x - looker_x;
    y_diff = target_y - looker_y;
    *real_dir = fix_atan2(y_diff, x_diff);

    // Compensate for difference between our coordinate system and fixpoint's

    // Hmmm, how do fixangs deal with negatives?
    // Better normalize to absolute difference, just to be sure
    // After all, they do have *real_dir to figure it out themselves
    // if they want to.
    if (*real_dir > look_facing)
        retval = (*real_dir - look_facing);
    else
        retval = (look_facing - *real_dir);
    if (retval > 0x8000)
        retval = 0x10000 - retval;
    return (retval);
}

// convert occurances of the character "from" to the character "to"
// in the string "s"
void string_replace_char(char *s, char from, char to) {
    for (; *s; s++) {
        if (*s == from)
            *s = to;
    };
}

//gamma param not used here; see SetSDLPalette() in Shock.c
void gamma_dealfunc(ushort gamma_qvar) {
    gr_set_gamma_pal(0, 256, 0);
}
