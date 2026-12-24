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


//
// The controls editor: the in-game menu's Input page, Controls. A table of the Vita's
// buttons, with what each does alone and with the modifier held, for one of the two sets
// of bindings; cross on one opens the list of the set's actions. The bindings are those in
// use (vitapad.c), changed as the player goes, and controls.txt is written at the end.
//
// It has the whole screen and a loop of its own, as the help screen (olh.c), in the menu's
// font and colours. Everything is placed in the game's 320x200.

#include <SDL.h>
#include <stdlib.h>

#include "colors.h"
#include "cybstrng.h"
#include "fullscrn.h"
#include "game_screen.h"
#include "gamescr.h"
#include "gr2ss.h"
#include "mainloop.h"
#include "mouse.h"
#include "olhext.h"
#include "sdl_events.h"
#include "status.h"
#include "tools.h"
#include "vitapad.h"

#include "Shock.h"
#include "VitaGpu.h"

extern char which_lang;
extern LGCursor globcursor;

uchar vitapad_editor_on = FALSE;

// English, French and German (which_lang), in the font's CP437 (see custom_strings, wrapper.c)
typedef const char *Text[3];

static const char *in_language(const Text text) {
    return text[(which_lang >= 0 && which_lang < 3) ? which_lang : 0];
}

//
// THE ACTIONS' NAMES
//

typedef enum { GROUP_MOVE, GROUP_AIM, GROUP_HARDWARE, GROUP_SOFTWARE, GROUP_MFD, GROUP_WEAPONS, GROUP_MENU, GROUP_COUNT } Group;

// the list's columns, about as long as each other
enum { LIST_COLUMNS = 3 };
static const struct {
    uchar column;
    Text name;
} groups[GROUP_COUNT] = {
    [GROUP_MOVE] = {0, {"MOVING", "DEPLACEMENT", "BEWEGUNG"}},
    [GROUP_AIM] = {0, {"AT THE CURSOR", "AU CURSEUR", "AM ZEIGER"}},
    [GROUP_HARDWARE] = {1, {"HARDWARE", "MATERIEL", "HARDWARE"}},
    [GROUP_SOFTWARE] = {1, {"SOFTWARE", "LOGICIEL", "SOFTWARE"}},
    [GROUP_MFD] = {1, {"MFD BUTTONS", "TOUCHES VMF", "MFD-TASTEN"}},
    [GROUP_WEAPONS] = {2, {"WEAPONS AND PATCHES", "ARMES ET PATCHS", "WAFFEN UND PATCHES"}},
    [GROUP_MENU] = {2, {"VIEW AND MENU", "VUE ET MENU", "ANSICHT UND MENU"}},
};

static const Text no_action = {"Nothing", "Rien", "Nichts"};

