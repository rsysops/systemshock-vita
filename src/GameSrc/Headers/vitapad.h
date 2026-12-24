/*

Copyright (C) 2018-2020 Shockolate Project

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

#ifndef __VITAPAD_H
#define __VITAPAD_H

// The Vita's buttons and sticks, as game actions during play and as menu actions
// on the other screens (vitapad.c)

// The game's actions a button can do
typedef enum {
    VPA_NONE,

    // held: a control while the button is down
    VPA_JUMP,
    VPA_LEAN_LEFT,
    VPA_LEAN_RIGHT,
    VPA_LOOK_UP,
    VPA_LOOK_DOWN,
    VPA_TURN_LEFT,
    VPA_TURN_RIGHT,
    VPA_THRUST, // cyberspace's, to VPA_FLY_RIGHT
    VPA_ROLL_LEFT,
    VPA_ROLL_RIGHT,
    VPA_FLY_UP,
    VPA_FLY_DOWN,
    VPA_FLY_LEFT,
    VPA_FLY_RIGHT,

    // at the cursor
    VPA_FIRE,
    VPA_CLICK,
    VPA_USE,
    VPA_QUICK_USE,
    VPA_LOOK_AT,

    // once per press
    VPA_STANCE_CYCLE,
    VPA_STAND,
    VPA_CROUCH,
    VPA_PRONE,
    VPA_NEXT_WEAPON,
    VPA_PREV_WEAPON,
    VPA_RELOAD,
    VPA_SWAP_AMMO,
    VPA_ARM_GRENADE,
    VPA_SELECT_GRENADE,
    VPA_USE_DRUG,
    VPA_SELECT_DRUG,
    VPA_FREE_LOOK,
    VPA_OPTIONS,
    VPA_SAVE_SCREEN,
    VPA_LOAD_SCREEN,
    VPA_FULL_VIEW,
    VPA_NORMAL_VIEW,
    VPA_MAP_VIEW,
    VPA_CLEAR_FULLSCREEN,
    VPA_HELP_OVERLAY,
    VPA_OBJECT_HELP,
    VPA_HUD_COLOR,
    VPA_MUSIC,
    VPA_CANCEL_AUDIOLOG,
    VPA_BIOSCAN,
    VPA_FULLSCREEN_HW,
    VPA_VIEW_360,
    VPA_LANTERN,
    VPA_SHIELD,
    VPA_INFRARED,
    VPA_NAV_UNIT,
    VPA_DATA_READER,
    VPA_BOOSTER,
    VPA_JUMPJETS,
    VPA_TURBO, // cyberspace's, to VPA_RECALL
    VPA_FAKE_ID,
    VPA_DECOY,
    VPA_RECALL,
    VPA_MFD_LEFT_1,
    VPA_MFD_LEFT_2,
    VPA_MFD_LEFT_3,
    VPA_MFD_LEFT_4,
    VPA_MFD_LEFT_5,
    VPA_MFD_RIGHT_1,
    VPA_MFD_RIGHT_2,
    VPA_MFD_RIGHT_3,
    VPA_MFD_RIGHT_4,
    VPA_MFD_RIGHT_5,

    VPA_COUNT
} VitaPadAction;

// The bindings: a set for each place, and in it a layer for each state of the
// modifier button
enum { SET_FOOT, SET_CYBER, SET_COUNT };
enum { LAYER_PLAIN, LAYER_MODIFIER, LAYER_COUNT }; // the modifier not held, held
#define NO_BUTTON (-1)
enum { VITA_BUTTONS = 12 };

// What a button does on the screens other than play: the main menu, the in-game
// menu, the controls editor, the help screen, a cutscene, the full map, and the
// waits (logos, credits, video mails)
typedef enum {
    VMA_NONE,
    VMA_UP, // the D-pad's and the left stick's, to VMA_RIGHT; held, they repeat
    VMA_DOWN,
    VMA_LEFT,
    VMA_RIGHT,
    VMA_CONFIRM,
    VMA_BACK,
    VMA_CLOSE,
    VMA_PAGE_PREV,
    VMA_PAGE_NEXT,
    VMA_HELP,
    VMA_MUSIC,
    VMA_INFO,
    VMA_CLEAR, // the controls editor's
    VMA_START,
    VMA_ZOOM_IN,
    VMA_ZOOM_OUT,
    VMA_CLICK, // the left button at the cursor, not queued
    VMA_OTHER, // a press with nothing to do there, but one all the same (ends a wait)
} VitaMenuAction;

// set by mainloop() around its pump_events(): a press read then can be the game's
extern uchar vitapad_main_pump;

// once a frame, after the main loop's pump_events()
void vitapad_frame(void);

// into cyberspace or out of it: the other set of bindings (also from physics_run())
void vitapad_check_set(void);
int vita_in_cyberspace(void);
// free look as it was before cyberspace, given back on the way out
extern int mlook_before_cyber;

// What the buttons and the sticks do, from controls.txt (written with the defaults if
// it isn't there), and into it
void vitapad_load_binds(void);
void vitapad_save_binds(void);

// For the controls editor (vitapad_edit.c), which works on the bindings in use. The
// button of a row, in the order of controls.txt; what a button does; whether an
// action is one of the set; the modifier (NO_BUTTON: none); and whether the set's
// sticks are the other way round.
int vitapad_row_button(int row);
VitaPadAction vitapad_bind(int set, int layer, int button);
int vitapad_action_in(VitaPadAction action, int set);
int vitapad_modifier(void);
int vitapad_set_swapped(int set);
// The changes. FALSE, and nothing done, if no button of the set would open the menu.
// The button that did the action takes the one this button had.
int vitapad_assign(int set, int layer, int button, VitaPadAction action);
void vitapad_next_modifier(void); // the next button, or none
void vitapad_swap_sticks(int set);
void vitapad_reset_binds(void);
// Around them: the file is written at the end if anything has changed
void vitapad_edit_begin(void);
void vitapad_edit_end(void);

// The controls editor's screen (vitapad_edit.c), until it's left. TRUE if the whole
// menu is to close too.
extern uchar vitapad_editor_on;
int vitapad_edit(void);

// for sdl_events.c: whether the right stick moves and the left one looks, now
int vitapad_sticks_swapped(void);

// for sdl_events.c: each button (SDL_CONTROLLER_BUTTON_*) pressed or released, and
// the end of each pump_events()
void vitapad_button(int button, int down);
void vitapad_pump_end(void);

// For the screens with a loop of their own (the help screen, the controls editor, the
// logos, the credits, the video mails), which vitapad_frame() doesn't reach: the next
// press made on the screen in front (VMA_NONE: no more); whether there was any, all of
// them taken; and all of them forgotten, where the keys and the mouse are too
VitaMenuAction vitapad_menu_next(void);
int vitapad_menu_pressed(void);
void vitapad_menu_flush(void);

#endif // __VITAPAD_H
