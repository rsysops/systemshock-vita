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
 * $Source: r:/prj/cit/src/RCS/physics.c $
 * $Revision: 1.259 $
 * $Author: xemu $
 * $Date: 1994/11/10 16:05:25 $
 *
 */

#define __PHYSICS_SRC

#include <stdlib.h>
#include <string.h>

#include "ai.h"
#include "combat.h"
#include "criterr.h"
#include "cyber.h"
#include "cybmem.h"
#include "cybstrng.h"
#include "damage.h"
#include "diffq.h" // for time limit
#include "drugs.h"
#include "effect.h"
#include "faketime.h"
#include "framer8.h"
#include "froslew.h"
#include "grenades.h"
#include "ice.h"
#include "input.h"
#include "leanmetr.h"
#include "loops.h"
#include "lvldata.h"
#include "map.h"
#include "mapflags.h"
#include "musicai.h"
#include "objbit.h"
#include "objects.h"
#include "objsim.h"
#include "objprop.h"
#include "objuse.h"
#include "otrip.h"
#include "physics.h"
#include "physunit.h"
#include "player.h"
#include "render.h"
#include "sfxlist.h"
#include "tilename.h"
#include "tools.h"
#include "trigger.h"
#include "wares.h"
#include "weapons.h"
#include "mouselook.h"
#include "vitapad.h"
#include "vprof.h"

#define EXPAND_FIX(x) fix_int(x), fix_frac(x)

#define sqr(fixval) (fix_mul(fixval, fixval))

// INTERNAL PROTOTYPES
// --------------------
uchar safety_net_wont_you_back_me_up(ObjID oid);
void add_edms_delete(int ph);
errtype compare_locs(void);
void relax_axis(int axis);
void terrain_object_collide(physics_handle src, ObjID target);
errtype run_cspace_collisions(ObjID obj, ObjID exclude, ObjID exclude2);

// STANDARD MODELS
// ---------------

#define STANDARD_HARDNESS  fix_make(15, 0)
#define STANDARD_ROUGHNESS fix_make(5, 0)
#define STANDARD_PEP       fix_make(5, 0)
#define DEFAULT_SIZE       (FIX_UNIT / 2)
#define STANDARD_HEIGHT    fix_make(0, 0xbd00)

TerrainData terrain_info;
State standard_state;

Robot standard_robot = {STANDARD_MASS, DEFAULT_SIZE, STANDARD_HARDNESS, STANDARD_PEP, STANDARD_GRAVITY, FALSE};

Pelvis standard_pelvis = {STANDARD_MASS,   DEFAULT_SIZE, STANDARD_HARDNESS, STANDARD_PEP, STANDARD_GRAVITY,
                          STANDARD_HEIGHT, FALSE};

Dirac_frame standard_dirac = {
    STANDARD_MASS,   STANDARD_HARDNESS, STANDARD_ROUGHNESS, STANDARD_GRAVITY,
};

extern ObjID physics_handle_id[];
extern int physics_handle_max;

#define check_up(num)

cams *motion_cam = NULL; // what to move, default null is the default camera

// CONTROLS
// --------

byte player_controls[CONTROL_BANKS][DEGREES_OF_FREEDOM] = {
    {0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0}
};

long old_ticks;

// Collision callback testing....
void cit_collision_callback(physics_handle C, physics_handle V, int32_t bad, int32_t DATA1, int32_t DATA2, fix location[3]);
void cit_awol_callback(physics_handle caller);
void cit_autodestruct_callback(physics_handle caller);

// mapping from physics controls to camera controls
int ctrl2cam[DEGREES_OF_FREEDOM] = {EYE_X, EYE_Y, EYE_Z, EYE_H, EYE_P, EYE_B};

#define SLEW_SCALE_N 16
#define SLEW_SCALE_D 100

#define MAX_EDMS_DELETE_OBJS 50

short safety_fail_oid = -1;
uchar safety_fail_count = 0;
#define SECRET_NET_OUT_P(x, y) (x > 0x20)
#define TOGGLEABLE_SNET

uchar safety_net_on = TRUE;
short curr_edms_del = 0;
short edms_delete_queue[MAX_EDMS_DELETE_OBJS];

uchar safety_net_wont_you_back_me_up(ObjID oid) {
    obj_move_to(oid, &objs[oid].loc, TRUE);
    if (safety_fail_oid == oid) {
        safety_fail_oid = -1;
        return FALSE;
    }
    if (oid == PLAYER_OBJ)
        safety_fail_oid = oid;
    else if (safety_fail_oid == -1)
        safety_fail_oid = oid;
    safety_fail_count = 3;
    return TRUE;
}

void add_edms_delete(int ph) {
    int i = 0;
    uchar bad = FALSE;

    for (i = 0; i < curr_edms_del; i++)
        if (edms_delete_queue[i] == ph)
            bad = TRUE;

    if (ph == -1)
        bad = TRUE;

    if (!bad) {
        edms_delete_queue[curr_edms_del] = ph;
        curr_edms_del++;
        objs[physics_handle_id[ph]].info.ph = -1;
        physics_handle_id[ph] = OBJ_NULL;
    }
}

void edms_delete_go() {
    int i;
    for (i = 0; i < curr_edms_del; i++) {
        if (edms_delete_queue[i] != -1)
            EDMS_kill_object(edms_delete_queue[i]);
        edms_delete_queue[i] = -1;
    }
    curr_edms_del = 0;
}

void get_phys_state(int ph, State *new_state, ObjID id) {
    char use_mod = EDMS_ROBOT;
    if (id != OBJ_NULL) {
        use_mod = ObjProps[OPNUM(id)].physics_model;
        // This is hacked on account of the player having 2 physics models.
        // We may want to take an unused critter slot like the lifter bot to be the dirac-player
        // like sonic is our pelvis-player.
        if (id == PLAYER_OBJ)
            use_mod = (global_fullmap->cyber) ? EDMS_DIRAC : EDMS_PELVIS;
    }
    switch (use_mod) {
    case EDMS_PELVIS:
        EDMS_get_pelvic_viewpoint(ph, new_state);
        break;
    case EDMS_DIRAC:
        EDMS_get_Dirac_frame_viewpoint(ph, new_state);
        break;
    default:
        EDMS_get_state(ph, new_state);
        break;
    }
}