static const struct {
    Group group;
    Text name;
} names[VPA_COUNT] = {
    [VPA_JUMP] = {GROUP_MOVE, {"Jump", "Sauter", "Springen"}},
    [VPA_LEAN_LEFT] = {GROUP_MOVE, {"Lean left", "Pencher \x85 gauche", "Links lehnen"}},
    [VPA_LEAN_RIGHT] = {GROUP_MOVE, {"Lean right", "Pencher \x85 droite", "Rechts lehnen"}},
    [VPA_LOOK_UP] = {GROUP_MOVE, {"Look up", "Vue en haut", "Aufblicken"}},
    [VPA_LOOK_DOWN] = {GROUP_MOVE, {"Look down", "Vue en bas", "Abblicken"}},
    [VPA_TURN_LEFT] = {GROUP_MOVE, {"Turn left", "Tourner \x85 gauche", "Links drehen"}},
    [VPA_TURN_RIGHT] = {GROUP_MOVE, {"Turn right", "Tourner \x85 droite", "Rechts drehen"}},
    [VPA_THRUST] = {GROUP_MOVE, {"Fly forward", "Avancer", "Vorw\x84rts"}},
    [VPA_ROLL_LEFT] = {GROUP_MOVE, {"Roll left", "Roulis \x85 gauche", "Links rollen"}},
    [VPA_ROLL_RIGHT] = {GROUP_MOVE, {"Roll right", "Roulis \x85 droite", "Rechts rollen"}},
    [VPA_FLY_UP] = {GROUP_MOVE, {"Steer up", "Vers le haut", "Nach oben"}},
    [VPA_FLY_DOWN] = {GROUP_MOVE, {"Steer down", "Vers le bas", "Nach unten"}},
    [VPA_FLY_LEFT] = {GROUP_MOVE, {"Steer left", "Vers la gauche", "Nach links"}},
    [VPA_FLY_RIGHT] = {GROUP_MOVE, {"Steer right", "Vers la droite", "Nach rechts"}},

    [VPA_FIRE] = {GROUP_AIM, {"Attack", "Attaquer", "Angreifen"}},
    [VPA_CLICK] = {GROUP_AIM, {"Click", "Cliquer", "Klicken"}},
    [VPA_USE] = {GROUP_AIM, {"Use", "Utiliser", "Benutzen"}},
    [VPA_QUICK_USE] = {GROUP_AIM, {"Quick use", "Usage rapide", "Schnell benutzen"}},
    [VPA_LOOK_AT] = {GROUP_AIM, {"Look at", "Examiner", "Ansehen"}},

    [VPA_STANCE_CYCLE] = {GROUP_MOVE, {"Change stance", "Changer posture", "Haltung wechseln"}},
    [VPA_STAND] = {GROUP_MOVE, {"Stand", "Debout", "Stehen"}},
    [VPA_CROUCH] = {GROUP_MOVE, {"Crouch", "Accroupi", "Kauern"}},
    [VPA_PRONE] = {GROUP_MOVE, {"Prone", "Allong\x82", "Liegen"}},
    [VPA_NEXT_WEAPON] = {GROUP_WEAPONS, {"Next weapon", "Arme suivante", "N\x84" "chste Waffe"}},
    [VPA_PREV_WEAPON] = {GROUP_WEAPONS, {"Previous weapon", "Arme pr\x82" "c\x82" "dente", "Vorige Waffe"}},
    [VPA_RELOAD] = {GROUP_WEAPONS, {"Reload", "Recharger", "Nachladen"}},
    [VPA_SWAP_AMMO] = {GROUP_WEAPONS, {"Swap ammo", "Autres munitions", "Andere Munition"}},
    [VPA_ARM_GRENADE] = {GROUP_WEAPONS, {"Grenade in hand", "Grenade en main", "Granate nehmen"}},
    [VPA_SELECT_GRENADE] = {GROUP_WEAPONS, {"Next grenade", "Grenade suivante", "N\x84" "chste Granate"}},
    [VPA_USE_DRUG] = {GROUP_WEAPONS, {"Use patch", "Utiliser patch", "Patch benutzen"}},
    [VPA_SELECT_DRUG] = {GROUP_WEAPONS, {"Next patch", "Patch suivant", "N\x84" "chster Patch"}},
    [VPA_FREE_LOOK] = {GROUP_MOVE, {"Free look", "Vue libre", "Freier Blick"}},
    [VPA_OPTIONS] = {GROUP_MENU, {"Menu", "Menu", "Men\x81"}},
    [VPA_SAVE_SCREEN] = {GROUP_MENU, {"Save game", "Sauvegarder", "Spiel sichern"}},
    [VPA_LOAD_SCREEN] = {GROUP_MENU, {"Load game", "Charger", "Spiel laden"}},
    [VPA_FULL_VIEW] = {GROUP_MENU, {"Full screen view", "Vue plein \x82" "cran", "Vollbildansicht"}},
    [VPA_NORMAL_VIEW] = {GROUP_MENU, {"Normal view", "Vue normale", "Normale Ansicht"}},
    [VPA_MAP_VIEW] = {GROUP_MENU, {"Full map", "Carte", "Karte"}},
    [VPA_CLEAR_FULLSCREEN] = {GROUP_MENU, {"Clear the view", "D\x82gager la vue", "Ansicht leeren"}},
    [VPA_HELP_OVERLAY] = {GROUP_MENU, {"Help screen", "Aide", "Hilfe"}},
    [VPA_OBJECT_HELP] = {GROUP_MENU, {"On-line help", "Aide en ligne", "Online-Hilfe"}},
    [VPA_HUD_COLOR] = {GROUP_MENU, {"HUD color", "Couleur du HUD", "HUD-Farbe"}},
    [VPA_MUSIC] = {GROUP_MENU, {"Music", "Musique", "Musik"}},
    [VPA_CANCEL_AUDIOLOG] = {GROUP_MENU, {"Stop audio log", "Arr\x88ter journal", "Audio-Log stoppen"}},
    [VPA_BIOSCAN] = {GROUP_HARDWARE, {"Bio scan", "Bio-scan", "Bio-Scan"}},
    [VPA_FULLSCREEN_HW] = {GROUP_HARDWARE, {"Full screen", "Plein \x82" "cran", "Vollbild"}},
    [VPA_VIEW_360] = {GROUP_HARDWARE, {"360 view", "Vue 360", "360-Grad-Sicht"}},
    [VPA_LANTERN] = {GROUP_HARDWARE, {"Lantern", "Lanterne", "Lampe"}},
    [VPA_SHIELD] = {GROUP_HARDWARE, {"Shield", "Bouclier", "Schild"}},
    [VPA_INFRARED] = {GROUP_HARDWARE, {"Infrared", "Infrarouge", "Infrarot"}},
    [VPA_NAV_UNIT] = {GROUP_HARDWARE, {"Navigation unit", "Navigation", "Navigation"}},
    [VPA_DATA_READER] = {GROUP_HARDWARE, {"Data reader", "Lecteur donn\x82" "es", "Datenleser"}},
    [VPA_BOOSTER] = {GROUP_HARDWARE, {"Booster", "Propulseur", "Booster"}},
    [VPA_JUMPJETS] = {GROUP_HARDWARE, {"Jump jets", "R\x82" "acteurs", "Sprungd\x81sen"}},
    [VPA_TURBO] = {GROUP_SOFTWARE, {"Turbo", "Turbo", "Turbo"}},
    [VPA_FAKE_ID] = {GROUP_SOFTWARE, {"Fake ID", "Fausse ID", "Falsche ID"}},
    [VPA_DECOY] = {GROUP_SOFTWARE, {"Decoy", "Leurre", "K\x94" "der"}},
    [VPA_RECALL] = {GROUP_SOFTWARE, {"Recall", "Rappel", "R\x81" "ckruf"}},
    [VPA_MFD_LEFT_1] = {GROUP_MFD, {"Left MFD 1", "VMF gauche 1", "MFD links 1"}},
    [VPA_MFD_LEFT_2] = {GROUP_MFD, {"Left MFD 2", "VMF gauche 2", "MFD links 2"}},
    [VPA_MFD_LEFT_3] = {GROUP_MFD, {"Left MFD 3", "VMF gauche 3", "MFD links 3"}},
    [VPA_MFD_LEFT_4] = {GROUP_MFD, {"Left MFD 4", "VMF gauche 4", "MFD links 4"}},
    [VPA_MFD_LEFT_5] = {GROUP_MFD, {"Left MFD 5", "VMF gauche 5", "MFD links 5"}},
    [VPA_MFD_RIGHT_1] = {GROUP_MFD, {"Right MFD 1", "VMF droit 1", "MFD rechts 1"}},
    [VPA_MFD_RIGHT_2] = {GROUP_MFD, {"Right MFD 2", "VMF droit 2", "MFD rechts 2"}},
    [VPA_MFD_RIGHT_3] = {GROUP_MFD, {"Right MFD 3", "VMF droit 3", "MFD rechts 3"}},
    [VPA_MFD_RIGHT_4] = {GROUP_MFD, {"Right MFD 4", "VMF droit 4", "MFD rechts 4"}},
    [VPA_MFD_RIGHT_5] = {GROUP_MFD, {"Right MFD 5", "VMF droit 5", "MFD rechts 5"}},
};

