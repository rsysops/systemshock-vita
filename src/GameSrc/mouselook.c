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

#include <SDL.h>

#include "leanmetr.h"
#include "mouselook.h"
#include "mouse.h"
#include "player.h"
#include "physics.h"
#include "objsim.h"
#include "Prefs.h"

float mlook_hsens = 250;
float mlook_vsens = 50;

int mlook_vel_x, mlook_vel_y;

extern uchar game_paused;
extern short mouseInstantX, mouseInstantY;
extern int32_t eye_mods[3];

extern SDL_Window *window;
extern SDL_Renderer *renderer;

void middleize_mouse(void);
void get_mouselook_vel(int *vx, int *vy);

int mlook_enabled = FALSE;

void mouse_look_physics() {

    if (game_paused || !global_fullmap || !mlook_enabled)
        return;

    middleize_mouse();

    int mvelx, mvely;
    get_mouselook_vel(&mvelx, &mvely);

    if (global_fullmap->cyber) {
        // see physics_run() in physics.c
        mlook_vel_x = -mvelx;
        mlook_vel_y = -mvely;
    } else {
        // player head controls
        mvelx *= -mlook_hsens;
        mvely *= (gShockPrefs.goInvertMouseY ? mlook_vsens : -mlook_vsens);

        if (mvely != 0) {
            // Moving the eye up angle is easy
            fix pos = player_struct.eye_pos + mvely;
            player_set_eye_fixang(pos);
            physics_set_relax(CONTROL_YZROT, FALSE);
        }

        if (mvelx != 0) {
            Obj *cobj = &objs[PLAYER_OBJ];

            // Turning the player is harder, need to update the physics state

            // Grab physics state
            State current_state;
            EDMS_get_state(objs[PLAYER_OBJ].info.ph, &current_state);

            // Turn us a bit
            current_state.alpha += mvelx;

            // Now put the player there
            EDMS_holistic_teleport(objs[PLAYER_OBJ].info.ph, &current_state);
        }
    }
}

bool TriggerRelMouseMode = FALSE;

void mouse_look_toggle(void) {
    mlook_enabled = !mlook_enabled;

    if (mlook_enabled) {
        SDL_SetRelativeMouseMode(SDL_TRUE);

        // throw away this first relative mouse reading
        int mvelx, mvely;
        get_mouselook_vel(&mvelx, &mvely);
    } else {
        SDL_SetRelativeMouseMode(SDL_FALSE);

        int w, h;
        SDL_GetWindowSize(window, &w, &h);
        SDL_WarpMouseInWindow(window, w / 2, h / 2);

        TriggerRelMouseMode = TRUE;
    }
}

void mouse_look_off(void) {
    if (mlook_enabled) {
        mlook_enabled = FALSE;

        SDL_SetRelativeMouseMode(SDL_FALSE);

        int w, h;
        SDL_GetWindowSize(window, &w, &h);
        SDL_WarpMouseInWindow(window, w / 2, h / 2);

        TriggerRelMouseMode = TRUE;
    }
}

void mouse_look_unpause(void) {
    if (mlook_enabled) {
        SDL_SetRelativeMouseMode(SDL_TRUE);

        // throw away this first relative mouse reading
        int mvelx, mvely;
        get_mouselook_vel(&mvelx, &mvely);
    }
}

// ---------------------------------------------------------------------------
// The Vita's cyberspace controls: twin-stick flight, analog, through the
// joystick control bank (unused otherwise). Left stick up flies forward, its
// left and right roll; the right stick turns and pitches, up looking up as on
// foot (invert-mousey flips it); the gyro turns and pitches through
// mlook_vel_x/y, as free look did. The cursor lives at the centre, where R fires
// and L uses; a touch moves it, and it goes back once a double tap can't follow
// (CyberRecentreCursor(), sdl_events.c). On foot the sticks send keys as before.

void VitaCyberAxes(int *thrust, int *roll, int *turn, int *pitch);
void VitaCyberGyro(int *vx, int *vy);

// free look as it was when cyberspace began, given back when it ends;
// cleared by a load or a new game (setup.c), which turn free look off
int mlook_before_cyber = FALSE;

int vita_in_cyberspace(void) { return global_fullmap && global_fullmap->cyber; }

static byte cyber_control(int percent, int max) {
    int v = percent * max / 100;
    if (v > max)
        v = max;
    else if (v < -max)
        v = -max;
    return (byte)v;
}

void vita_cyber_controls(void) {
    static uchar was_cyber = FALSE;
    uchar cyber = vita_in_cyberspace();

    if (cyber != was_cyber) {
        was_cyber = cyber;
        if (cyber) {
            mlook_before_cyber = mlook_enabled;
            if (mlook_enabled) {
                mlook_enabled = FALSE;
                SDL_SetRelativeMouseMode(SDL_FALSE);
            }
            middleize_mouse();
        } else {
            physics_set_player_controls(JOYST_CONTROL_BANK, 0, 0, 0, 0, 0, 0);
            mlook_vel_x = mlook_vel_y = 0;
            if (mlook_before_cyber && !mlook_enabled)
                mouse_look_toggle();
            mlook_before_cyber = FALSE;
        }
    }
    if (!cyber || game_paused)
        return;

    int thrust, roll, turn, pitch;
    VitaCyberAxes(&thrust, &roll, &turn, &pitch);

    // the look speed slider (0 to 25, 10 by default) scales turning and pitching on
    // the on-foot curve (ProcessControllerAxisMotion(), sdl_events.c): 5 + speed, here
    // over 15, so 10 is the keys' speed at full push and 0 a third of it
    int speed = 5 + gShockPrefs.controllerAimingSpeed;
    turn = turn * speed / 15;
    pitch = pitch * speed / 15;
    if (gShockPrefs.goInvertMouseY)
        pitch = -pitch;

    // thrust as M_THRUST at most, roll as M_ROLLRIGHT/M_ROLLLEFT (stick left = D-pad left),
    // turn as M_BANKLEFT/M_BANKRIGHT, pitch up as M_CLIMB (movekeys.c)
    physics_set_player_controls(JOYST_CONTROL_BANK, cyber_control(roll, CONTROL_MAX_VAL),
                                cyber_control(pitch, CONTROL_MAX_VAL), cyber_control(thrust, CONTROL_MAX_VAL / 2),
                                cyber_control(turn, CONTROL_MAX_VAL), CONTROL_NO_CHANGE, CONTROL_NO_CHANGE);

    if (!mlook_enabled) {
        int gx, gy;
        VitaCyberGyro(&gx, &gy);
        // as mouse_look_physics(): see physics_run() in physics.c
        mlook_vel_x = -gx;
        mlook_vel_y = gShockPrefs.goInvertMouseY ? gy : -gy;
    }
}
