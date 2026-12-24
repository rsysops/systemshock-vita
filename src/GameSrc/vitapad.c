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

// The Vita's buttons and sticks. Nothing here is sent as a PC key.
//
// During play each button does one of the game's actions, called directly, from
// one of two sets of bindings, on foot and in cyberspace. On foot the left stick
// walks; in cyberspace both sticks fly. All of it is analog, through the joystick
// control bank. On the other screens (menus, help, cutscenes, full map) and in the
// waits, a button is a menu action, given to that screen's own function.
//
// sdl_events.c reads the pad and gives every button to vitapad_button(), which
// queues it for vitapad_frame(), run by mainloop() right after pump_events(). The
// screens with a loop of their own take theirs with vitapad_menu_next(). On foot,
// in menus and on the map the right stick moves the cursor, or looks with the gyro,
// in sdl_events.c and mouselook.c.

#include <stdlib.h>
#include <string.h>
#include <SDL.h>

#include "vitapad.h"
#include "input.h"
#include "mainloop.h"
#include "amaploop.h"
#include "cutsloop.h"
#include "email.h"
#include "mfdext.h"
#include "mouselook.h"
#include "physics.h"
#include "player.h"
#include "Prefs.h"
#include "setup.h"
#include "softdef.h"
#include "wares.h"
#include "wrapper.h"

extern uchar game_paused;
extern uchar wrapper_panel_on; // the in-game menu (wrapper.c)
extern uchar olh_overlay_on;   // the help screen (olh.c)

// the game's hotkey functions, which the PC keys called
typedef uchar (*PadFunc)(ushort keycode, uint32_t context, intptr_t data);
extern uchar posture_hotkey_func(ushort keycode, uint32_t context, intptr_t data);
extern uchar toggle_mouse_look(ushort keycode, uint32_t context, intptr_t data);
extern uchar change_mode_func(ushort keycode, uint32_t context, intptr_t data);
extern uchar clear_fullscreen_func(ushort keycode, uint32_t context, intptr_t data);
extern uchar reload_weapon_hotkey(ushort keycode, uint32_t context, intptr_t data);
extern uchar select_grenade_hotkey(ushort keycode, uint32_t context, intptr_t data);
extern uchar arm_grenade_hotkey(ushort keycode, uint32_t context, intptr_t data);
extern uchar select_drug_hotkey(ushort keycode, uint32_t context, intptr_t data);
extern uchar use_drug_hotkey(ushort keycode, uint32_t context, intptr_t data);
extern uchar toggle_olh_func(ushort keycode, uint32_t context, intptr_t data);
extern uchar olh_overlay_func(ushort keycode, uint32_t context, intptr_t data);
extern uchar toggle_music_func(ushort keycode, uint32_t context, intptr_t data);
extern uchar hud_color_bank_cycle(ushort keycode, uint32_t context, intptr_t data);
extern uchar audiolog_cancel_func(ushort keycode, uint32_t context, intptr_t data);
extern uchar cycle_weapons_func(ushort keycode, uint32_t context, intptr_t data);
extern uchar hw_hotkey_callback(ushort keycode, uint32_t context, intptr_t data);
extern uchar wrapper_options_func(ushort keycode, uint32_t context, intptr_t data);
extern void mfd_select_button(int which_panel, int which_button);

// sdl_events.c
extern void VitaPadClick(int right, int down, int shifted);
extern void VitaPadLeftStick(int *x, int *y);
extern void VitaPadRightStick(int *x, int *y);
extern void VitaPadGyro(int *vx, int *vy);
extern int VitaKeyboardShown(void);

// mouselook.c
extern void middleize_mouse(void);

uchar vitapad_main_pump;

int vita_in_cyberspace(void) { return global_fullmap && global_fullmap->cyber; }

// the next stance from the one the player has: stand, crouch, prone, stand...
static uchar stance_cycle_func(ushort keycode, uint32_t context, intptr_t data) {
    return posture_hotkey_func(keycode, context, (player_struct.posture + 1) % 3);
}

// an MFD's button: data is the MFD * 16 + the button
static uchar mfd_button_func(ushort keycode, uint32_t context, intptr_t data) {
    if (!global_fullmap->cyber)
        mfd_select_button((int)data / 16, (int)data % 16);
    return TRUE;
}

// a one-shot software of cyberspace, as a double click on it in the inventory
static uchar software_func(ushort keycode, uint32_t context, intptr_t data) {
    use_ware(WARE_SOFT_MISC, (int)data);
    return TRUE;
}

typedef enum {
    KIND_NONE,
    KIND_HOLD,  // a control while held
    KIND_FIRE,  // at the cursor: the right button, to the 3D view only, a right click elsewhere
    KIND_CLICK, // the left button at the cursor, anywhere
    KIND_AIMED, // at the cursor: in the 3D view directly, a click elsewhere
    KIND_PRESS  // a function, once a press
} ActionKind;

// Where an action means something: bound in the other set, it does nothing
enum { IN_NONE = 0, IN_FOOT = 1, IN_CYBER = 2, IN_BOTH = IN_FOOT | IN_CYBER };