static const char *action_name(VitaPadAction a) { return in_language(a == VPA_NONE ? no_action : names[a].name); }

//
// THE SCREEN'S TEXTS
//

// pad buttons inside a text (draw_line())
#define PAD_CROSS "\001"
#define PAD_CIRCLE "\002"
#define PAD_SQUARE "\003"

static const Text title = {"CONTROLS", "COMMANDES", "STEUERUNG"};
static const Text set_names[SET_COUNT] = {{"ON FOOT", "A PIED", "ZU FUSS"}, {"CYBERSPACE", "CYBERESPACE", "CYBERSPACE"}};
static const Text alone = {"ALONE", "SEULE", "ALLEIN"};
static const Text sticks[2] = {
    {"Sticks: the left one moves, the right one looks", "Sticks : le gauche d\x82place, le droit regarde",
     "Sticks: links bewegen, rechts blicken"},
    {"Sticks: the left one looks, the right one moves", "Sticks : le gauche regarde, le droit d\x82place",
     "Sticks: links blicken, rechts bewegen"},
};
static const Text modifier_is = {"Modifier:", "Modificateur :", "Zusatztaste:"};
static const Text none = {"none", "aucun", "keine"};
static const Text is_modifier = {"(modifier)", "(modificateur)", "(Zusatztaste)"};
static const Text reset = {"Reset to defaults", "Valeurs par d\x82" "faut", "Zur\x81" "cksetzen"};
static const Text table_hints = {
    PAD_CROSS " Change   " PAD_SQUARE " Clear   L / R  Foot, cyberspace   " PAD_CIRCLE " Back   START  Close",
    PAD_CROSS " Changer   " PAD_SQUARE " Effacer   L / R  A pied, cyber   " PAD_CIRCLE " Retour   START  Fermer",
    PAD_CROSS " \x8endern   " PAD_SQUARE " Leeren   L / R  Zu Fu\xe1, Cyber   " PAD_CIRCLE " Zur\x81" "ck   START  Ende",
};
static const Text list_hints = {PAD_CROSS " Choose   " PAD_CIRCLE " Back", PAD_CROSS " Choisir   " PAD_CIRCLE " Retour",
                                PAD_CROSS " W\x84hlen   " PAD_CIRCLE " Zur\x81" "ck"};