void physics_zero_all_controls() { LG_memset(player_controls, 0, sizeof(player_controls)); }

errtype physics_set_player_controls(int bank, byte xvel, byte yvel, byte zvel, byte xyrot, byte yzrot, byte xzrot) {
    if (xvel != CONTROL_NO_CHANGE)
        player_controls[bank][CONTROL_XVEL] = xvel;
    if (yvel != CONTROL_NO_CHANGE)
        player_controls[bank][CONTROL_YVEL] = yvel;
    if (zvel != CONTROL_NO_CHANGE)
        player_controls[bank][CONTROL_ZVEL] = zvel;
    if (xyrot != CONTROL_NO_CHANGE)
        player_controls[bank][CONTROL_XYROT] = xyrot;
    if (yzrot != CONTROL_NO_CHANGE)
        player_controls[bank][CONTROL_YZROT] = yzrot;
    if (xzrot != CONTROL_NO_CHANGE)
        player_controls[bank][CONTROL_XZROT] = xzrot;
    return OK;
}

errtype physics_set_one_control(int bank, int num, byte val) {
    if (val != CONTROL_NO_CHANGE)
        player_controls[bank][num] = val;
    return OK;
}

errtype physics_get_one_control(int bank, int num, byte *val) {
    *val = player_controls[bank][num];
    return OK;
}

int old_x = -1, old_y = -1, old_lev = -1;
char old_bits = 0;
extern uchar decon_count;
extern uchar in_deconst;
extern uchar in_peril;

#define TUNNEL_CONTROL_MAX fix_make(0x8, 0)
#define MATCHBOX_SPEED fix_make(0x3F, 0)

// The concept here is that if you want something to happen when the player switches
// square, put it here...

errtype compare_locs(void) {
    MapElem *newElem, *oldElem;
    extern int score_playing;

    if ((old_x != PLAYER_BIN_X) || (old_y != PLAYER_BIN_Y) || (old_lev != player_struct.level)) {
        newElem = MAP_GET_XY(PLAYER_BIN_X, PLAYER_BIN_Y);
        oldElem = MAP_GET_XY(old_x, old_y);

        // Change music
        if (music_on) {
            if (!global_fullmap->cyber) {
                in_deconst = me_bits_deconst(newElem);
                if (!in_deconst)
                    decon_count = 0;
                in_peril = me_bits_peril(newElem);
                if (old_bits != me_bits_music(newElem)) {
                    // (the profiler's notes: what stepping onto a new square costs)
                    VPROF_NOTE("fade_into_location", NULL, PLAYER_BIN_X, PLAYER_BIN_Y,
                               fade_into_location(PLAYER_BIN_X, PLAYER_BIN_Y));
                    old_bits = me_bits_music(newElem);
                }
            }
        }

        // Abort physics if bad karma
        if (physics_running && time_passes && (me_tiletype(newElem) == TILE_SOLID)) {
            physics_running = FALSE;
            critical_error(CRITERR_EXEC | 2);
        }

        // Look for traps
        if (time_passes)
            VPROF_NOTE("check_entrance_triggers", NULL, PLAYER_BIN_X, PLAYER_BIN_Y,
                       check_entrance_triggers(old_x, old_y, PLAYER_BIN_X, PLAYER_BIN_Y));

        VPROF_NOTE("check_hazard_regions", NULL, 0, 0, check_hazard_regions(newElem));

        old_x = PLAYER_BIN_X;
        old_y = PLAYER_BIN_Y;
        old_lev = player_struct.level;
    }

    return (OK);
}

uchar control_relax[DEGREES_OF_FREEDOM];

void physics_set_relax(int axis, uchar relax) { control_relax[axis] = relax; }

void relax_axis(int axis) {
    switch (axis) {
    case CONTROL_XZROT:
        player_set_lean(0, player_struct.leany);
        break;
    case CONTROL_YZROT:
        player_set_eye(0);
        break;
    }
}

static ubyte crouch_controls[NUM_POSTURES] = {0, 6, 10};

#define CSPACE_COLLIDE_DIST 0xD0
#define CSPACE_FAR_COLLIDE_DIST 0x120

#define MAX_PITCH_RATE (FIXANG_PI / 4)
#define MAX_LEAN_RATE 400

#define ITER_OBJSPECS(pmo, objspec) \
    for (pmo = (objspec[OBJ_SPEC_NULL]).id; pmo != OBJ_SPEC_NULL; pmo = objspec[pmo].next)

// Yow, we have GOT to be able to make this faster/better... -- Xemu
errtype run_cspace_collisions(ObjID obj, ObjID exclude, ObjID exclude2) {
    ObjRefID oref = me_objref(MAP_GET_XY(OBJ_LOC_BIN_X(objs[obj].loc), OBJ_LOC_BIN_Y(objs[obj].loc)));
    short use_dist;
    while (oref != OBJ_REF_NULL) {
        ObjID oid = objRefs[oref].obj;
        ObjLoc l1 = objs[oid].loc;
        ObjLoc l2 = objs[obj].loc;
        switch (ID2TRIP(oid)) {
        case CYBERTOG1_TRIPLE:
        case CYBERTOG2_TRIPLE:
        case CYBERTOG3_TRIPLE:
            use_dist = CSPACE_FAR_COLLIDE_DIST;
            break;
        default:
            use_dist = CSPACE_COLLIDE_DIST;
            break;
        }
        if ((oid != obj) && (oid != exclude) && (oid != exclude2) && (objs[oid].obclass != CLASS_PHYSICS)) {
            // This really ought to take PX into account!
            if ((abs(l1.x - l2.x) < use_dist) && (abs(l1.y - l2.y) < use_dist) &&
                ((abs(l1.z - l2.z) << SLOPE_SHIFT_D) < use_dist)) {
                obj_cspace_collide(oid, obj);
            }
        }
        oref = objRefs[oref].next;
    }
    return (OK);
}

#define PLAYER_JIGGLE_THRESHOLD 0x3 // this is in objsys coords

#define MAX_SPRINT (fix_make(25, 0))
#define MAX_JOG (fix_make(8, 0))
#define MAX_BOOSTER (fix_make(50, 0))
#define SKATE_ALPHA_CUTOFF (fix_make(8, 0))
#define MAX_BOOSTER_ALPHA (fix_make(40, 0))