static const struct {
    const char *name; // in the bindings file (to come)
    ActionKind kind;
    int sets; // IN_*
    PadFunc func; // KIND_PRESS: called once a press, with data
    intptr_t data;
    int control, value; // KIND_HOLD: the control, and its value while held
} actions[VPA_COUNT] = {
    [VPA_NONE] = {"none", KIND_NONE, IN_NONE},

    // the keys' values (movekeys.c): jump, lean, look and turn
    [VPA_JUMP] = {"jump", KIND_HOLD, IN_FOOT, NULL, 0, CONTROL_ZVEL, MAX_JUMP_CONTROL},
    [VPA_LEAN_LEFT] = {"lean_left", KIND_HOLD, IN_FOOT, NULL, 0, CONTROL_XZROT, -CONTROL_MAX_VAL},
    [VPA_LEAN_RIGHT] = {"lean_right", KIND_HOLD, IN_FOOT, NULL, 0, CONTROL_XZROT, CONTROL_MAX_VAL},
    [VPA_LOOK_UP] = {"look_up", KIND_HOLD, IN_FOOT, NULL, 0, CONTROL_YZROT, CONTROL_MAX_VAL},
    [VPA_LOOK_DOWN] = {"look_down", KIND_HOLD, IN_FOOT, NULL, 0, CONTROL_YZROT, -CONTROL_MAX_VAL},
    [VPA_TURN_LEFT] = {"turn_left", KIND_HOLD, IN_FOOT, NULL, 0, CONTROL_XYROT, -CONTROL_MAX_VAL / 2},
    [VPA_TURN_RIGHT] = {"turn_right", KIND_HOLD, IN_FOOT, NULL, 0, CONTROL_XYROT, CONTROL_MAX_VAL / 2},

    // cyberspace: the values of the keys there (parse_motion_key_cyber(), movekeys.c)
    [VPA_THRUST] = {"thrust", KIND_HOLD, IN_CYBER, NULL, 0, CONTROL_ZVEL, MAX_JUMP_CONTROL},
    [VPA_ROLL_LEFT] = {"roll_left", KIND_HOLD, IN_CYBER, NULL, 0, CONTROL_XVEL, -CONTROL_MAX_VAL},
    [VPA_ROLL_RIGHT] = {"roll_right", KIND_HOLD, IN_CYBER, NULL, 0, CONTROL_XVEL, CONTROL_MAX_VAL},
    [VPA_FLY_UP] = {"fly_up", KIND_HOLD, IN_CYBER, NULL, 0, CONTROL_YVEL, -CONTROL_MAX_VAL},
    [VPA_FLY_DOWN] = {"fly_down", KIND_HOLD, IN_CYBER, NULL, 0, CONTROL_YVEL, CONTROL_MAX_VAL},
    [VPA_FLY_LEFT] = {"fly_left", KIND_HOLD, IN_CYBER, NULL, 0, CONTROL_XYROT, -CONTROL_MAX_VAL},
    [VPA_FLY_RIGHT] = {"fly_right", KIND_HOLD, IN_CYBER, NULL, 0, CONTROL_XYROT, CONTROL_MAX_VAL},

    [VPA_FIRE] = {"fire", KIND_FIRE, IN_BOTH},
    [VPA_CLICK] = {"click", KIND_CLICK, IN_BOTH},
    [VPA_USE] = {"use", KIND_AIMED, IN_BOTH},
    [VPA_QUICK_USE] = {"quick_use", KIND_AIMED, IN_BOTH},
    [VPA_LOOK_AT] = {"look_at", KIND_AIMED, IN_BOTH},

    [VPA_STANCE_CYCLE] = {"stance_cycle", KIND_PRESS, IN_FOOT, stance_cycle_func, 0},
    [VPA_STAND] = {"stand", KIND_PRESS, IN_FOOT, posture_hotkey_func, 0},
    [VPA_CROUCH] = {"crouch", KIND_PRESS, IN_FOOT, posture_hotkey_func, 1},
    [VPA_PRONE] = {"prone", KIND_PRESS, IN_FOOT, posture_hotkey_func, 2},
    [VPA_NEXT_WEAPON] = {"next_weapon", KIND_PRESS, IN_BOTH, cycle_weapons_func, 1},
    [VPA_PREV_WEAPON] = {"previous_weapon", KIND_PRESS, IN_BOTH, cycle_weapons_func, -1},
    [VPA_RELOAD] = {"reload", KIND_PRESS, IN_FOOT, reload_weapon_hotkey, 0},
    [VPA_SWAP_AMMO] = {"swap_ammo", KIND_PRESS, IN_FOOT, reload_weapon_hotkey, 1},
    [VPA_ARM_GRENADE] = {"arm_grenade", KIND_PRESS, IN_FOOT, arm_grenade_hotkey, 0},
    [VPA_SELECT_GRENADE] = {"select_grenade", KIND_PRESS, IN_FOOT, select_grenade_hotkey, 0},
    [VPA_USE_DRUG] = {"use_drug", KIND_PRESS, IN_FOOT, use_drug_hotkey, 0},
    [VPA_SELECT_DRUG] = {"select_drug", KIND_PRESS, IN_FOOT, select_drug_hotkey, 0},
    [VPA_FREE_LOOK] = {"free_look", KIND_PRESS, IN_FOOT, toggle_mouse_look, TRUE},
    [VPA_OPTIONS] = {"options", KIND_PRESS, IN_BOTH, wrapper_options_func, TRUE},
    [VPA_FULL_VIEW] = {"full_view", KIND_PRESS, IN_BOTH, change_mode_func, FULLSCREEN_LOOP},
    [VPA_NORMAL_VIEW] = {"normal_view", KIND_PRESS, IN_BOTH, change_mode_func, GAME_LOOP},
    [VPA_MAP_VIEW] = {"map_view", KIND_PRESS, IN_FOOT, change_mode_func, AUTOMAP_LOOP},
    [VPA_CLEAR_FULLSCREEN] = {"clear_fullscreen", KIND_PRESS, IN_BOTH, clear_fullscreen_func, 0},
    [VPA_HELP_OVERLAY] = {"help_overlay", KIND_PRESS, IN_FOOT, olh_overlay_func, (intptr_t)&olh_overlay_on},
    [VPA_OBJECT_HELP] = {"object_help", KIND_PRESS, IN_FOOT, toggle_olh_func, 0},
    [VPA_HUD_COLOR] = {"hud_color", KIND_PRESS, IN_BOTH, hud_color_bank_cycle, 0},
    [VPA_MUSIC] = {"music", KIND_PRESS, IN_BOTH, toggle_music_func, 0},
    [VPA_CANCEL_AUDIOLOG] = {"cancel_audiolog", KIND_PRESS, IN_BOTH, audiolog_cancel_func, 0},

    // hardware, by its number (hw_hotkey_callback(), wares.c)
    [VPA_BIOSCAN] = {"bioscan", KIND_PRESS, IN_FOOT, hw_hotkey_callback, 5},
    [VPA_FULLSCREEN_HW] = {"fullscreen_hardware", KIND_PRESS, IN_BOTH, hw_hotkey_callback, 10},
    [VPA_VIEW_360] = {"view_360", KIND_PRESS, IN_FOOT, hw_hotkey_callback, 2},
    [VPA_LANTERN] = {"lantern", KIND_PRESS, IN_FOOT, hw_hotkey_callback, 9},
    [VPA_SHIELD] = {"shield", KIND_PRESS, IN_FOOT, hw_hotkey_callback, 7},
    [VPA_INFRARED] = {"infrared", KIND_PRESS, IN_FOOT, hw_hotkey_callback, 0},
    [VPA_NAV_UNIT] = {"nav_unit", KIND_PRESS, IN_FOOT, hw_hotkey_callback, 6},
    [VPA_DATA_READER] = {"data_reader", KIND_PRESS, IN_FOOT, hw_hotkey_callback, 8},
    [VPA_BOOSTER] = {"booster", KIND_PRESS, IN_FOOT, hw_hotkey_callback, 12},
    [VPA_JUMPJETS] = {"jumpjets", KIND_PRESS, IN_FOOT, hw_hotkey_callback, 13},

    // cyberspace's one-shot software
    [VPA_TURBO] = {"turbo", KIND_PRESS, IN_CYBER, software_func, SOFTWARE_TURBO},
    [VPA_FAKE_ID] = {"fake_id", KIND_PRESS, IN_CYBER, software_func, SOFTWARE_FAKEID},
    [VPA_DECOY] = {"decoy", KIND_PRESS, IN_CYBER, software_func, SOFTWARE_DECOY},
    [VPA_RECALL] = {"recall", KIND_PRESS, IN_CYBER, software_func, SOFTWARE_RECALL},

    [VPA_MFD_LEFT_1] = {"mfd_left_1", KIND_PRESS, IN_FOOT, mfd_button_func, MFD_LEFT * 16 + 0},
    [VPA_MFD_LEFT_2] = {"mfd_left_2", KIND_PRESS, IN_FOOT, mfd_button_func, MFD_LEFT * 16 + 1},
    [VPA_MFD_LEFT_3] = {"mfd_left_3", KIND_PRESS, IN_FOOT, mfd_button_func, MFD_LEFT * 16 + 2},
    [VPA_MFD_LEFT_4] = {"mfd_left_4", KIND_PRESS, IN_FOOT, mfd_button_func, MFD_LEFT * 16 + 3},
    [VPA_MFD_LEFT_5] = {"mfd_left_5", KIND_PRESS, IN_FOOT, mfd_button_func, MFD_LEFT * 16 + 4},
    [VPA_MFD_RIGHT_1] = {"mfd_right_1", KIND_PRESS, IN_FOOT, mfd_button_func, MFD_RIGHT * 16 + 0},
    [VPA_MFD_RIGHT_2] = {"mfd_right_2", KIND_PRESS, IN_FOOT, mfd_button_func, MFD_RIGHT * 16 + 1},
    [VPA_MFD_RIGHT_3] = {"mfd_right_3", KIND_PRESS, IN_FOOT, mfd_button_func, MFD_RIGHT * 16 + 2},
    [VPA_MFD_RIGHT_4] = {"mfd_right_4", KIND_PRESS, IN_FOOT, mfd_button_func, MFD_RIGHT * 16 + 3},
    [VPA_MFD_RIGHT_5] = {"mfd_right_5", KIND_PRESS, IN_FOOT, mfd_button_func, MFD_RIGHT * 16 + 4},
};