static const Text needs_menu = {"The menu needs a button: give it another one first.",
                                "Le menu doit avoir une touche : lui en donner une autre avant.",
                                "Das Men\x81 braucht eine Taste: zuerst eine andere daf\x81r w\x84hlen."};
static const Text reset_ask = {"Reset all the controls, on foot and in cyberspace? " PAD_CROSS " again: yes",
                               "R\x82initialiser toutes les commandes ? " PAD_CROSS " encore : oui",
                               "Die ganze Steuerung zur\x81" "cksetzen? Noch einmal " PAD_CROSS ": ja"};

//
// STATE
//

// The table's rows: the buttons, then the sticks, then the modifier (left) and the reset (right)
enum { ROW_STICKS = VITA_BUTTONS, ROW_MODIFIER, ROW_COUNT };
enum { COL_LEFT, COL_RIGHT }; // of the buttons: LAYER_PLAIN, LAYER_MODIFIER

static int shown_set; // SET_*
static int row, col;  // the focus

static uchar in_list; // the list of actions is open, for the focus's button
static struct {
    uchar action, column, line;
} entries[VPA_COUNT];
static int entry_count, entry; // entry: the focus

static uchar asking_reset;
static const char *message; // over the hints, until the next press

static uchar is_dead(int r, int c) {
    int m = vitapad_modifier();
    return r < VITA_BUTTONS && c == COL_RIGHT && (m == NO_BUTTON || vitapad_row_button(r) == m);
}

// The list: "Nothing", then each group in its column, under its name, a line between two
static void add_entry(int action, int column, int line) {
    entries[entry_count].action = action;
    entries[entry_count].column = column;
    entries[entry_count].line = line;
    entry_count++;
}

// Builds the list; with a function, calls it for each group's name
static void build_list(void (*heading)(int group, int column, int line)) {
    int line[LIST_COLUMNS] = {1, 0, 0};
    int g, a;

    entry_count = 0;
    add_entry(VPA_NONE, 0, 0);
    for (g = 0; g < GROUP_COUNT; g++) {
        int column = groups[g].column;
        uchar any = FALSE;

        for (a = VPA_NONE + 1; a < VPA_COUNT; a++) {
            if (names[a].group != g || !vitapad_action_in(a, shown_set))
                continue;
            if (!any) {
                if (line[column] > 0)
                    line[column]++;
                if (heading)
                    heading(g, column, line[column]);
                line[column]++;
                any = TRUE;
            }
            add_entry(a, column, line[column]++);
        }
    }
}

//
// DRAWING
//

#define TEXT_COLOR (GREEN_BASE + 2)         // the menu's (BUTTON_COLOR, wrapper.c)
#define DIM_COLOR (GREEN_BASE + 4)          // what can't be used
#define BACK_COLOR (GREEN_BASE + 9)         // a button's inside
#define FOCUS_COLOR GREEN_BASE              // FOCUS_BUTTON_COLOR
#define FOCUS_BACK_COLOR (GREEN_BASE + 6)
#define CHOICE_COLOR (GREEN_YELLOW_BASE + 4) // CURRENT_CHOICE_COLOR

enum {
    SCREEN_W = 320,
    SCREEN_H = 200,
    GLYPH = 5, // a pad button, as in the help screen
    TEXT_H = 6,

    TITLE_Y = 6,
    TAB_X = 110,
    TAB_W = 66,
    HEAD_Y = 19,
    TABLE_Y = 28,
    TABLE_LINE = 10,
    BUTTON_X = 14,
    CELL_X = 58, // the first column of actions; the second CELL_W + CELL_GAP further
    CELL_W = 120,
    CELL_GAP = 6,
    STICKS_Y = 152,
    MODIFIER_Y = 163,
    HINT_Y = 186,