// Takes a physics state and converts it into an Objloc
// externed in objsim.c
void state_to_objloc(State *s, ObjLoc *l) {
    l->x = obj_coord_from_fix(s->X);
    l->y = obj_coord_from_fix(s->Y);
    l->z = obj_height_from_fix(s->Z);
    l->h = obj_angle_from_phys(s->alpha);
}


#define CYB_VEL_DELTA 32
#define CYB_VEL_DELTA2 16
ubyte old_head = 0, old_pitch = 0;
short last_deltap = 0, last_deltah = 0;

errtype physics_run(void) {
    int i;

    uchar update = FALSE;
    int deltat = player_struct.deltat;
    fix plr_y, plr_z, time_diff;
    fix plr_alpha;
    State new_state;
    uchar some_move = FALSE;
    extern int fire_kickback;
    extern uchar hack_takeover;
    static long kickback_time = 0; // i bet this static will someday bite our butts, like save/rest mid kickback?
    uchar allow_move = TRUE;

    // Into cyberspace or out of it since vitapad_frame(): the other side's controls let go
    vitapad_check_set();
    // Run the mouse look
    mouse_look_physics();

    // Here we are computing the values of the player's controls
    // from the values of the original control banks.  The value
    // of each control is the average of its non-zero control
    // values from each control bank, or zero if all are zero.
    for (i = 0; i < DEGREES_OF_FREEDOM; i++) {
        int b, n = 0;
        short control = 0;
        for (b = 0; b < CONTROL_BANKS; b++)
            if (player_controls[b][i] != 0) {
                control += player_controls[b][i];
                n++;
            }
        if (n > 0) {
            some_move = TRUE; // should really do the n!=1 for 2 and 4 as shift too
            if (n > 1) {
                control /= n;
            }
        } else if (control_relax[i]) {
            relax_axis(i);
        }
        player_struct.controls[i] = control;
    }
    update = some_move; // well, set one of them only once
    if (physics_running && time_passes) {
        int i;
        ObjID oid;
        int damp;
        fix plr_side;
        fix plr_lean;
        ObjSpecID osid;
        {
            fix crouch = fix_make(0, player_struct.lean_filter_state);
            damp = 3 * sqr(STANDARD_HEIGHT - crouch) / sqr(STANDARD_HEIGHT) + 1;
            // In cyberspace the body's height filter isn't updated (lean_icon(),
            // leanmetr.c), so it kept the height the body had at the terminal: jacking in
            // crouched or prone slowed roll and pitch for the whole trip, down to a quarter
            if (global_fullmap->cyber)
                damp = 1;
        }
        osid = objPhysicss[0].id;
        while (osid != OBJ_SPEC_NULL) {
            // clear the terrain flag

            if (objPhysicss[osid].p3.x > 0)
                objPhysicss[osid].p3.x--;

            // clear the collision flag
            if (objPhysicss[osid].p3.y > 0)
                objPhysicss[osid].p3.y--;

            osid = objPhysicss[osid].next;
        }

        if (motionware_mode == MOTION_SKATES && damp > 1)
            damp--;
        // Here' s where we do leaning.
        if (player_struct.foot_planted) {
            plr_y = plr_alpha = plr_side = 0;
            physics_set_relax(CONTROL_XZROT, FALSE);
        } else {
            byte leanx = player_struct.leanx;
            byte ycntl = player_struct.controls[CONTROL_YVEL];
            short maxlean = (int)(SPRINT_CONTROL_THRESHOLD - abs(ycntl)) * CONTROL_MAX_VAL / SPRINT_CONTROL_THRESHOLD;
            plr_side = fix_make(player_struct.controls[CONTROL_XVEL], 0) / 7 / damp;
            plr_alpha = fix_make(player_struct.controls[CONTROL_XYROT], 0) / -5; // / damp;
            if (ycntl <= SPRINT_CONTROL_THRESHOLD)
                plr_y = ycntl * MAX_JOG / SPRINT_CONTROL_THRESHOLD;
            else
                plr_y = (ycntl - SPRINT_CONTROL_THRESHOLD) * (MAX_SPRINT - MAX_JOG) /
                            (CONTROL_MAX_VAL - SPRINT_CONTROL_THRESHOLD) +
                        MAX_JOG;
            plr_y /= damp;
            physics_set_relax(CONTROL_XZROT, abs((short)leanx) > maxlean);
        }
        if (player_struct.drug_status[DRUG_REFLEX] > 0 && !global_fullmap->cyber) {
            // Increase some controls to reflect smaller timestep
            plr_y = plr_y << 2;
            plr_alpha = plr_alpha << 2;
            plr_side = plr_side << 2;
        }
        switch (motionware_mode) {
        case MOTION_BOOST: {
            plr_y = MAX_BOOSTER;
            // whoop whoop hardcoded version number.
            if (player_struct.hardwarez[CPTRIP(MOTION_HARD_TRIPLE)] < 3) {
                if (plr_alpha < 0)
                    plr_alpha = -MAX_BOOSTER_ALPHA;
                if (plr_alpha > 0)
                    plr_alpha = MAX_BOOSTER_ALPHA;
            }
            break;
        }
        case MOTION_SKATES:
            plr_y *= 2;
            if (plr_y > 3 * MAX_SPRINT / 2) {
                plr_y = 3 * MAX_SPRINT / 2;
            } else if (plr_y < -MAX_SPRINT) {
                plr_y = -MAX_SPRINT;
            }
            plr_side >>= 2;
            if (abs(plr_alpha) > SKATE_ALPHA_CUTOFF) {
                if (plr_alpha > 0)
                    plr_alpha = SKATE_ALPHA_CUTOFF + (plr_alpha - SKATE_ALPHA_CUTOFF) / 2;
                else
                    plr_alpha = -(SKATE_ALPHA_CUTOFF + (-plr_alpha - SKATE_ALPHA_CUTOFF) / 2);
            }

            break;
        }

        time_diff = fix_make(deltat, 0); // do this here for constant length kickback hack

        if (time_diff > fix_make(CIT_CYCLE, 0) / MIN_FRAME_RATE)
            time_diff = fix_make(CIT_CYCLE, 0) / MIN_FRAME_RATE;

        if (player_struct.controls[CONTROL_XZROT] != 0) {
            short delta = player_struct.controls[CONTROL_XZROT] * MAX_LEAN_RATE / CONTROL_MAX_VAL;
            int leanx = player_struct.leanx;
            leanx = lg_min(CONTROL_MAX_VAL, lg_max(leanx + delta * deltat / CIT_CYCLE, -CONTROL_MAX_VAL));
            player_set_lean(leanx, player_struct.leany);
        }
        if (player_struct.controls[CONTROL_YZROT] != 0) {
            int delta = player_struct.controls[CONTROL_YZROT] * MAX_PITCH_RATE / CONTROL_MAX_VAL;
            int eye = player_get_eye_fixang();
            if (player_struct.drug_status[DRUG_REFLEX] > 0 && !global_fullmap->cyber)
                delta <<= 2;
            eye = lg_min(FIXANG_PI / 2, lg_max(eye + delta * deltat / CIT_CYCLE, -FIXANG_PI / 2));
            player_set_eye_fixang(eye);
        }

        plr_lean = fix_make((int)player_struct.leanx, 0) / 3;
        if (player_struct.controls[CONTROL_ZVEL] > 0) {
            extern uchar jumpjets_active;

            player_set_posture(POSTURE_STAND);
            plr_z = fix_make(player_struct.controls[CONTROL_ZVEL], 0);
            activate_jumpjets(&plr_side, &plr_y, &plr_z);
            jumpjets_active = plr_z < 0;
        } else {
            extern uchar jumpjets_active;
            plr_z = fix_make(player_struct.controls[CONTROL_ZVEL], 0); /*  /3/damp; */
            jumpjets_active = FALSE;
        }

        if (global_fullmap->cyber) {
            MapElem *pme = MAP_GET_XY(PLAYER_BIN_X, PLAYER_BIN_Y);
            if (me_light_flr(pme)) {
                if (plr_y > TUNNEL_CONTROL_MAX)
                    plr_y = TUNNEL_CONTROL_MAX;
            }
            // make controls non-linear.
            plr_side = fix_mul(plr_side, abs(plr_side)) / 16;
            plr_alpha = fix_mul(plr_alpha, abs(plr_alpha)) / 16;

            if (QUESTVAR_GET(CYBER_DIFF_QVAR) > 1)
                plr_z += fix_make(QUESTVAR_GET(CYBER_DIFF_QVAR) * 5, 0);

            // Effects of turbo, multiply all movement axes by 4
            if (cspace_effect_times[CS_TURBO_EFF]) {
                plr_y = plr_y << 1;
                plr_z = plr_z << 1;
                plr_side = plr_side << 1;
            }
        }
        if (!global_fullmap->cyber && player_struct.drug_status[CPTRIP(GENIUS_DRUG_TRIPLE)] > 0) {
            // Reverse!
            plr_alpha = -plr_alpha;
            plr_side = -plr_side;
            plr_lean = -plr_lean;
        }

        if (global_fullmap->cyber) {
            // printf("EDMS_control_Dirac_frame\n");
            EDMS_control_Dirac_frame(PLAYER_PHYSICS, plr_z, plr_alpha + fix_make(mlook_vel_x, 5),
                                     plr_y - fix_make(mlook_vel_y, 5), plr_side);
        } else
            // printf("EDMS_control_pelvis %i %i %i %i %i %i %i\n", PLAYER_PHYSICS, plr_y, plr_alpha, plr_side,
            // plr_lean, plr_z, crouch_controls[player_struct.posture]);
            EDMS_control_pelvis(PLAYER_PHYSICS, plr_y, plr_alpha, plr_side, plr_lean, plr_z,
                                crouch_controls[player_struct.posture]);

            // (the profiler's notes: what a long physics_run() is made of)
            VPROF_NOTE("EDMS_soliton_vector", NULL, 0, 0, EDMS_soliton_vector(time_diff / CIT_CYCLE));

        VPROF_NOTE("edms_delete_go", NULL, 0, 0, edms_delete_go());

        if (--safety_fail_count == 0)
            safety_fail_oid = -1;
        for (i = 0; i <= physics_handle_max; i++) // all ph
        {
            if ((oid = physics_handle_to_id(i)) != OBJ_NULL) // valid ph, get oid
            {
                ObjLoc newloc;

                newloc = objs[oid].loc;

                EDMS_get_state(objs[oid].info.ph, &new_state);
                state_to_objloc(&new_state, &newloc);

                if ((oid == PLAYER_OBJ) && global_fullmap->cyber) {
                    ubyte new_head, new_pitch; //, new_bank;
                    short new_deltah, new_deltap;
                    State cyber_state;
                    extern uchar new_cyber_orient;

                    get_phys_state(objs[PLAYER_OBJ].info.ph, &cyber_state, PLAYER_OBJ);

                    new_head = obj_angle_from_phys(cyber_state.alpha);
                    new_pitch = obj_angle_from_phys(cyber_state.beta);

                    new_deltah = abs(new_head - old_head);
                    new_deltap = abs(new_pitch - old_pitch);

                    if (((new_deltah < CYB_VEL_DELTA) && (new_deltap < CYB_VEL_DELTA)) || new_cyber_orient ||
                        ((abs(last_deltah - new_deltah) < CYB_VEL_DELTA2) &&
                         (abs(last_deltap - new_deltap) < CYB_VEL_DELTA2))) {
                        old_head = new_head;
                        old_pitch = new_pitch;
                        last_deltah = last_deltap = 0;

                        if (new_cyber_orient)
                            new_cyber_orient = FALSE;
                    } else {
                        last_deltah = new_deltah;
                        last_deltap = new_deltap;
                    }
                }

                // See if we should snap the player out of his
                // reverie, either hack camera or automap induced.
                if (oid == PLAYER_OBJ) {
                    if (hack_takeover &&
                        (some_move || (abs(newloc.x - objs[oid].loc.x) + abs(newloc.y - objs[oid].loc.y) +
                                           abs(newloc.z - objs[oid].loc.z) >
                                       PLAYER_JIGGLE_THRESHOLD)))
                        hack_camera_relinquish();
                }

#ifdef TOGGLEABLE_SNET
                if (safety_net_on)
#endif
                {
                    if (me_tiletype(MAP_GET_XY(OBJ_LOC_BIN_X(newloc), OBJ_LOC_BIN_Y(newloc))) == TILE_SOLID) {
                        safety_net_wont_you_back_me_up(oid);
                        allow_move = FALSE;
                    } else if (new_state.Z < fix_from_map_height(me_height_flr(
                                                 MAP_GET_XY(OBJ_LOC_BIN_X(newloc), OBJ_LOC_BIN_Y(newloc))))) {
                        if (safety_net_wont_you_back_me_up(oid))
                            allow_move = FALSE;
                        else {
                            if (objs[oid].obclass == CLASS_CRITTER) {
                                newloc = objs[oid].loc;
                                newloc.z += 3;
                                safety_fail_oid = -1;
                                allow_move = TRUE;
                            } else {
                                add_edms_delete(objs[oid].info.ph);
                                allow_move = FALSE; // just plain sit here and lose, eh?
                            }
                        }
                    }
                }

                if (allow_move)
                    VPROF_NOTE("obj_move_to", NULL, oid, 0, obj_move_to(oid, &newloc, FALSE));
                else
                    allow_move = TRUE;
            }
        }
    } else if (some_move) { // what is going on here... ah-ha, we objslew.. no wrong
        for (i = 0; i < DEGREES_OF_FREEDOM; i++)
            if (player_struct.controls[i] != 0)
                fr_camera_slewcam(motion_cam, ctrl2cam[i], player_struct.controls[i] * SLEW_SCALE_N / SLEW_SCALE_D);
    }
    old_ticks = *tmd_ticks;
    if (update || hack_takeover)
        chg_set_flg(_current_3d_flag);
    if (physics_running && global_fullmap->cyber) {
        ObjSpecID specid;
        // check for the player
        run_cspace_collisions(PLAYER_OBJ, OBJ_NULL, OBJ_NULL);

        // check for all slow projectiles
        ITER_OBJSPECS(specid, objPhysicss) {
            run_cspace_collisions(objPhysicss[specid].id, PLAYER_OBJ, objPhysicss[specid].owner);
        }
    }
    VPROF_NOTE("compare_locs", NULL, 0, 0, compare_locs());
    return (OK);
}

