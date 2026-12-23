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
 * $Source: r:/prj/cit/src/RCS/mainloop.c $
 * $Revision: 1.42 $
 * $Author: xemu $
 * $Date: 1994/11/09 02:09:05 $
 */

/*
 * Citadel main loops
 *
 * The idea here is that we have a separate loop for each game mode/setup
 * There is a 4/12 bit change flag which is 4 global and 12 local
 * The global loop checks OS and input
 * Then calls the local loop, which does it's internal inlined functions
 *  and then processes it's change flags
 * The global loop then gets control and does it's own change flags
 * If you want to switch modes/loops you call change_loop which both sets
 *  global change bit 3 as well setting some variables.  When the main loop
 *  reaches the bottom it triggers on change bit 3 and calls the switch code
 */

#define __MAINLOOP_SRC

#include <stdio.h>

#include "InitMac.h"
#include "Shock.h"
#include "VitaGpu.h"
#include "amaploop.h"
#include "cutsloop.h"
#include "game_screen.h"
#include "fullscrn.h"
#include "loops.h"
#include "fullamap.h"
#include "input.h"
#include "sdl_events.h"
#include "setup.h"
#include "status.h"
#include "resimage.h"
#include "tickcount.h"
#include "tools.h"
#include "vitapad.h"
#include "vprof.h"
#include "wrapper.h"

// how is the game doing, anyway, set to true at end of time
uchar cit_success = FALSE;

// are we "paused"
uchar game_paused = FALSE;

frc *_current_fr_context;
short _current_loop = SETUP_LOOP; /* which loop we currently are */
short _current_3d_flag = DEMOVIEW_UPDATE;
LGRegion *_current_view = NULL;
uint _change_flag = 0;   /* change flags for loop */
uint _static_change = 0; /* current static changes */
short _new_mode = 0;     /* mode to change to, if any */
short _last_mode = 0;    /* last mode, if you want to change back to it */
uchar time_passes = TRUE;
uchar physics_running = TRUE;
uchar anim_on = TRUE;
uchar always_render = FALSE;
uchar pal_fx_on = TRUE;

// Note that in the shipping version, the edit_loop stuff should never
// get called, but needs to be SOMETHING as a place holder
// void
// (*citadel_loops[])(void)={game_loop,game_loop,game_loop,game_loop,setup_loop,game_loop,cutscene_loop,game_loop,automap_loop};
// void
// (*enter_modes[])(void)={screen_start,fullscreen_start,screen_start,screen_start,setup_start,screen_start,cutscene_start,fullscreen_start,amap_start};
// void (*exit_modes[])(void)={screen_exit,fullscreen_exit,screen_exit,
// screen_exit,setup_exit,screen_exit,cutscene_exit,fullscreen_exit,amap_exit};

void (*citadel_loops[])(void) = {game_loop, game_loop, game_loop, game_loop, setup_loop, game_loop, cutscene_loop, game_loop, automap_loop};
void (*enter_modes[])(void) = {screen_start, fullscreen_start, NULL, NULL, setup_start, NULL, cutscene_start, fullscreen_start, amap_start};
void (*exit_modes[])(void) = {screen_exit, fullscreen_exit, NULL, NULL, setup_exit, NULL, cutscene_exit, fullscreen_exit, amap_exit};

void loopmode_switch(short *cmode) {
    // Actually switch mode
    VitaSyncView(); // the screens from here on are drawn on the screen buffer
    vgpu_view_forget(); // and they aren't the view: no smooth shadows over them
    _last_mode = *cmode;
    (*exit_modes[_last_mode])();
    *cmode = _new_mode;
    _static_change = 0;
    if (*cmode >= 0)
        (*enter_modes[*cmode])();
}

void loopmode_enter(short loopmode) { (*enter_modes[loopmode])(); }

extern void MousePollProc(void);
void mainloop(int argc, char *argv[]) {
    while (_current_loop >= 0 && gPlayingGame) {
        VPROF_FRAME_BEGIN();
        gShockTicks = TickCount();
        // (noted for the profiler, as the other untimed parts of this loop:
        // some frames have 23 ms outside every timer)
        VPROF_NOTE("resimage_poll", NULL, 0, 0, resimage_poll()); // the art files read into memory since the last frame

        if (!(_change_flag & (ML_CHG_BASE << 1)))
            loopLine(ML | 1, VPROF_RUN(VPROF_INPUT, input_chk())); // go get the UI stuff going

        // DG: at the beginning of each frame, get all the events from SDL
        vitapad_main_pump = TRUE; // the buttons pressed now can be the game's
        VPROF_RUN(VPROF_INPUT, pump_events());
        vitapad_main_pump = FALSE;
        // and what they and the left stick do during play
        VPROF_RUN(VPROF_INPUT, vitapad_frame());

        // Run the loop
        (*citadel_loops[_current_loop])();

        if (globalChanges) // really, only loopmode_switch (the <<3 case)
        {                  // will be in the game
            // if (_change_flag&(ML_CHG_BASE<<0)) { loopLine(ML|0x10,loop_debug()); }
            if (_change_flag & (ML_CHG_BASE << 3)) {
                loopLine(ML | 0x13, VPROF_NOTE("loopmode_switch", NULL, 0, 0, loopmode_switch(&_current_loop)));
            }
            chg_unset_flg(ML_CHG_BASE << 3);
        }
        // OR in the static change flags...
        chg_set_flg(_static_change);

        VPROF_NOTE("MousePollProc", NULL, 0, 0, MousePollProc()); // update the cursor, was 35 times/sec originally

        VPROF_NOTE("status_bio_update", NULL, 0, 0, status_bio_update());
        VPROF_NOTE("ZoomDrawProc", NULL, 0, 0, ZoomDrawProc(FALSE)); //draw zoom rectangle if enabled; if not, returns immediately

        VPROF_RUN(VPROF_PRESENT, SDLDraw());

        VPROF_NOTE("ZoomDrawProc", NULL, 1, 0, ZoomDrawProc(TRUE)); //erase zoom rectangle if enabled; if not, returns immediately
        VPROF_FRAME_END();
    }

    cit_success = TRUE;
    // hit them atexit's
}

errtype static_change_copy() {
    if (always_render)
        chg_set_sta(_current_3d_flag);
    else
        chg_unset_sta(_current_3d_flag);
    return (OK);
}