// What each button does on foot: the layout the keys gave (docs/KEYMAPS.md)
static VitaPadAction foot_binds[SDL_CONTROLLER_BUTTON_MAX] = {
    [SDL_CONTROLLER_BUTTON_A] = VPA_JUMP,
    [SDL_CONTROLLER_BUTTON_B] = VPA_STANCE_CYCLE,
    [SDL_CONTROLLER_BUTTON_X] = VPA_QUICK_USE,
    [SDL_CONTROLLER_BUTTON_Y] = VPA_NEXT_WEAPON,
    [SDL_CONTROLLER_BUTTON_BACK] = VPA_USE_DRUG,
    [SDL_CONTROLLER_BUTTON_START] = VPA_OPTIONS,
    [SDL_CONTROLLER_BUTTON_LEFTSHOULDER] = VPA_CLICK,
    [SDL_CONTROLLER_BUTTON_RIGHTSHOULDER] = VPA_FIRE,
    [SDL_CONTROLLER_BUTTON_DPAD_UP] = VPA_ARM_GRENADE,
    [SDL_CONTROLLER_BUTTON_DPAD_DOWN] = VPA_FREE_LOOK,
    [SDL_CONTROLLER_BUTTON_DPAD_LEFT] = VPA_LEAN_LEFT,
    [SDL_CONTROLLER_BUTTON_DPAD_RIGHT] = VPA_LEAN_RIGHT,
};