errtype physics_init() {
    EDMS_data init_data;

    // Start EDMS
    init_data.playfield_size = fix_make(MAP_XSIZE + 4, 0); // note assumption that X and Y sizes are same
    init_data.min_physics_handle = 0;
    init_data.collision_callback = cit_collision_callback;
    init_data.snooz_callback = cit_sleeper_callback;
    init_data.autodestruct_callback = cit_autodestruct_callback;
    init_data.awol_callback = cit_awol_callback;
    init_data.argblock_pointer = (void *)big_buffer;
    EDMS_startup(&init_data);

    // Create some defaults
    LG_memset(&standard_state, 0, sizeof(State)); // _memset32l(&standard_state,0,12);

    return (OK);
}

#define NUM_WARMUP_ITERATIONS 10
#define EDMS_WARMUP_TIMESTEP fix_make(0, 0x2000)

/* KLC - doesn't do anything.
errtype physics_warmup()
{
//   int i;
//   for (i=0; i < NUM_WARMUP_ITERATIONS; i++)
//      EDMS_soliton_vector(EDMS_WARMUP_TIMESTEP);
   return(OK);
}
*/

errtype apply_gravity_to_one_object(ObjID oid, fix new_grav) {
    errtype err = OK;
    if (CHECK_OBJ_PH(oid)) {
        switch (ObjProps[OPNUM(oid)].physics_model) {
        case EDMS_ROBOT: {
            Robot parms;
            EDMS_get_robot_parameters(objs[oid].info.ph, &parms);
            parms.gravity = new_grav;
            EDMS_set_robot_parameters(objs[oid].info.ph, &parms);
            break;
        }
        case EDMS_PELVIS: {
            Pelvis parms;
            EDMS_get_pelvis_parameters(objs[oid].info.ph, &parms);
            parms.gravity = new_grav;
            EDMS_set_pelvis_parameters(objs[oid].info.ph, &parms);
            break;
        }
        case EDMS_DIRAC: {
            Dirac_frame parms;
            EDMS_get_Dirac_frame_parameters(objs[oid].info.ph, &parms);
            parms.gravity = new_grav;
            EDMS_set_Dirac_frame_parameters(objs[oid].info.ph, &parms);
            break;
        }
        default:
            err = ERR_RANGE;
            break;
        }
    }
    return err;
}

    // ----------------------------------------------------------------
    // Yucky coordinate transformation code.

