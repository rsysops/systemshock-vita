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
//====================================================================================
//
//		System Shock - ©1994-1995 Looking Glass Technologies, Inc.
//
//		Prefs.c	-	Handles saving and loading preferences.
//
//====================================================================================

//--------------------
//  Includes
//--------------------
#include <string.h>

#include "Shock.h"
#include "Prefs.h"

#include "popups.h"
#include "olhext.h"
#include "input.h"
#include "mainloop.h"

//--------------------
//  Filenames
//--------------------
static const char *PREFS_FILENAME = "prefs.txt";

//--------------------
//  Globals
//--------------------
ShockPrefs gShockPrefs;
char which_lang;
uchar sfx_on = TRUE;

//--------------------
//  Externs
//--------------------
extern int _fr_global_detail;
extern short mode_id;

extern uchar curr_vol_lev;
extern uchar curr_sfx_vol;
extern uchar curr_alog_vol;

extern uchar audiolog_setting;

static const char *PREF_LANGUAGE = "language";
static const char *PREF_CAPTUREMOUSE = "capture-mouse";
static const char *PREF_INVERTMOUSEY = "invert-mousey";
// The music bar's volume. Before the bar was stretched (MUSIC_VOLUME_FULL),
// "music-volume" held a loudness: read, never written, see LoadPrefs().
static const char *PREF_MUSIC_VOL = "music-level";
static const char *PREF_MUSIC_VOL_OLD = "music-volume";
static const char *PREF_MUSIC = "music";
static const char *PREF_SFX_VOL = "sfx-volume";
static const char *PREF_ALOG_VOL = "alog-volume";
static const char *PREF_VIDEOMODE = "video-mode";
static const char *PREF_DETAIL = "detail";
static const char *PREF_ONSCR_HELP = "onscreen-help";
static const char *PREF_POPUP_CURSORS = "popup-cursors";
static const char *PREF_GAMMA = "gamma";
static const char *PREF_SHADOWS = "shadows";
static const char *PREF_DOUBLE_CLICK = "double-click";
static const char *PREF_MSG_LENGTH = "message-length";
static const char *PREF_ALOG_SETTING = "alog-setting";
static const char *PREF_AUTOPLAY_LOGS = "autoplay-logs";
static const char *PREF_SAVE_TEMPLATE = "save-template";
static const char *PREF_MIDI_BACKEND = "midi-backend";
static const char *PREF_MIDI_OUTPUT = "midi-output";
static const char *VITA_GYRO = "vita-gyro";
static const char *VITA_GYRO_SPEED = "vita-gyro-speed";
static const char *VITA_CONTROLLER_SPEED = "vita-controller-speed";
static const char *VITA_CURSOR = "vita-cursor";
static const char *PREF_PROFILE = "profile";
static const char *PREF_PROFILE_VARIANTS = "profile-variants";

static void SetShockGlobals(void);

//--------------------------------------------------------------------
//	  Initialize the preferences to their default settings.
//--------------------------------------------------------------------
void SetDefaultPrefs(void) {

    gShockPrefs.prefVer = 0;
    gShockPrefs.prefPlayIntro = 1; // First time through, play the intro
    gShockPrefs.goPopupLabels = true;
    gShockPrefs.soBackMusic = true;
    gShockPrefs.soMidiBackend = 0; // DOSBox's OPL3
    gShockPrefs.soMidiOutput = 0; // default to zero
    gShockPrefs.soSoundFX = true;

    // saved in prefs file

    gShockPrefs.goLanguage = 0; // English
    gShockPrefs.goCaptureMouse = true;
    gShockPrefs.goInvertMouseY = false;
    gShockPrefs.soMusicVolume = MUSIC_VOLUME_DEFAULT;
    gShockPrefs.soSfxVolume = 100;
    gShockPrefs.soAudioLogVolume = 100;
    // 960x544, the Vita's own (svga_mode_data). A hidden setting: no menu has
    // it, the prefs file's "video-mode" does (0 = 320x200, 1 = 480x272,
    // 2 = 640x400, 3 = 640x480, 4 = 960x544)
    gShockPrefs.doVideoMode = 4;
    gShockPrefs.gyroAiming = 1;
    gShockPrefs.gyroAimingSpeed = 5;
    gShockPrefs.controllerAimingSpeed = 10;
    gShockPrefs.showCursor = false;
    gShockPrefs.profChecks = false;    // the timings alone
    gShockPrefs.profAlternate = false; // variant 1 only, what the game does
    gShockPrefs.doDetail = 3;     // Max detail.
    gShockPrefs.goOnScreenHelp = true;
    gShockPrefs.doGamma = 29;    // Default gamma (29 out of 100).
    // Smooth. A hidden setting: no menu has it, the prefs file's "shadows"
    // does ("smooth", or "original" for the light table's rows as they are;
    // anything else is smooth).
    // Read at start-up only. Without the GPU the shadows are the original ones.
    gShockPrefs.doShadows = SHADOWS_SMOOTH;
    gShockPrefs.goDoubleClick = DCLICK_DEFAULT;
    gShockPrefs.goMsgLength = 0; // Normal
    gShockPrefs.goAutoplayLogs = true;
    gShockPrefs.goSaveTemplate = true;
    audiolog_setting = 2; // Messages: both, the text and the speech

    SetShockGlobals();
}