// And in cyberspace: the D-pad does what the left stick does (the game has no
// flying backward). Cross, circle and SELECT are free: jumping, the body's posture
// and its drugs mean nothing to flying.
static VitaPadAction cyber_binds[SDL_CONTROLLER_BUTTON_MAX] = {
    [SDL_CONTROLLER_BUTTON_X] = VPA_QUICK_USE,
    [SDL_CONTROLLER_BUTTON_Y] = VPA_NEXT_WEAPON,
    [SDL_CONTROLLER_BUTTON_START] = VPA_OPTIONS,
    [SDL_CONTROLLER_BUTTON_LEFTSHOULDER] = VPA_CLICK,
    [SDL_CONTROLLER_BUTTON_RIGHTSHOULDER] = VPA_FIRE,
    [SDL_CONTROLLER_BUTTON_DPAD_UP] = VPA_THRUST,
    [SDL_CONTROLLER_BUTTON_DPAD_DOWN] = VPA_THRUST,
    [SDL_CONTROLLER_BUTTON_DPAD_LEFT] = VPA_ROLL_LEFT,
    [SDL_CONTROLLER_BUTTON_DPAD_RIGHT] = VPA_ROLL_RIGHT,
};

// The left stick: no walking within MOVE_DEADZONE of the centre, full speed from
// MOVE_FULL on (of 32767), so running needs no push to the very edge. Forward goes
// up to the run, back and sideways up to the keys' walk (half of it).
enum {
    MOVE_DEADZONE = 7000,
    MOVE_FULL = 31000,
    // In cyberspace, full speed at the very edge: the left stick's thrust starts
    // early, its roll later, so pushing up doesn't roll as well
    CYBER_THRUST_DEADZONE = 6000,
    CYBER_ROLL_DEADZONE = 12000,
    CYBER_TURN_DEADZONE = 4000, // the right stick's, as on foot (sdl_events.c)
    CYBER_FULL = 32767
};

#define QUEUE_SIZE 32

static struct {
    Uint8 button, down;
} queue[QUEUE_SIZE];
static int queued;

static uchar held[SDL_CONTROLLER_BUTTON_MAX];    // down now, as sdl_events.c last said
static uchar active[SDL_CONTROLLER_BUTTON_MAX];  // its press acted, and isn't released yet
static uchar tapped[SDL_CONTROLLER_BUTTON_MAX];  // pressed this frame (a hold acts once, even if let go)
// KIND_FIRE and KIND_AIMED pressed off the 3D view: the mouse button sent (CLICK_*)
enum { CLICK_NONE, CLICK_LEFT, CLICK_SHIFT, CLICK_RIGHT };
static uchar clicked[SDL_CONTROLLER_BUTTON_MAX];
static VitaPadAction bound[SDL_CONTROLLER_BUTTON_MAX]; // what the press does, kept to its release
static uchar bound_set[SDL_CONTROLLER_BUTTON_MAX];     // the set it was pressed in, IN_FOOT or IN_CYBER

static int current_set(void) { return vita_in_cyberspace() ? IN_CYBER : IN_FOOT; }

static int playing(void) {
    return (_current_loop == GAME_LOOP || _current_loop == FULLSCREEN_LOOP) && !game_paused &&
           !wrapper_panel_on && !olh_overlay_on;
}

//
// THE OTHER SCREENS
//