#define SIN(x) fix_sin(x)
#define COS(x) fix_cos(x)

    // NOTE, the first index of the matrix is the ROW

    // ----------------------------------------------
    // AND NOW, THE THROWING CODE

#define THROW_YANG_MAX FIXANG_PI / 6
#define THROW_XANG_MAX FIXANG_PI / 4

fix ID2radius(ObjID id) {
    int rad = ObjProps[OPNUM(id)].physics_xr;
    if (rad > 0)
        return fix_make(rad, 0) / PHYSICS_RADIUS_UNIT;
    else
        return standard_robot.size;
}

#define THROW_DISPLACE_RANGE (FIX_UNIT / 2)
#define THROW_ORDER2_SCALE (FIX_UNIT * 2 / 3)
#define THROW_RAYCAST_MASS fix_make(0, 0x2000)
#define THROW_RAYCAST_SPEED fix_make(1, 0)

uchar player_throw_object(ObjID proj_id, int x, int y, int lastx, int lasty, fix vel) {
    LGPoint pos = MakePoint(x, y);
    LGPoint lastpos = MakePoint(lastx, lasty);
    ObjLoc loc;
    Combat_Pt posvec;
    Combat_Pt vector;
    Combat_Pt vector2;
    Combat_Pt locvec;
    fix scale_mag;
    State new_state;
    fix radius = ID2radius(proj_id);

    find_fire_vector(&pos, &vector);
    g3_vec_scale((g3s_vector *)&posvec, (g3s_vector *)&vector, THROW_DISPLACE_RANGE + radius);
    posvec.z += radius; // put the bottom of the object at the cursor, not the center.
    g3_vec_normalize((g3s_vector *)&posvec);
    if (CHECK_OBJ_PH(PLAYER_OBJ)) {
        if (global_fullmap->cyber)
            EDMS_get_Dirac_frame_viewpoint(objs[PLAYER_OBJ].info.ph, &new_state);
        else
            EDMS_get_pelvic_viewpoint(objs[PLAYER_OBJ].info.ph, &new_state);
    }

    //   loc = objs[PLAYER_OBJ].loc;
    locvec.x = new_state.X;
    locvec.y = new_state.Y;
    locvec.z = new_state.Z;
    vector2 = locvec;

    // raycast out from the player to find a good place to put the object
    ray_cast_vector(PLAYER_OBJ, &locvec, posvec, THROW_RAYCAST_MASS, radius, THROW_RAYCAST_SPEED,
                    THROW_DISPLACE_RANGE + radius);

    g3_vec_sub((g3s_vector *)&vector2, (g3s_vector *)&locvec, (g3s_vector *)&vector2);
    scale_mag = g3_vec_mag((g3s_vector *)&vector2);
    loc.p = loc.h = loc.b = 0;

    if (scale_mag < THROW_DISPLACE_RANGE + radius) {
        g3_vec_scale((g3s_vector *)&locvec, (g3s_vector *)&vector, lg_max(0, scale_mag - radius / 2));
        loc.x = obj_coord_from_fix(new_state.X + locvec.x);
        loc.y = obj_coord_from_fix(new_state.Y + locvec.y);
        loc.z = obj_height_from_fix(new_state.Z + locvec.z + radius);
        scale_mag = 0;
    } else {
        g3_vec_scale((g3s_vector *)&locvec, (g3s_vector *)&vector, lg_max(0, THROW_DISPLACE_RANGE));
        loc.x = obj_coord_from_fix(new_state.X + locvec.x);
        loc.y = obj_coord_from_fix(new_state.Y + locvec.y);
        loc.z = obj_height_from_fix(new_state.Z + locvec.z + radius);
        scale_mag = FIX_UNIT;
    }
    if (scale_mag == 0 || vel == 0)
        string_message_info(REF_STR_DropMessage);

    find_fire_vector(&lastpos, &vector2);
    g3_vec_scale((g3s_vector *)&vector2, (g3s_vector *)&vector2, THROW_ORDER2_SCALE);
    g3_vec_sub((g3s_vector *)&vector, (g3s_vector *)&vector, (g3s_vector *)&vector2);
    g3_vec_normalize((g3s_vector *)&vector);
    g3_vec_scale((g3s_vector *)&vector, (g3s_vector *)&vector, fix_mul(vel, scale_mag));

    obj_move_to_vel(proj_id, &loc, TRUE, vector.x, vector.y, vector.z);
    // let's ignore the thrown object
    EDMS_ignore_collisions(objs[PLAYER_OBJ].info.ph, objs[proj_id].info.ph);
    if (objs[proj_id].obclass == CLASS_GRENADE) {
        // let's get it to hit player after a little time
        if (objs[proj_id].subclass == GRENADE_SUBCLASS_DIRECT)
            //      if (GrenadeProps[CPNUM(proj_id)].flags & GREN_MINE_TYPE)
            reactivate_mine(proj_id);
    }
    chg_set_flg(INVENTORY_UPDATE);
    return TRUE;
}

