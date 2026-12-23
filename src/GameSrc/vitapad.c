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

// The Vita's buttons and left stick during play, on foot: each button does one of
// the game's actions, called directly, and the stick walks, analog, through the
// joystick control bank. Nothing here is sent as a PC key.
//
// sdl_events.c reads the pad: it gives the buttons pressed during play (see
// vitapad_wants_buttons()) to vitapad_button(), which queues them for
// vitapad_frame(), run by mainloop() right after pump_events(). Presses made in
// the menus, cutscenes, the automap, the waits of the e-mails and in cyberspace
// still go its old way, as keys (sdl_events.c, HandleControllerButtonEvent()).
// The right stick and the gyro still move the cursor or look, in sdl_events.c
// and mouselook.c.

#include <stdlib.h>
#include <string.h>
#include <SDL.h>

#include "vitapad.h"
#include "input.h"
#include "mainloop.h"
#include "mfdext.h"
#include "mouselook.h"
#include "physics.h"
#include "player.h"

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

uchar vitapad_main_pump;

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

typedef enum {
    KIND_NONE,
    KIND_HOLD,  // a control while held
    KIND_FIRE,  // at the cursor: the right button, to the 3D view only, a right click elsewhere
    KIND_CLICK, // the left button at the cursor, anywhere
    KIND_AIMED, // at the cursor: in the 3D view directly, a click elsewhere
    KIND_PRESS  // a function, once a press
} ActionKind;