    LIST_Y = 18,
    LIST_LINE = 7,
    LIST_X = 8,
    LIST_W = 93, // the button that does it is at its right end, away from the next column
    LIST_PITCH = 102
};

// a text with its pad buttons; draw FALSE: only its width
static short draw_line(const char *s, short x, short y, uchar draw) {
    static const char glyphs[] = {'x', 'o', 's'};
    char run[96];
    short start = x, w, h;

    while (*s) {
        int n = 0;

        if (*s <= '\003' && *s >= '\001') {
            if (draw)
                draw_pad_glyph(glyphs[*s - 1], x, y, GLYPH);
            x += GLYPH + 1;
            s++;
            continue;
        }
        while (s[n] && !(s[n] >= '\001' && s[n] <= '\003') && n < (int)sizeof(run) - 1) {
            run[n] = s[n];
            n++;
        }
        run[n] = '\0';
        gr_string_size(run, &w, &h);
        if (draw)
            ss_string(run, x, y);
        x += w;
        s += n;
    }
    return x - start;
}

// a button of the Vita, as its glyph or its name; draw FALSE: only its width
static short draw_button_name(int button, short x, short y, uchar draw) {
    char glyph;

    switch (button) {
    case SDL_CONTROLLER_BUTTON_A: glyph = 'x'; break;
    case SDL_CONTROLLER_BUTTON_B: glyph = 'o'; break;
    case SDL_CONTROLLER_BUTTON_X: glyph = 's'; break;
    case SDL_CONTROLLER_BUTTON_Y: glyph = 't'; break;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: glyph = '^'; break;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: glyph = 'v'; break;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: glyph = '<'; break;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: glyph = '>'; break;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return draw_line("L", x, y, draw);
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return draw_line("R", x, y, draw);
    case SDL_CONTROLLER_BUTTON_START: return draw_line("START", x, y, draw);
    default: return draw_line("SELECT", x, y, draw);
    }
    if (draw)
        draw_pad_glyph(glyph, x, y, GLYPH);
    return GLYPH + 1;
}

static uchar is_dpad(int button) {
    return button >= SDL_CONTROLLER_BUTTON_DPAD_UP && button <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
}

static void set_rect(LGRect *r, short x, short y, short w, short h) {
    r->ul.x = x;
    r->ul.y = y;
    r->lr.x = x + w;
    r->lr.y = y + h;
}

// where a cell of the table is, its text 2 px inside
static void cell_rect(int r, int c, LGRect *rect) {
    if (r < VITA_BUTTONS)
        set_rect(rect, CELL_X + c * (CELL_W + CELL_GAP), TABLE_Y + r * TABLE_LINE, CELL_W, TEXT_H + 3);
    else if (r == ROW_STICKS)
        set_rect(rect, BUTTON_X - 2, STICKS_Y, CELL_X + 2 * CELL_W + CELL_GAP - BUTTON_X + 2, TEXT_H + 3);
    else if (c == COL_LEFT)
        set_rect(rect, BUTTON_X - 2, MODIFIER_Y, CELL_X + CELL_W - BUTTON_X + 2, TEXT_H + 3);
    else
        set_rect(rect, CELL_X + CELL_W + CELL_GAP, MODIFIER_Y, CELL_W, TEXT_H + 3);
}

static void tab_rect(int set, LGRect *rect) { set_rect(rect, TAB_X + set * (TAB_W + 4), TITLE_Y - 2, TAB_W, TEXT_H + 3); }

static void entry_rect(int e, LGRect *rect) {
    set_rect(rect, LIST_X + entries[e].column * LIST_PITCH, LIST_Y + entries[e].line * LIST_LINE, LIST_W, LIST_LINE);
}

// a cell's background, and the colour of what goes on it
static void draw_focus(const LGRect *r, uchar focused, uchar color) {
    if (focused) {
        gr_set_fcolor(FOCUS_BACK_COLOR);
        ss_rect(r->ul.x, r->ul.y, r->lr.x, r->lr.y);
        color = FOCUS_COLOR;
    }
    gr_set_fcolor(color);
}