static char *GetPrefsPathFilename(void) {
    static char filename[512];

    FILE *f = fopen(PREFS_FILENAME, "r");
    if (f != NULL) {
        fclose(f);
        strcpy(filename, PREFS_FILENAME);
    } else {
        snprintf(filename, sizeof(filename), "%s%s", VITA_PATH, PREFS_FILENAME);
    }

    return filename;
}

static char *trim(char *s) {
    while (*s && isspace(*s))
        s++;
    char *c = &s[strlen(s) - 1];
    while (c >= s && isspace(*c))
        *(c--) = '\0';
    return s;
}

// the on/off settings are written yes or no
static bool is_true(const char *s) { return strcasecmp(s, "yes") == 0; }

//--------------------------------------------------------------------
//	  Locate the preferences file and load them to set our global pref settings.
//--------------------------------------------------------------------
int16_t LoadPrefs(void) {
    FILE *f = fopen(GetPrefsPathFilename(), "r");
    if (!f) {
        // file can't be open, write default preferences
        return SavePrefs();
    }

    char line[64];
    int old_music_vol = -1; // "music-volume", if there and not "music-level"
    bool music_level_read = false;
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq)
            continue;
        *eq = '\0';

        const char *key = trim(line);
        const char *value = trim(eq + 1);

        if (strcasecmp(key, PREF_LANGUAGE) == 0) {
            int lang = atoi(value);
            if (lang >= 0 && lang <= 2)
                gShockPrefs.goLanguage = lang;
        } else if (strcasecmp(key, PREF_CAPTUREMOUSE) == 0) {
            gShockPrefs.goCaptureMouse = is_true(value);
        } else if (strcasecmp(key, PREF_INVERTMOUSEY) == 0) {
            gShockPrefs.goInvertMouseY = is_true(value);
        } else if (strcasecmp(key, PREF_MUSIC_VOL) == 0) {
            int vol = atoi(value);
            if (vol >= 0 && vol <= 100) {
                // the music plays unless this or "music" turns it off, in
                // either order (files from before "music" don't have it)
                if (vol == 0)
                    gShockPrefs.soBackMusic = false;
                gShockPrefs.soMusicVolume = vol;
                music_level_read = true;
            }
        } else if (strcasecmp(key, PREF_MUSIC_VOL_OLD) == 0) {
            int vol = atoi(value);
            if (vol >= 0 && vol <= 100)
                old_music_vol = vol;
        } else if (strcasecmp(key, PREF_MUSIC) == 0) {
            if (!is_true(value))
                gShockPrefs.soBackMusic = false;
        } else if (strcasecmp(key, PREF_SFX_VOL) == 0) {
            int vol = atoi(value);
            if (vol >= 0 && vol <= 100) {
                gShockPrefs.soSoundFX = vol > 0;
                gShockPrefs.soSfxVolume = vol;
            }
        } else if (strcasecmp(key, PREF_ALOG_VOL) == 0) {
            int vol = atoi(value);
            if (vol >= 0 && vol <= 100)
                gShockPrefs.soAudioLogVolume = vol;
        } else if (strcasecmp(key, PREF_VIDEOMODE) == 0) {
            int mode = atoi(value);
            if (mode >= 0 && mode <= 4)
                gShockPrefs.doVideoMode = mode;
        } else if (strcasecmp(key, PREF_DETAIL) == 0) {
            int detail = atoi(value);
            if (detail >= 0 && detail <= 3)
                gShockPrefs.doDetail = detail;
        } else if (strcasecmp(key, PREF_ONSCR_HELP) == 0) {
            gShockPrefs.goOnScreenHelp = is_true(value);
        } else if (strcasecmp(key, PREF_POPUP_CURSORS) == 0) {
            gShockPrefs.goPopupLabels = is_true(value);
        } else if (strcasecmp(key, PREF_GAMMA) == 0) {
            int gamma = atoi(value);
            if (gamma < 10)
                gamma = 10;
            if (gamma > 100)
                gamma = 100;
            gShockPrefs.doGamma = gamma;
        } else if (strcasecmp(key, PREF_SHADOWS) == 0) {
            if (strcasecmp(value, "smooth") == 0)
                gShockPrefs.doShadows = SHADOWS_SMOOTH;
            else if (strcasecmp(value, "original") == 0)
                gShockPrefs.doShadows = SHADOWS_ORIGINAL;
        } else if (strcasecmp(key, PREF_DOUBLE_CLICK) == 0) {
            int dclick = atoi(value);
            if (dclick >= 0 && dclick <= USHRT_MAX)
                gShockPrefs.goDoubleClick = (ushort)dclick;
        } else if (strcasecmp(key, PREF_MSG_LENGTH) == 0) {
            int ml = atoi(value);
            if (ml >= 0 && ml <= 1)
                gShockPrefs.goMsgLength = ml;
        } else if (strcasecmp(key, PREF_ALOG_SETTING) == 0) {
            int as = atoi(value);
            if (as >= 0 && as <= 2)
                audiolog_setting = as;
        } else if (strcasecmp(key, PREF_AUTOPLAY_LOGS) == 0) {
            gShockPrefs.goAutoplayLogs = is_true(value);
        } else if (strcasecmp(key, PREF_SAVE_TEMPLATE) == 0) {
            gShockPrefs.goSaveTemplate = is_true(value);
        } else if (strcasecmp(key, PREF_MIDI_BACKEND) == 0) {
            int mb = atoi(value);
            if (mb >= 0 && mb < OPT_SEQ_Max)
                gShockPrefs.soMidiBackend = (short)mb;
        } else if (strcasecmp(key, PREF_MIDI_OUTPUT) == 0) {
            int mo = atoi(value);
            if (mo >= 0)
                gShockPrefs.soMidiOutput = (short)mo;
        }
        else if (strcasecmp(key, VITA_GYRO) == 0) {
            gShockPrefs.gyroAiming = is_true(value);
        } else if (strcasecmp(key, VITA_GYRO_SPEED) == 0) {
            int gas = atoi(value);
            if (gas >= 0 && gas <= 15)
                gShockPrefs.gyroAimingSpeed = gas;
        } else if (strcasecmp(key, VITA_CONTROLLER_SPEED) == 0) {
            int cas = atoi(value);
            if (cas >= 0 && cas <= 25)
                gShockPrefs.controllerAimingSpeed = cas;
        } else if (strcasecmp(key, VITA_CURSOR) == 0) {
            gShockPrefs.showCursor = is_true(value);
        } else if (strcasecmp(key, PREF_PROFILE) == 0) {
            gShockPrefs.profChecks = strcasecmp(value, "checks") == 0;
        } else if (strcasecmp(key, PREF_PROFILE_VARIANTS) == 0) {
            gShockPrefs.profAlternate = strcasecmp(value, "alternate") == 0;
        }
    }

    // A file from before the stretched bar: the bar where the music is as
    // loud as before (72 gives 96), or its end for a louder one. Written as
    // "music-level" at the next save of the settings.
    if (old_music_vol >= 0 && !music_level_read) {
        int vol = (old_music_vol * 100 + MUSIC_VOLUME_FULL / 2) / MUSIC_VOLUME_FULL;
        if (old_music_vol == 0)
            gShockPrefs.soBackMusic = false;
        gShockPrefs.soMusicVolume = vol > 100 ? 100 : vol;
    }

    fclose(f);
    SetShockGlobals();
    return 0;
}