// the screen a button is pressed on
enum {
    SCREEN_NONE, // the on-screen keyboard is open: its buttons aren't the game's
    SCREEN_PLAY,
    SCREEN_HELP,
    SCREEN_PANEL, // the in-game menu
    SCREEN_SETUP, // the main menu, with the logos and the credits
    SCREEN_CUTSCENE,
    SCREEN_MAP,
    SCREEN_WAIT, // a fade, a video mail
    SCREEN_COUNT
};

static int screen_in_front(void) {
    if (VitaKeyboardShown())
        return SCREEN_NONE;
    if (olh_overlay_on)
        return SCREEN_HELP;
    if (wrapper_panel_on)
        return SCREEN_PANEL;
    if (_current_loop == SETUP_LOOP)
        return SCREEN_SETUP;
    if (_current_loop == CUTSCENE_LOOP)
        return SCREEN_CUTSCENE;
    if (_current_loop == AUTOMAP_LOOP)
        return SCREEN_MAP;
    return vitapad_main_pump && playing() ? SCREEN_PLAY : SCREEN_WAIT;
}

static const uchar menu_binds[SCREEN_COUNT][SDL_CONTROLLER_BUTTON_MAX] = {
    [SCREEN_HELP] =
        {
            [SDL_CONTROLLER_BUTTON_A] = VMA_CONFIRM,
            [SDL_CONTROLLER_BUTTON_B] = VMA_CONFIRM,
            [SDL_CONTROLLER_BUTTON_Y] = VMA_CONFIRM,
        },
    [SCREEN_PANEL] =
        {
            [SDL_CONTROLLER_BUTTON_A] = VMA_CONFIRM,
            [SDL_CONTROLLER_BUTTON_B] = VMA_BACK,
            [SDL_CONTROLLER_BUTTON_X] = VMA_MUSIC,
            [SDL_CONTROLLER_BUTTON_Y] = VMA_HELP,
            [SDL_CONTROLLER_BUTTON_BACK] = VMA_INFO,
            [SDL_CONTROLLER_BUTTON_START] = VMA_CLOSE,
            [SDL_CONTROLLER_BUTTON_LEFTSHOULDER] = VMA_PAGE_PREV,
            [SDL_CONTROLLER_BUTTON_RIGHTSHOULDER] = VMA_PAGE_NEXT,
            [SDL_CONTROLLER_BUTTON_DPAD_UP] = VMA_UP,
            [SDL_CONTROLLER_BUTTON_DPAD_DOWN] = VMA_DOWN,
            [SDL_CONTROLLER_BUTTON_DPAD_LEFT] = VMA_LEFT,
            [SDL_CONTROLLER_BUTTON_DPAD_RIGHT] = VMA_RIGHT,
        },
    [SCREEN_SETUP] =
        {
            [SDL_CONTROLLER_BUTTON_A] = VMA_CONFIRM,
            [SDL_CONTROLLER_BUTTON_B] = VMA_BACK,
            [SDL_CONTROLLER_BUTTON_X] = VMA_OTHER,
            [SDL_CONTROLLER_BUTTON_Y] = VMA_OTHER,
            [SDL_CONTROLLER_BUTTON_BACK] = VMA_OTHER,
            [SDL_CONTROLLER_BUTTON_START] = VMA_START,
            [SDL_CONTROLLER_BUTTON_LEFTSHOULDER] = VMA_OTHER,
            [SDL_CONTROLLER_BUTTON_RIGHTSHOULDER] = VMA_OTHER,
            [SDL_CONTROLLER_BUTTON_DPAD_UP] = VMA_UP,
            [SDL_CONTROLLER_BUTTON_DPAD_DOWN] = VMA_DOWN,
            [SDL_CONTROLLER_BUTTON_DPAD_LEFT] = VMA_LEFT,
            [SDL_CONTROLLER_BUTTON_DPAD_RIGHT] = VMA_RIGHT,
        },
    [SCREEN_CUTSCENE] =
        {
            [SDL_CONTROLLER_BUTTON_A] = VMA_CONFIRM,
            [SDL_CONTROLLER_BUTTON_START] = VMA_START,
        },
    // (the D-pad scrolls while held: scroll_map())
    [SCREEN_MAP] =
        {
            [SDL_CONTROLLER_BUTTON_A] = VMA_CLICK,
            [SDL_CONTROLLER_BUTTON_B] = VMA_BACK,
            [SDL_CONTROLLER_BUTTON_X] = VMA_ZOOM_OUT,
            [SDL_CONTROLLER_BUTTON_Y] = VMA_ZOOM_IN,
            [SDL_CONTROLLER_BUTTON_START] = VMA_BACK,
            [SDL_CONTROLLER_BUTTON_LEFTSHOULDER] = VMA_CLICK,
        },
    [SCREEN_WAIT] =
        {
            [SDL_CONTROLLER_BUTTON_A] = VMA_OTHER,
            [SDL_CONTROLLER_BUTTON_B] = VMA_OTHER,
            [SDL_CONTROLLER_BUTTON_X] = VMA_OTHER,
            [SDL_CONTROLLER_BUTTON_Y] = VMA_OTHER,
            [SDL_CONTROLLER_BUTTON_BACK] = VMA_OTHER,
            [SDL_CONTROLLER_BUTTON_START] = VMA_OTHER,
            [SDL_CONTROLLER_BUTTON_LEFTSHOULDER] = VMA_OTHER,
            [SDL_CONTROLLER_BUTTON_RIGHTSHOULDER] = VMA_OTHER,
            [SDL_CONTROLLER_BUTTON_DPAD_UP] = VMA_OTHER,
            [SDL_CONTROLLER_BUTTON_DPAD_DOWN] = VMA_OTHER,
            [SDL_CONTROLLER_BUTTON_DPAD_LEFT] = VMA_OTHER,
            [SDL_CONTROLLER_BUTTON_DPAD_RIGHT] = VMA_OTHER,
        },
};