uchar get_phys_info(int ph, fix *list, int cnt) {
    ObjID id = physics_handle_id[ph];
    State new_state;
    if (ph == -1)
        return FALSE;
    get_phys_state(ph, &new_state, id);
    if (ObjProps[OPNUM(id)].physics_model == EDMS_ROBOT) {
        if (cnt > 4)
            cnt = 4;
    }

    switch (cnt - 1) {
    default:
        if (cnt <= 0)
            return FALSE;
    case 5:
        list[5] = fixrad_to_fixang(new_state.gamma);
    case 4:
        list[4] = fixrad_to_fixang(-new_state.beta);
    case 3:
        list[3] = fixang_from_phys_angle(new_state.alpha);
    case 2:
        list[2] = new_state.Z;
    case 1:
        list[1] = new_state.Y;
    case 0:
        list[0] = new_state.X;
    }
    return TRUE;
}

//-------------------------------------------
// POSTURE STUFF

errtype player_set_posture(ubyte new_posture) {
    player_struct.posture = new_posture;
    return OK;
}

// --------------------------------------------
// LEANING

errtype player_set_lean(byte x, byte y) {
    player_struct.leanx = x;
    player_struct.leany = y;
    return OK;
}

#define FIRST_ENRG_PROJ_TYPE 7

    // -----------------------------------------------
    // here is our wacky collision callback...

#define ENERGY_MINE_DRAIN 10

short PULSER_DAMAGE[10] = {10, 15, 25, 40, 60, 85, 125, 170, 260, 500};

#define NUM_DRILL_LEVELS 5
#define MAX_DRILL_DAMAGE 725
#define DRILL_DAMAGE(lev) (MAX_DRILL_DAMAGE / (NUM_DRILL_LEVELS - (lev)))

ubyte ice_offense_values[] = {1, 2, 3, 4};
ubyte ice_penetration[] = {5, 5, 10, 15};
ubyte ice_damage_modifiers[] = {10, 20, 40, 80};