//--------------------------------------------------------------------
//	  Save global settings in the preferences file.
//--------------------------------------------------------------------
static bool save_wanted;

void SavePrefsLater(void) { save_wanted = true; }

void SavePrefsIfWanted(void) {
    if (save_wanted)
        SavePrefs();
}

int16_t SavePrefs(void) {
    save_wanted = false;

    // What was last written: the same text isn't written again. The options
    // panel saves each time it closes, a setting changed or not, and a write
    // waits for the memory card, however long it takes.
    static char written[1024];
    char text[sizeof(written)];
    size_t at = 0;

    at += snprintf(text + at, sizeof(text) - at, "%s = %d\n", PREF_LANGUAGE, which_lang);
    at += snprintf(text + at, sizeof(text) - at, "%s = %s\n", PREF_CAPTUREMOUSE, gShockPrefs.goCaptureMouse ? "yes" : "no");
    at += snprintf(text + at, sizeof(text) - at, "%s = %s\n", PREF_INVERTMOUSEY, gShockPrefs.goInvertMouseY ? "yes" : "no");
    at += snprintf(text + at, sizeof(text) - at, "%s = %d\n", PREF_MUSIC_VOL, gShockPrefs.soMusicVolume);
    at += snprintf(text + at, sizeof(text) - at, "%s = %s\n", PREF_MUSIC, gShockPrefs.soBackMusic ? "yes" : "no");
    at += snprintf(text + at, sizeof(text) - at, "%s = %d\n", PREF_SFX_VOL, sfx_on ? curr_sfx_vol : 0);
    at += snprintf(text + at, sizeof(text) - at, "%s = %d\n", PREF_ALOG_VOL, curr_alog_vol);
    at += snprintf(text + at, sizeof(text) - at, "%s = %d\n", PREF_VIDEOMODE, mode_id);
    at += snprintf(text + at, sizeof(text) - at, "%s = %d\n", PREF_DETAIL, _fr_global_detail);
    at += snprintf(text + at, sizeof(text) - at, "%s = %s\n", PREF_ONSCR_HELP, gShockPrefs.goOnScreenHelp ? "yes" : "no");
    at += snprintf(text + at, sizeof(text) - at, "%s = %s\n", PREF_POPUP_CURSORS, popup_cursors ? "yes" : "no");
    at += snprintf(text + at, sizeof(text) - at, "%s = %d\n", PREF_GAMMA, gShockPrefs.doGamma);
    at += snprintf(text + at, sizeof(text) - at, "%s = %s\n", PREF_SHADOWS,
                   gShockPrefs.doShadows == SHADOWS_ORIGINAL ? "original" : "smooth");
    at += snprintf(text + at, sizeof(text) - at, "%s = %d\n", PREF_DOUBLE_CLICK, gShockPrefs.goDoubleClick);
    at += snprintf(text + at, sizeof(text) - at, "%s = %d\n", PREF_MSG_LENGTH, gShockPrefs.goMsgLength);
    at += snprintf(text + at, sizeof(text) - at, "%s = %d\n", PREF_ALOG_SETTING, audiolog_setting);
    at += snprintf(text + at, sizeof(text) - at, "%s = %s\n", PREF_AUTOPLAY_LOGS, gShockPrefs.goAutoplayLogs ? "yes" : "no");
    at += snprintf(text + at, sizeof(text) - at, "%s = %s\n", PREF_SAVE_TEMPLATE, gShockPrefs.goSaveTemplate ? "yes" : "no");
    at += snprintf(text + at, sizeof(text) - at, "%s = %d\n", PREF_MIDI_BACKEND, gShockPrefs.soMidiBackend);
    at += snprintf(text + at, sizeof(text) - at, "%s = %d\n", PREF_MIDI_OUTPUT, gShockPrefs.soMidiOutput);
    at += snprintf(text + at, sizeof(text) - at, "%s = %s\n", VITA_GYRO, gShockPrefs.gyroAiming ? "yes" : "no");
    at += snprintf(text + at, sizeof(text) - at, "%s = %d\n", VITA_GYRO_SPEED, gShockPrefs.gyroAimingSpeed);
    at += snprintf(text + at, sizeof(text) - at, "%s = %d\n", VITA_CONTROLLER_SPEED, gShockPrefs.controllerAimingSpeed);
    at += snprintf(text + at, sizeof(text) - at, "%s = %s\n", VITA_CURSOR, gShockPrefs.showCursor ? "yes" : "no");
    at += snprintf(text + at, sizeof(text) - at, "%s = %s\n", PREF_PROFILE, gShockPrefs.profChecks ? "checks" : "timings");
    at += snprintf(text + at, sizeof(text) - at, "%s = %s\n", PREF_PROFILE_VARIANTS,
                   gShockPrefs.profAlternate ? "alternate" : "one");
    if (at >= sizeof(text)) // (never: the text is under half of that)
        at = sizeof(text) - 1;
    if (strcmp(text, written) == 0)
        return 0;

    INFO("Saving preferences");

    FILE *f = fopen(GetPrefsPathFilename(), "w");
    if (!f) {
        printf("ERROR: Failed to open preferences file\n");
        return -1;
    }
    if (fwrite(text, 1, at, f) == at)
        strcpy(written, text);
    fclose(f);
    return 0;
}

//--------------------------------------------------------------------
//  Set the corresponding Shock globals from the prefs structure.
//--------------------------------------------------------------------
static void SetShockGlobals(void) {
    popup_cursors = gShockPrefs.goPopupLabels;
    olh_active = gShockPrefs.goOnScreenHelp;
    which_lang = gShockPrefs.goLanguage;

    sfx_on = gShockPrefs.soSoundFX;
    curr_vol_lev = gShockPrefs.soMusicVolume;
    curr_sfx_vol = gShockPrefs.soSfxVolume;
    curr_alog_vol = gShockPrefs.soAudioLogVolume;

    mode_id = gShockPrefs.doVideoMode;
    _fr_global_detail = gShockPrefs.doDetail;
}