enum {
    MENU_STICK_DEADZONE = 15000, // the left stick as the D-pad, in menus
    MENU_REPEAT_DELAY = 400,     // ms before a held direction starts repeating
    MENU_REPEAT_RATE = 120       // ms between repeats
};

// where each button was pressed, kept to its release
static uchar pressed_on[SDL_CONTROLLER_BUTTON_MAX];

static struct {
    uchar screen, action;
} menu_queue[QUEUE_SIZE];
static int menu_queued;

static VitaMenuAction repeated; // held direction being repeated, VMA_NONE: none
static uchar repeated_on;       // the screen it's held on
static Uint32 repeat_next;

static void menu_push(int screen, VitaMenuAction a) {
    if (a == VMA_NONE || menu_queued >= QUEUE_SIZE)
        return;
    menu_queue[menu_queued].screen = screen;
    menu_queue[menu_queued].action = a;
    menu_queued++;
}

static int is_direction(VitaMenuAction a) { return a >= VMA_UP && a <= VMA_RIGHT; }

static void menu_press(int screen, VitaMenuAction a) {
    menu_push(screen, a);
    if (is_direction(a)) {
        repeated = a;
        repeated_on = screen;
        repeat_next = SDL_GetTicks() + MENU_REPEAT_DELAY;
    }
}

static void menu_release(VitaMenuAction a) {
    if (repeated == a)
        repeated = VMA_NONE;
}

VitaMenuAction vitapad_menu_next(void) {
    // One whose screen has gone is forgotten: a press during a fade or a video mail
    // does nothing later on. It leaves the queue before it's acted on, as what it
    // does can pump events (the help screen, a cutscene's start).
    while (menu_queued > 0) {
        int screen = menu_queue[0].screen;
        VitaMenuAction a = menu_queue[0].action;

        menu_queued--;
        memmove(&menu_queue[0], &menu_queue[1], menu_queued * sizeof(menu_queue[0]));
        if (screen == screen_in_front())
            return a;
    }
    return VMA_NONE;
}

int vitapad_menu_pressed(void) {
    int any = FALSE;
    while (vitapad_menu_next() != VMA_NONE)
        any = TRUE;
    return any;
}

void vitapad_menu_flush(void) { menu_queued = 0; }

// The left stick as the D-pad in the two menus: its main direction past the deadzone;
// and the held direction's repeats. Also in the loops that pump their own events.
void vitapad_pump_end(void) {
    static VitaMenuAction stick; // the direction it holds
    VitaMenuAction a = VMA_NONE;
    int x, y, screen = screen_in_front();

    if (screen == SCREEN_SETUP || screen == SCREEN_PANEL) {
        VitaPadLeftStick(&x, &y);
        if (abs(x) > abs(y)) {
            if (abs(x) > MENU_STICK_DEADZONE)
                a = x > 0 ? VMA_RIGHT : VMA_LEFT;
        } else if (abs(y) > MENU_STICK_DEADZONE) {
            a = y > 0 ? VMA_DOWN : VMA_UP;
        }
    }
    if (a != stick) {
        menu_release(stick);
        stick = a;
        if (a != VMA_NONE)
            menu_press(screen, a);
    }

    if (repeated == VMA_NONE)
        return;
    if (repeated_on != screen) {
        repeated = VMA_NONE;
    } else if ((Sint32)(SDL_GetTicks() - repeat_next) >= 0) {
        menu_push(screen, repeated);
        repeat_next = SDL_GetTicks() + MENU_REPEAT_RATE;
    }
}

// the presses made on the screens the main loop runs, each to its screen
static void menu_frame(void) {
    VitaMenuAction a;

    while ((a = vitapad_menu_next()) != VMA_NONE) {
        switch (screen_in_front()) {
        case SCREEN_PANEL:
            opanel_menu_action(a);
            break;
        case SCREEN_SETUP:
            intro_menu_action(a);
            break;
        case SCREEN_CUTSCENE:
            cutscene_menu_action(a);
            break;
        case SCREEN_MAP:
            amap_menu_action(a);
            break;
        default: // the help screen and the waits take theirs themselves
            break;
        }
    }
}