static void draw_table(void) {
    int r, c, s, m = vitapad_modifier();
    short x;
    LGRect rect;

    gr_set_fcolor(TEXT_COLOR);
    draw_line(in_language(title), BUTTON_X, TITLE_Y, TRUE);
    for (s = 0; s < SET_COUNT; s++) {
        const char *name = in_language(set_names[s]);

        tab_rect(s, &rect);
        gr_set_fcolor(s == shown_set ? CHOICE_COLOR : DIM_COLOR);
        ss_box(rect.ul.x, rect.ul.y, rect.lr.x, rect.lr.y);
        draw_line(name, (rect.ul.x + rect.lr.x - draw_line(name, 0, 0, FALSE)) / 2, TITLE_Y, TRUE);
    }

    gr_set_fcolor(TEXT_COLOR);
    draw_line(in_language(alone), CELL_X + 2, HEAD_Y, TRUE);
    if (m != NO_BUTTON) {
        x = CELL_X + CELL_W + CELL_GAP + 2;
        x += draw_button_name(m, x, HEAD_Y, TRUE);
        draw_line(" +", x, HEAD_Y, TRUE);
    }

    for (r = 0; r < VITA_BUTTONS; r++) {
        int button = vitapad_row_button(r);
        short y = TABLE_Y + r * TABLE_LINE + 1;

        gr_set_fcolor(TEXT_COLOR);
        x = BUTTON_X;
        if (is_dpad(button))
            x += draw_line("D-Pad ", x, y, TRUE);
        draw_button_name(button, x, y, TRUE);
        for (c = COL_LEFT; c <= COL_RIGHT; c++) {
            VitaPadAction a = vitapad_bind(shown_set, c, button);
            uchar dead = is_dead(r, c);

            cell_rect(r, c, &rect);
            draw_focus(&rect, r == row && c == col, dead || a == VPA_NONE ? DIM_COLOR : TEXT_COLOR);
            if (c == COL_RIGHT && button == m)
                draw_line(in_language(is_modifier), rect.ul.x + 2, y, TRUE);
            else
                draw_line(a == VPA_NONE ? "-" : action_name(a), rect.ul.x + 2, y, TRUE);
        }
    }

    cell_rect(ROW_STICKS, COL_LEFT, &rect);
    draw_focus(&rect, row == ROW_STICKS, TEXT_COLOR);
    draw_line(in_language(sticks[vitapad_set_swapped(shown_set) != 0]), rect.ul.x + 2, STICKS_Y + 1, TRUE);

    cell_rect(ROW_MODIFIER, COL_LEFT, &rect);
    draw_focus(&rect, row == ROW_MODIFIER && col == COL_LEFT, TEXT_COLOR);
    x = rect.ul.x + 2;
    x += draw_line(in_language(modifier_is), x, MODIFIER_Y + 1, TRUE) + 4;
    if (m == NO_BUTTON) {
        draw_line(in_language(none), x, MODIFIER_Y + 1, TRUE);
    } else {
        if (is_dpad(m))
            x += draw_line("D-Pad ", x, MODIFIER_Y + 1, TRUE);
        draw_button_name(m, x, MODIFIER_Y + 1, TRUE);
    }

    cell_rect(ROW_MODIFIER, COL_RIGHT, &rect);
    draw_focus(&rect, row == ROW_MODIFIER && col == COL_RIGHT, TEXT_COLOR);
    draw_line(in_language(reset), rect.ul.x + 2, MODIFIER_Y + 1, TRUE);
}

static void draw_heading(int group, int column, int line) {
    gr_set_fcolor(CHOICE_COLOR);
    draw_line(in_language(groups[group].name), LIST_X + column * LIST_PITCH + 2, LIST_Y + line * LIST_LINE, TRUE);
}

// the button that does an action, at the right of its line; a "+" before a second action's
static void draw_where(VitaPadAction a, const LGRect *rect) {
    int r, c;

    for (r = 0; r < VITA_BUTTONS; r++) {
        for (c = COL_LEFT; c <= COL_RIGHT; c++) {
            int button = vitapad_row_button(r);
            short x;

            if (is_dead(r, c) || vitapad_bind(shown_set, c, button) != a)
                continue;
            x = rect->lr.x - 2 - draw_button_name(button, 0, 0, FALSE);
            draw_button_name(button, x, rect->ul.y, TRUE);
            if (c == COL_RIGHT)
                draw_line("+", x - 1 - draw_line("+", 0, 0, FALSE), rect->ul.y, TRUE);
            return;
        }
    }
}