errtype collide_objects(ObjID collision, ObjID victim, int bad) {
    uchar destroy_me = TRUE;

    if (objs[collision].obclass == CLASS_GRENADE) {
        grenade_contact(collision, bad);
    } else if ((objs[collision].obclass == CLASS_PHYSICS) && (objs[collision].subclass == PHYSICS_SUBCLASS_SLOW)) {
        ObjID owner = objPhysicss[objs[collision].specID].owner;
        int a = objPhysicss[objs[collision].specID].bullet_triple;
        int cp_num;
        ObjLoc loc = objs[collision].loc;
        extern ObjID damage_sound_id;
        extern char damage_sound_fx;
        uchar special_proj = FALSE;

        // set that we've already collided this time
        if (objPhysicss[objs[collision].specID].p3.y)
            return OK;
        else
            objPhysicss[objs[collision].specID].p3.y = 3;

        if (owner != PLAYER_OBJ) {
            cp_num = CPNUM(owner);
            switch (objs[owner].obclass) {
            case CLASS_CRITTER:
                attack_object(victim, CritterProps[cp_num].attacks[a].damage_type,
                              CritterProps[cp_num].attacks[a].damage_modifier,
                              CritterProps[cp_num].attacks[a].offense_value,
                              CritterProps[cp_num].attacks[a].penetration, 0, 100, NULL, 0, 0, NULL);
                break;
            default:
                if (global_fullmap->cyber && ICE_ICE_BABY(owner)) {
                    attack_object(victim, CYBER_PROJECTILE_TYPE, ice_damage_modifiers[a], ice_offense_values[a],
                                  ice_penetration[a], 0, 100, NULL, 0, 0, NULL);
                }
                break;
            }
        } else {
            // Was the player firing a special projectile?
            switch (ID2TRIP(collision)) {
            case DRILLSLOW_TRIPLE:
                if (ICE_ICE_BABY(victim)) {
                    char soft_lvl = objPhysicss[objs[collision].specID].bullet_triple;
                    short dmg;

                    // Damage the ice -- higher level ICEs are tough, but we always
                    // do at least a little tiny bit of damage
                    dmg = lg_max(1, DRILL_DAMAGE(soft_lvl - 1) >> (ICE_LEVEL(victim)) * 2);

                    if (dmg < objs[victim].info.current_hp) {
                        // If it is still alive, agitate it
                        objs[victim].info.current_hp -= dmg;
                        SET_ICE_AGIT(victim, lg_min(ICE_AGIT(victim) + soft_lvl, MAX_AGIT));
                    } else {
                        objs[victim].info.current_hp = 0;
                        DEICE(victim);
                    }
                }
                special_proj = TRUE;
                break;
            case CYBERSLOW_TRIPLE:
                if (!(ICE_ICE_BABY(victim))) {
                    char soft_lvl = objPhysicss[objs[collision].specID].bullet_triple;
                    simple_damage_object(victim, PULSER_DAMAGE[soft_lvl - 1], CYBER_PROJECTILE_TYPE, 0);
                    special_proj = TRUE;
                }
                break;
            case SPEWSLOW_TRIPLE:
            case DISCSLOW_TRIPLE:
                special_proj = TRUE;
                break;
            break;
            }

            if (!special_proj)
                slow_proj_hit(collision, victim);
        }

        // Why are we destroying "victim" if it's a slow projectile?!?!
        // cause the other one can't damage this one - because it'll be destroyed.
        // only one call allowed

        // this big if here - says that if both objects are physics objects
        // do the thing the flags say! (what to destroy)
        if ((objs[victim].obclass == CLASS_PHYSICS) && (objs[victim].subclass == PHYSICS_SUBCLASS_SLOW)) {
            if (!(PhysicsProps[CPNUM(victim)].flags & PROJ_PRESERVE_PROJ_HIT))
                ADD_DESTROYED_OBJECT(victim);

            if (!(PhysicsProps[CPNUM(collision)].flags & PROJ_PRESERVE_PROJ_HIT))
                ADD_DESTROYED_OBJECT(collision);
        } else if (!(PhysicsProps[CPNUM(collision)].flags & PROJ_PRESERVE_HIT))
            ADD_DESTROYED_OBJECT(collision);

        if (damage_sound_fx != -1) {
            play_digi_fx_obj(damage_sound_fx, 1, damage_sound_id);
        }
        damage_sound_fx = -1;
    } else if ((ID2TRIP(collision) == ENERGY_MINE_TRIPLE) && (victim == PLAYER_OBJ)) {
        player_struct.energy = lg_max(0, player_struct.energy - ENERGY_MINE_DRAIN);
        if (!digi_fx_playing(SFX_ENERGY_DRAIN, NULL))
            play_digi_fx(SFX_ENERGY_DRAIN, 1);
        chg_set_flg(VITALS_UPDATE);
    }
    return (OK);
}

void terrain_object_collide(physics_handle src, ObjID target) {
    ObjID hit_obj = physics_handle_to_id(src);
    if (is_obj_destroyed(hit_obj) || is_obj_destroyed(target))
        return;
    collide_objects(target, hit_obj, 0);
}

void cit_collision_callback(physics_handle C, physics_handle V, int32_t bad, int32_t DATA1, int32_t DATA2, fix location[3]) {
    ObjID collision;
    ObjID victim;

    collision = physics_handle_to_id(C);
    if (is_obj_destroyed(collision))
        return;
    victim = physics_handle_to_id(V);
    if (is_obj_destroyed(victim))
        return;
    collide_objects(collision, victim, bad);
}

void cit_awol_callback(physics_handle caller) {
    State s;

    if (caller != -1)
        get_phys_state(caller, &s, OBJ_NULL);
    else {
        return;
    }
    if ((fix_int(s.X) > global_fullmap->x_size) || (s.X < 0) || (fix_int(s.Y) > global_fullmap->y_size) || (s.Y < 0)) {
        if (caller != -1) {
            ADD_DESTROYED_OBJECT(physics_handle_to_id(caller));
        }
    }
}

void cit_sleeper_callback(physics_handle caller) {
    ObjID id;
    id = physics_handle_to_id(caller);

    // Is this a kind of thing that wants to maintain it's physics-ness?
    // Live grenades should do this...
    if (ObjProps[OPNUM(id)].flags & EDMS_PRESERVE) {
        // Do put-to-sleep code here.
    } else {
        if (ID2TRIP(id) == L_MINE_TRIPLE) {
            if (objGrenades[objs[id].specID].flags & GREN_ACTIVE_FLAG) {
                objGrenades[objs[id].specID].flags |= GREN_MINE_STILL;
                EDMS_obey_collisions(caller);
                return; // let's not put it to sleep
            }
        }
        add_edms_delete(caller);
    }
}

void cit_autodestruct_callback(physics_handle h) {}

uchar robot_antisocial = FALSE;