// A button keeps what it was pressed for until it's released, whatever the screen
// has become, so nothing stays held.
void vitapad_button(int button, int down) {
    int screen;
    VitaMenuAction a;

    if (button < 0 || button >= SDL_CONTROLLER_BUTTON_MAX)
        return;
    if (down)
        pressed_on[button] = screen_in_front();
    screen = pressed_on[button];
    held[button] = down != 0;

    if (screen == SCREEN_PLAY) {
        if (queued < QUEUE_SIZE) {
            queue[queued].button = button;
            queue[queued].down = down != 0;
            queued++;
        }
        return;
    }

    a = menu_binds[screen][button];
    if (a == VMA_CLICK)
        VitaPadClick(FALSE, down, FALSE);
    else if (down)
        menu_press(screen, a);
    else
        menu_release(a);
}

static void press(int b) {
    int set = current_set();
    VitaPadAction a = set == IN_CYBER ? cyber_binds[b] : foot_binds[b];

    bound[b] = a;
    bound_set[b] = set;
    if (!playing() || !(actions[a].sets & set))
        return;
    active[b] = TRUE;
    tapped[b] = TRUE;
    switch (actions[a].kind) {
    case KIND_HOLD:
        // jumping also turns the page of the e-mail under the cursor, as the
        // game's Space key does both
        if (a == VPA_JUMP)
            email_pad_page();
        break;
    case KIND_PRESS:
        actions[a].func(0, 0, actions[a].data);
        break;
    case KIND_FIRE:
        if (view3d_pad_in_view()) {
            view3d_pad_fire(1);
        } else {
            clicked[b] = CLICK_RIGHT;
            VitaPadClick(TRUE, TRUE, FALSE);
        }
        break;
    case KIND_CLICK:
        VitaPadClick(FALSE, TRUE, FALSE);
        break;
    case KIND_AIMED:
        // off the view, on the screen's other parts, as the mouse: the use a click,
        // the quick use a shift click (the inventory's and the MFDs' pick up)
        if (a == VPA_LOOK_AT)
            view3d_pad_look();
        else if (!view3d_pad_use(a == VPA_QUICK_USE)) {
            clicked[b] = a == VPA_QUICK_USE ? CLICK_SHIFT : CLICK_LEFT;
            VitaPadClick(FALSE, TRUE, clicked[b] == CLICK_SHIFT);
        }
        break;
    default:
        break;
    }
}

static void release(int b) {
    if (!active[b])
        return;
    active[b] = FALSE;
    switch (actions[bound[b]].kind) {
    case KIND_FIRE:
    case KIND_AIMED:
        if (clicked[b] != CLICK_NONE)
            VitaPadClick(clicked[b] == CLICK_RIGHT, FALSE, clicked[b] == CLICK_SHIFT);
        else if (actions[bound[b]].kind == KIND_FIRE)
            view3d_pad_fire(-1);
        clicked[b] = CLICK_NONE;
        break;
    case KIND_CLICK:
        VitaPadClick(FALSE, FALSE, FALSE);
        break;
    default:
        break;
    }
}

// how far a stick axis is pushed between its deadzone and full, -100 to 100
static int stick_percent(int value, int deadzone, int full) {
    int size = abs(value), percent;
    if (size <= deadzone)
        return 0;
    percent = size >= full ? 100 : (size - deadzone) * 100 / (full - deadzone);
    return value < 0 ? -percent : percent;
}

// free look as it was when cyberspace began, given back when it ends;
// cleared by a load or a new game (setup.c), which turn free look off
int mlook_before_cyber = FALSE;

// Going into cyberspace or out of it. In there free look is off, as the right stick
// always steers, and the cursor lives at the centre, where R fires and L uses; a
// touch moves it, and it goes back once a double tap can't follow
// (CyberRecentreCursor(), sdl_events.c). The controls of the side left are let go.
// Checked each frame, and before each physics frame (physics_run()), as the change
// can come between the two.
void vitapad_check_set(void) {
    static uchar was_cyber = FALSE;
    uchar cyber = vita_in_cyberspace();

    if (cyber == was_cyber)
        return;
    was_cyber = cyber;
    physics_set_player_controls(JOYST_CONTROL_BANK, 0, 0, 0, 0, 0, 0);
    mlook_vel_x = mlook_vel_y = 0;
    if (cyber) {
        mlook_before_cyber = mlook_enabled;
        if (mlook_enabled) {
            mlook_enabled = FALSE;
            SDL_SetRelativeMouseMode(SDL_FALSE);
        }
        middleize_mouse();
    } else {
        if (mlook_before_cyber && !mlook_enabled)
            mouse_look_toggle();
        mlook_before_cyber = FALSE;
    }
}

// The left stick on foot
static void walk(int *controls) {
    int x, y, forward;

    VitaPadLeftStick(&x, &y);
    forward = -stick_percent(y, MOVE_DEADZONE, MOVE_FULL);
    controls[CONTROL_YVEL] = forward > 0 ? forward : forward / 2;
    controls[CONTROL_XVEL] = stick_percent(x, MOVE_DEADZONE, MOVE_FULL) / 2;
}