static void draw_list(void) {
    int button = vitapad_row_button(row), e;
    VitaPadAction now = vitapad_bind(shown_set, col, button);
    short x = LIST_X + 2;
    LGRect rect;

    gr_set_fcolor(TEXT_COLOR);
    x += draw_line(in_language(set_names[shown_set]), x, TITLE_Y, TRUE) + 8;
    if (col == COL_RIGHT) {
        x += draw_button_name(vitapad_modifier(), x, TITLE_Y, TRUE);
        x += draw_line(" + ", x, TITLE_Y, TRUE);
    }
    if (is_dpad(button))
        x += draw_line("D-Pad ", x, TITLE_Y, TRUE);
    x += draw_button_name(button, x, TITLE_Y, TRUE);
    x += draw_line(" : ", x, TITLE_Y, TRUE);
    gr_set_fcolor(CHOICE_COLOR);
    draw_line(action_name(now), x, TITLE_Y, TRUE);

    build_list(draw_heading);
    for (e = 0; e < entry_count; e++) {
        VitaPadAction a = entries[e].action;

        entry_rect(e, &rect);
        draw_focus(&rect, e == entry, a == now ? CHOICE_COLOR : TEXT_COLOR);
        draw_line(action_name(a), rect.ul.x + 2, rect.ul.y, TRUE);
        if (a != VPA_NONE)
            draw_where(a, &rect);
    }
}

static void draw_editor(void) {
    uchar old_over = gr2ss_override;

    gr2ss_override = OVERRIDE_ALL;
    gr_push_canvas(grd_screen_canvas);
    uiHideMouse(NULL);
    gr_set_font((grs_font *)ResLock(RES_tinyTechFont));

    gr_set_fcolor(TEXT_COLOR);
    ss_rect(0, 0, SCREEN_W, SCREEN_H);
    gr_set_fcolor(BACK_COLOR);
    ss_rect(1, 1, SCREEN_W - 1, SCREEN_H - 1);

    if (in_list)
        draw_list();
    else
        draw_table();
    gr_set_fcolor(message ? CHOICE_COLOR : TEXT_COLOR);
    draw_line(message ? message : in_language(in_list ? list_hints : table_hints), BUTTON_X, HINT_Y, TRUE);

    ResUnlock(RES_tinyTechFont);
    uiShowMouse(NULL);
    gr_pop_canvas();
    gr2ss_override = old_over;
}

//
// THE BUTTONS AND THE TOUCH SCREEN
//

static void open_list(void) {
    VitaPadAction now = vitapad_bind(shown_set, col, vitapad_row_button(row));

    in_list = TRUE;
    build_list(NULL);
    for (entry = entry_count - 1; entry > 0 && entries[entry].action != now; entry--)
        ;
}

static void assign(VitaPadAction a) {
    if (!vitapad_assign(shown_set, col, vitapad_row_button(row), a))
        message = in_language(needs_menu);
}

static void confirm(uchar was_asking) {
    if (in_list) {
        in_list = FALSE;
        assign(entries[entry].action);
    } else if (row < VITA_BUTTONS) {
        if (!is_dead(row, col))
            open_list();
    } else if (row == ROW_STICKS) {
        vitapad_swap_sticks(shown_set);
    } else if (col == COL_LEFT) {
        vitapad_next_modifier();
    } else if (was_asking) {
        vitapad_reset_binds();
    } else {
        asking_reset = TRUE;
        message = in_language(reset_ask);
    }
}

// the focus passes over the cells that can't be used
static void move_in_table(VitaMenuAction a) {
    int r = row, c = col;

    if (a == VMA_LEFT || a == VMA_RIGHT) {
        c = a == VMA_LEFT ? COL_LEFT : COL_RIGHT;
        if (r != ROW_STICKS && !is_dead(r, c))
            col = c;
        return;
    }
    do
        r += a == VMA_UP ? -1 : 1;
    while (r >= 0 && r < ROW_COUNT && is_dead(r, c));
    if (r >= 0 && r < ROW_COUNT)
        row = r;
}

// up and down in the column; left and right to the nearest line of the next one
static void move_in_list(VitaMenuAction a) {
    int column = entries[entry].column, line = entries[entry].line;
    int e, best = -1, best_far = 0;

    if (a == VMA_LEFT || a == VMA_RIGHT)
        column += a == VMA_LEFT ? -1 : 1;
    for (e = 0; e < entry_count; e++) {
        int far = entries[e].line - line;

        if (entries[e].column != column || (a == VMA_UP && far >= 0) || (a == VMA_DOWN && far <= 0))
            continue;
        far = abs(far);
        if (best < 0 || far < best_far) {
            best = e;
            best_far = far;
        }
    }
    if (best >= 0)
        entry = best;
}

static void show_set(int set) {
    shown_set = set;
    if (is_dead(row, col))
        col = COL_LEFT;
}