// Build the model given a state and object ID, and assign appropriate
// data into the object and do appropriate bookkeeping
errtype assemble_physics_object(ObjID id, State *pnew_state) {
    switch (ObjProps[OPNUM(id)].physics_model) {
    case EDMS_ROBOT: {
        Obj *pObj = &objs[id];

        Robot new_robot;
        instantiate_robot(ID2TRIP(id), &new_robot);
        pObj->info.ph = EDMS_make_robot(&new_robot, pnew_state);
        if (CHECK_OBJ_PH(id)) {
            if (robot_antisocial)
                EDMS_make_robot_antisocial(pObj->info.ph);

            physics_handle_id[pObj->info.ph] = id;
        }
        break;
    }

    case EDMS_PELVIS: {
        Pelvis new_pelvis;
        instantiate_pelvis(ID2TRIP(id), &new_pelvis);
        objs[id].info.ph = EDMS_make_pelvis(&new_pelvis, pnew_state);
        physics_handle_id[objs[id].info.ph] = id;
        break;
    }
    case EDMS_DIRAC: {
        Dirac_frame new_dirac;
        instantiate_dirac(ID2TRIP(id), &new_dirac);
        objs[id].info.ph = EDMS_make_Dirac_frame(&new_dirac, pnew_state);
        physics_handle_id[objs[id].info.ph] = id;
        break;
    }
    }
    if ((CHECK_OBJ_PH(id)) && (objs[id].info.ph > physics_handle_max))
        physics_handle_max = objs[id].info.ph;
    return (OK);
}

// ======================================================================
//                        MODEL STUFF

// -------------------------------------------
// instantiate_robot() fills in the fields of a robot
// structure from object properties specified by triple,
// and level properties.

void instantiate_robot(int triple, Robot *new_robot) {
    int newmass, newsize;
    short hard, pep;

    *new_robot = standard_robot;
    switch (level_gamedata.gravity) {
    case LEVEL_GRAV_LOW:
        new_robot->gravity = fix_div(standard_robot.gravity, fix_make(3, 0));
        break;
    case LEVEL_GRAV_ZERO:
        new_robot->gravity = 0;
        break;
    default:
        if (global_fullmap->cyber ||
            (((TRIP2CL(triple) == CLASS_CRITTER) && (CritterProps[CPTRIP(triple)].flags & AI_FLAG_FLYING)) ||
             (triple == ENERGY_MINE_TRIPLE)))
            new_robot->gravity = 0;
        break;
    }
    newmass = ObjProps[OPTRIP(triple)].mass;
    if (newmass > 0)
        new_robot->mass = fix_make(newmass, 0) / (PHYS_MASS_UNIT * PHYS_MASS_C_NUM / PHYS_MASS_C_DEN);
    newsize = ObjProps[OPTRIP(triple)].physics_xr;
    if (newsize > 0)
        new_robot->size = fix_make(newsize, 0) / PHYSICS_RADIUS_UNIT;
    hard = ObjProps[OPTRIP(triple)].hardness;
    if (hard > 0)
        new_robot->hardness = fix_make(hard, 0) / PHYS_HARDNESS_UNIT;
    pep = ObjProps[OPTRIP(triple)].pep;
    if (pep > 0)
        new_robot->pep = fix_make(pep, 0) / PHYS_PEP_UNIT;
    //   new_robot->cyber_space = global_fullmap->cyber ? 2 : 0;
    if (new_robot->gravity)
        new_robot->cyber_space = 0;
    else
        new_robot->cyber_space = 1;
}

// -------------------------------------------
// instantiate_pelvis() fills in the fields of a pelvis
// structure from object properties specified by triple,
// and level properties.

void instantiate_pelvis(int triple, Pelvis *new_pelvis) {
    int newmass, newsize;
    short hard, pep;

    *new_pelvis = standard_pelvis;
    switch (level_gamedata.gravity) {
    case LEVEL_GRAV_LOW:
        new_pelvis->gravity = fix_div(standard_pelvis.gravity, fix_make(3, 0));
        break;
    case LEVEL_GRAV_ZERO:
        new_pelvis->gravity = 0;
        break;
    default:
        if (global_fullmap->cyber)
            new_pelvis->gravity = 0;
        break;
    }

    newmass = ObjProps[OPTRIP(triple)].mass;
    if (newmass > 0)
        new_pelvis->mass = fix_make(newmass, 0) / (PHYS_MASS_UNIT * PHYS_MASS_C_NUM / PHYS_MASS_C_DEN);
    newsize = ObjProps[OPTRIP(triple)].physics_xr;
    if (newsize > 0)
        new_pelvis->size = fix_make(newsize, 0) / PHYSICS_RADIUS_UNIT;
    hard = ObjProps[OPTRIP(triple)].hardness;
    if (hard > 0)
        new_pelvis->hardness = fix_make(hard, 0) / PHYS_HARDNESS_UNIT;
    pep = ObjProps[OPTRIP(triple)].pep;
    if (pep > 0)
        new_pelvis->pep = fix_make(pep, 0) / PHYS_PEP_UNIT;
    if (global_fullmap->cyber)
        new_pelvis->cyber_space = PELVIS_MODE_CYBER;
    else
        new_pelvis->cyber_space = (motionware_mode == MOTION_SKATES) ? PELVIS_MODE_SKATES : PELVIS_MODE_NORMAL;
}

// -------------------------------------------
// instantiate_dirac() fills in the fields of a Dirac_frame
// structure from object properties specified by triple,
// and level properties.

void instantiate_dirac(int triple, Dirac_frame *new_dirac) {
    int newmass;
    short hard, rough;

    *new_dirac = standard_dirac;
    switch (level_gamedata.gravity) {
    case LEVEL_GRAV_LOW:
        new_dirac->gravity = fix_div(standard_dirac.gravity, fix_make(3, 0));
        break;
    case LEVEL_GRAV_ZERO:
        WARN("%s: Zero gravity level!", __FUNCTION__);
        new_dirac->gravity = 0;
        break;
    default:
        //         if (global_fullmap->cyber)
        //            new_dirac->gravity = 0;
        break;
    }
    newmass = ObjProps[OPTRIP(triple)].mass;
    if (newmass > 0)
        new_dirac->mass = fix_make(newmass, 0) / (PHYS_MASS_UNIT * PHYS_MASS_C_NUM / PHYS_MASS_C_DEN);
    hard = ObjProps[OPTRIP(triple)].hardness;
    if (hard > 0)
        new_dirac->hardness = fix_make(hard, 0) / PHYS_HARDNESS_UNIT;
    rough = ObjProps[OPTRIP(triple)].pep;
    if (rough > 0)
        new_dirac->roughness = fix_make(rough, 0) / PHYS_ROUGHNESS_UNIT;

    // Whut the heck do we do for the corners of a Dirac_frame?  Beyond my feeble ken, I fear.
    // DIRAC_FIX
}