static int look_speed(int percent) {
    // the look speed slider (0 to 25, 10 by default) scales turning and pitching on
    // the on-foot curve (ProcessControllerAxisMotion(), sdl_events.c): 5 + speed, here
    // over 15, so 10 is the keys' speed at full push and 0 a third of it. No faster
    // than the keys, the game's most.
    int v = percent * (5 + gShockPrefs.controllerAimingSpeed) / 15;
    return v > CONTROL_MAX_VAL ? CONTROL_MAX_VAL : v < -CONTROL_MAX_VAL ? -CONTROL_MAX_VAL : v;
}

// The sticks and the gyro in cyberspace: twin-stick flight. The left stick up or
// down flies forward, its left and right roll; the right stick turns and pitches,
// up looking up as on foot (invert-mousey flips it), and so does the gyro.
static void fly(int *controls) {
    int x, y, gx, gy;

    VitaPadLeftStick(&x, &y);
    controls[CONTROL_ZVEL] = abs(stick_percent(y, CYBER_THRUST_DEADZONE, CYBER_FULL)) * MAX_JUMP_CONTROL / 100;
    controls[CONTROL_XVEL] = stick_percent(x, CYBER_ROLL_DEADZONE, CYBER_FULL);

    VitaPadRightStick(&x, &y);
    controls[CONTROL_XYROT] = look_speed(stick_percent(x, CYBER_TURN_DEADZONE, CYBER_FULL));
    controls[CONTROL_YVEL] = look_speed(stick_percent(y, CYBER_TURN_DEADZONE, CYBER_FULL));
    if (gShockPrefs.goInvertMouseY)
        controls[CONTROL_YVEL] = -controls[CONTROL_YVEL];

    // as free look (mouse_look_physics()): see physics_run() in physics.c
    VitaPadGyro(&gx, &gy);
    mlook_vel_x = -gx;
    mlook_vel_y = gShockPrefs.goInvertMouseY ? gy : -gy;
}

// The buttons held: their controls over the sticks', and automatic fire
static void hold_buttons(int *controls, int set) {
    int b;

    for (b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++) {
        // one held since the other set does nothing more until it's pressed again
        if ((!active[b] && !tapped[b]) || bound_set[b] != set)
            continue;
        switch (actions[bound[b]].kind) {
        case KIND_HOLD: {
            int control = actions[bound[b]].control, value = actions[bound[b]].value;
            // in cyberspace the sticks have the same controls: the stronger wins
            if (set == IN_FOOT || abs(value) > abs(controls[control]))
                controls[control] = value;
            // back upright once let go, as with the keys (physics_run() resets it)
            if (control == CONTROL_XZROT)
                physics_set_relax(CONTROL_XZROT, TRUE);
            break;
        }
        case KIND_FIRE:
            // held: automatic weapons keep firing, as with the mouse's button
            if (active[b] && !tapped[b] && clicked[b] == CLICK_NONE)
                view3d_pad_fire(0);
            break;
        default:
            break;
        }
    }
}

// The full map: the D-pad and the left stick scroll it
static void scroll_map(void) {
    static const struct {
        uchar button;
        signed char x, y;
    } dpad[] = {
        {SDL_CONTROLLER_BUTTON_DPAD_UP, 0, -100},
        {SDL_CONTROLLER_BUTTON_DPAD_DOWN, 0, 100},
        {SDL_CONTROLLER_BUTTON_DPAD_LEFT, -100, 0},
        {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 100, 0},
    };
    int i, x, y;

    VitaPadLeftStick(&x, &y);
    x = stick_percent(x, MOVE_DEADZONE, MOVE_FULL);
    y = stick_percent(y, MOVE_DEADZONE, MOVE_FULL);
    for (i = 0; i < 4; i++) {
        if (held[dpad[i].button] && pressed_on[dpad[i].button] == SCREEN_MAP) {
            if (dpad[i].x)
                x = dpad[i].x;
            if (dpad[i].y)
                y = dpad[i].y;
        }
    }
    amap_scroll(x, y);
}

void vitapad_frame(void) {
    int i, b, set;
    int controls[DEGREES_OF_FREEDOM] = {0};

    menu_frame();
    if (screen_in_front() == SCREEN_MAP)
        scroll_map();

    vitapad_check_set();
    for (i = 0; i < queued; i++) {
        if (queue[i].down)
            press(queue[i].button);
        else
            release(queue[i].button);
    }
    queued = 0;
    // a release the full queue lost
    for (b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++)
        if (active[b] && !held[b] && !tapped[b])
            release(b);
    vitapad_check_set(); // a press can be what goes in

    set = current_set();
    if (playing()) {
        if (set == IN_CYBER)
            fly(controls);
        else
            walk(controls);
        hold_buttons(controls, set);
    }
    memset(tapped, 0, sizeof(tapped));

    physics_set_player_controls(JOYST_CONTROL_BANK, controls[CONTROL_XVEL], controls[CONTROL_YVEL],
                                controls[CONTROL_ZVEL], controls[CONTROL_XYROT], controls[CONTROL_YZROT],
                                controls[CONTROL_XZROT]);
    if (set == IN_FOOT)
        limit_control_fatigue(JOYST_CONTROL_BANK);
}