enum { STAY, LEAVE, LEAVE_ALL };

static int act(VitaMenuAction a) {
    uchar was_asking = asking_reset;

    message = NULL;
    asking_reset = FALSE;
    switch (a) {
    case VMA_UP:
    case VMA_DOWN:
    case VMA_LEFT:
    case VMA_RIGHT:
        if (in_list)
            move_in_list(a);
        else
            move_in_table(a);
        break;
    case VMA_CONFIRM:
        confirm(was_asking);
        break;
    case VMA_CLEAR:
        if (!in_list && row < VITA_BUTTONS && !is_dead(row, col))
            assign(VPA_NONE);
        break;
    case VMA_PAGE_PREV:
    case VMA_PAGE_NEXT:
        if (!in_list)
            show_set(shown_set == SET_FOOT ? SET_CYBER : SET_FOOT);
        break;
    case VMA_BACK:
    case VMA_CLOSE:
        if (in_list)
            in_list = FALSE;
        else if (!was_asking)
            return a == VMA_CLOSE ? LEAVE_ALL : LEAVE;
        break;
    default:
        break;
    }
    return STAY;
}

// What is under a point: the focus goes there. TRUE if something is.
static uchar focus_at(LGPoint at) {
    LGRect rect;
    int r, c;

    if (in_list) {
        for (r = 0; r < entry_count; r++) {
            entry_rect(r, &rect);
            if (RECT_TEST_PT(&rect, at)) {
                entry = r;
                return TRUE;
            }
        }
        return FALSE;
    }
    for (r = 0; r < ROW_COUNT; r++) {
        for (c = COL_LEFT; c <= COL_RIGHT; c++) {
            cell_rect(r, c, &rect);
            if (!RECT_TEST_PT(&rect, at) || is_dead(r, c))
                continue;
            if (r != row || (c != col && r != ROW_STICKS)) { // another one isn't asked about any more
                asking_reset = FALSE;
                message = NULL;
            }
            row = r;
            if (r != ROW_STICKS)
                col = c;
            return TRUE;
        }
    }
    return FALSE;
}

// a tap does what cross does on what it touches; the cursor, if it's shown, moves the focus
static uchar pointer(const ss_mouse_event *ev) {
    LGPoint at = {ev->x, ev->y};
    LGRect rect;
    int s;

    // (not a finger that slides: its tap may have changed what is under it)
    if (ev->type != MOUSE_LDOWN && (ev->type != MOUSE_MOTION || ev->buttons != 0))
        return FALSE;
    ss_mouse_convert(&at.x, &at.y, TRUE);
    if (ev->type == MOUSE_LDOWN && !in_list) {
        for (s = 0; s < SET_COUNT; s++) {
            tab_rect(s, &rect);
            if (RECT_TEST_PT(&rect, at)) {
                message = NULL;
                asking_reset = FALSE;
                show_set(s);
                return TRUE;
            }
        }
    }
    if (!focus_at(at))
        return FALSE;
    if (ev->type == MOUSE_LDOWN)
        act(VMA_CONFIRM);
    return TRUE;
}

int vitapad_edit(void) {
    int leave = STAY;
    uchar changed = TRUE;

    vitapad_editor_on = TRUE;
    vitapad_edit_begin();
    shown_set = vita_in_cyberspace() ? SET_CYBER : SET_FOOT;
    row = 0;
    col = COL_LEFT;
    in_list = asking_reset = FALSE;
    message = NULL;

    status_bio_end();
    VitaSyncView(); // it's drawn on the screen buffer, over the view
    uiPushGlobalCursor(&globcursor);
    uiFlush();
    vitapad_menu_flush();

    while (leave == STAY) {
        VitaMenuAction a;
        ss_mouse_event ev;

        if (changed)
            draw_editor();
        changed = FALSE;
        SDLDraw();

        pump_events();
        tight_loop(FALSE);
        while (leave == STAY && (a = vitapad_menu_next()) != VMA_NONE) {
            leave = act(a);
            changed = TRUE;
        }
        while (mouse_next(&ev) == OK)
            changed |= pointer(&ev);
    }

    uiPopGlobalCursor();
    uiFlush();
    vitapad_menu_flush();
    vitapad_editor_on = FALSE;
    vitapad_edit_end();
    // as after the help screen: its caller draws the view, the MFDs and the panel
    if (!full_game_3d) {
        gr_clear(0);
        screen_draw();
    }
    status_bio_start();
    return leave == LEAVE_ALL;
}