static const struct {
    const char *name; // in the bindings file (to come)
    ActionKind kind;
    PadFunc func; // KIND_PRESS: called once a press, with data
    intptr_t data;
    int control, value; // KIND_HOLD: the control, and its value while held
} actions[VPA_COUNT] = {
    [VPA_NONE] = {"none", KIND_NONE},

    // the keys' values (movekeys.c): jump, lean, look and turn
    [VPA_JUMP] = {"jump", KIND_HOLD, NULL, 0, CONTROL_ZVEL, MAX_JUMP_CONTROL},
    [VPA_LEAN_LEFT] = {"lean_left", KIND_HOLD, NULL, 0, CONTROL_XZROT, -CONTROL_MAX_VAL},
    [VPA_LEAN_RIGHT] = {"lean_right", KIND_HOLD, NULL, 0, CONTROL_XZROT, CONTROL_MAX_VAL},
    [VPA_LOOK_UP] = {"look_up", KIND_HOLD, NULL, 0, CONTROL_YZROT, CONTROL_MAX_VAL},
    [VPA_LOOK_DOWN] = {"look_down", KIND_HOLD, NULL, 0, CONTROL_YZROT, -CONTROL_MAX_VAL},
    [VPA_TURN_LEFT] = {"turn_left", KIND_HOLD, NULL, 0, CONTROL_XYROT, -CONTROL_MAX_VAL / 2},
    [VPA_TURN_RIGHT] = {"turn_right", KIND_HOLD, NULL, 0, CONTROL_XYROT, CONTROL_MAX_VAL / 2},

    [VPA_FIRE] = {"fire", KIND_FIRE},
    [VPA_CLICK] = {"click", KIND_CLICK},
    [VPA_USE] = {"use", KIND_AIMED},
    [VPA_QUICK_USE] = {"quick_use", KIND_AIMED},
    [VPA_LOOK_AT] = {"look_at", KIND_AIMED},

    [VPA_STANCE_CYCLE] = {"stance_cycle", KIND_PRESS, stance_cycle_func, 0},
    [VPA_STAND] = {"stand", KIND_PRESS, posture_hotkey_func, 0},
    [VPA_CROUCH] = {"crouch", KIND_PRESS, posture_hotkey_func, 1},
    [VPA_PRONE] = {"prone", KIND_PRESS, posture_hotkey_func, 2},
    [VPA_NEXT_WEAPON] = {"next_weapon", KIND_PRESS, cycle_weapons_func, 1},
    [VPA_PREV_WEAPON] = {"previous_weapon", KIND_PRESS, cycle_weapons_func, -1},
    [VPA_RELOAD] = {"reload", KIND_PRESS, reload_weapon_hotkey, 0},
    [VPA_SWAP_AMMO] = {"swap_ammo", KIND_PRESS, reload_weapon_hotkey, 1},
    [VPA_ARM_GRENADE] = {"arm_grenade", KIND_PRESS, arm_grenade_hotkey, 0},
    [VPA_SELECT_GRENADE] = {"select_grenade", KIND_PRESS, select_grenade_hotkey, 0},
    [VPA_USE_DRUG] = {"use_drug", KIND_PRESS, use_drug_hotkey, 0},
    [VPA_SELECT_DRUG] = {"select_drug", KIND_PRESS, select_drug_hotkey, 0},
    [VPA_FREE_LOOK] = {"free_look", KIND_PRESS, toggle_mouse_look, TRUE},
    [VPA_OPTIONS] = {"options", KIND_PRESS, wrapper_options_func, TRUE},
    [VPA_FULL_VIEW] = {"full_view", KIND_PRESS, change_mode_func, FULLSCREEN_LOOP},
    [VPA_NORMAL_VIEW] = {"normal_view", KIND_PRESS, change_mode_func, GAME_LOOP},
    [VPA_MAP_VIEW] = {"map_view", KIND_PRESS, change_mode_func, AUTOMAP_LOOP},
    [VPA_CLEAR_FULLSCREEN] = {"clear_fullscreen", KIND_PRESS, clear_fullscreen_func, 0},
    [VPA_HELP_OVERLAY] = {"help_overlay", KIND_PRESS, olh_overlay_func, (intptr_t)&olh_overlay_on},
    [VPA_OBJECT_HELP] = {"object_help", KIND_PRESS, toggle_olh_func, 0},
    [VPA_HUD_COLOR] = {"hud_color", KIND_PRESS, hud_color_bank_cycle, 0},
    [VPA_MUSIC] = {"music", KIND_PRESS, toggle_music_func, 0},
    [VPA_CANCEL_AUDIOLOG] = {"cancel_audiolog", KIND_PRESS, audiolog_cancel_func, 0},

    // hardware, by its number (hw_hotkey_callback(), wares.c)
    [VPA_BIOSCAN] = {"bioscan", KIND_PRESS, hw_hotkey_callback, 5},
    [VPA_FULLSCREEN_HW] = {"fullscreen_hardware", KIND_PRESS, hw_hotkey_callback, 10},
    [VPA_VIEW_360] = {"view_360", KIND_PRESS, hw_hotkey_callback, 2},
    [VPA_LANTERN] = {"lantern", KIND_PRESS, hw_hotkey_callback, 9},
    [VPA_SHIELD] = {"shield", KIND_PRESS, hw_hotkey_callback, 7},
    [VPA_INFRARED] = {"infrared", KIND_PRESS, hw_hotkey_callback, 0},
    [VPA_NAV_UNIT] = {"nav_unit", KIND_PRESS, hw_hotkey_callback, 6},
    [VPA_DATA_READER] = {"data_reader", KIND_PRESS, hw_hotkey_callback, 8},
    [VPA_BOOSTER] = {"booster", KIND_PRESS, hw_hotkey_callback, 12},
    [VPA_JUMPJETS] = {"jumpjets", KIND_PRESS, hw_hotkey_callback, 13},

    [VPA_MFD_LEFT_1] = {"mfd_left_1", KIND_PRESS, mfd_button_func, MFD_LEFT * 16 + 0},
    [VPA_MFD_LEFT_2] = {"mfd_left_2", KIND_PRESS, mfd_button_func, MFD_LEFT * 16 + 1},
    [VPA_MFD_LEFT_3] = {"mfd_left_3", KIND_PRESS, mfd_button_func, MFD_LEFT * 16 + 2},
    [VPA_MFD_LEFT_4] = {"mfd_left_4", KIND_PRESS, mfd_button_func, MFD_LEFT * 16 + 3},
    [VPA_MFD_LEFT_5] = {"mfd_left_5", KIND_PRESS, mfd_button_func, MFD_LEFT * 16 + 4},
    [VPA_MFD_RIGHT_1] = {"mfd_right_1", KIND_PRESS, mfd_button_func, MFD_RIGHT * 16 + 0},
    [VPA_MFD_RIGHT_2] = {"mfd_right_2", KIND_PRESS, mfd_button_func, MFD_RIGHT * 16 + 1},
    [VPA_MFD_RIGHT_3] = {"mfd_right_3", KIND_PRESS, mfd_button_func, MFD_RIGHT * 16 + 2},
    [VPA_MFD_RIGHT_4] = {"mfd_right_4", KIND_PRESS, mfd_button_func, MFD_RIGHT * 16 + 3},
    [VPA_MFD_RIGHT_5] = {"mfd_right_5", KIND_PRESS, mfd_button_func, MFD_RIGHT * 16 + 4},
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

// The left stick: no walking within MOVE_DEADZONE of the centre, full speed from
// MOVE_FULL on (of 32767), so running needs no push to the very edge. Forward goes
// up to the run, back and sideways up to the keys' walk (half of it).
enum {
    MOVE_DEADZONE = 7000,
    MOVE_FULL = 31000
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

static int playing(void) {
    return (_current_loop == GAME_LOOP || _current_loop == FULLSCREEN_LOOP) && !game_paused &&
           !wrapper_panel_on && !olh_overlay_on && !vita_in_cyberspace();
}

int vitapad_wants_buttons(void) { return vitapad_main_pump && playing(); }

void vitapad_button(int button, int down) {
    if (button < 0 || button >= SDL_CONTROLLER_BUTTON_MAX)
        return;
    held[button] = down != 0;
    if (queued < QUEUE_SIZE) {
        queue[queued].button = button;
        queue[queued].down = down != 0;
        queued++;
    }
}

static void press(int b) {
    VitaPadAction a = foot_binds[b];

    bound[b] = a;
    if (!playing() || a == VPA_NONE)
        return;
    active[b] = TRUE;
    tapped[b] = TRUE;
    switch (actions[a].kind) {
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

// how far a stick axis is pushed between the deadzone and full, -100 to 100
static int move_percent(int value) {
    int size = abs(value), percent;
    if (size <= MOVE_DEADZONE)
        return 0;
    percent = size >= MOVE_FULL ? 100 : (size - MOVE_DEADZONE) * 100 / (MOVE_FULL - MOVE_DEADZONE);
    return value < 0 ? -percent : percent;
}

void vitapad_frame(void) {
    int i, b;
    int controls[DEGREES_OF_FREEDOM] = {0};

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

    if (vita_in_cyberspace()) {
        // the joystick bank is vita_cyber_controls()'s there (mouselook.c)
        memset(tapped, 0, sizeof(tapped));
        return;
    }

    if (playing()) {
        int x, y, forward;

        VitaPadLeftStick(&x, &y);
        forward = -move_percent(y);
        controls[CONTROL_YVEL] = forward > 0 ? forward : forward / 2;
        controls[CONTROL_XVEL] = move_percent(x) / 2;

        for (b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++) {
            if (!active[b] && !tapped[b])
                continue;
            switch (actions[bound[b]].kind) {
            case KIND_HOLD:
                controls[actions[bound[b]].control] = actions[bound[b]].value;
                // back upright once let go, as with the keys (physics_run() resets it)
                if (actions[bound[b]].control == CONTROL_XZROT)
                    physics_set_relax(CONTROL_XZROT, TRUE);
                break;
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
    memset(tapped, 0, sizeof(tapped));

    physics_set_player_controls(JOYST_CONTROL_BANK, controls[CONTROL_XVEL], controls[CONTROL_YVEL],
                                controls[CONTROL_ZVEL], controls[CONTROL_XYROT], controls[CONTROL_YZROT],
                                controls[CONTROL_XZROT]);
    limit_control_fatigue(JOYST_CONTROL_BANK);
}
