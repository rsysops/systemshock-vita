/*

Copyright (C) 2015-2018 Night Dive Studios, LLC.
Copyright (C) 2019 Shockolate Project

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
// DG 2018: (eventually) SDL versions of the functions previously in kbMac.c, mouse.c and kbcook.c
//

#include "lg.h"
#include "kb.h"
#include "keydefs.h"
#include "mouse.h"
#include <stdlib.h>
#include <SDL.h>
#include <3d.h>
#include <psp2/ime_dialog.h>

extern SDL_Window *window;
extern SDL_Renderer *renderer;


#include <math.h>
#include "Shock.h"
#include "Prefs.h"
#include "rect.h"
#include "mfdext.h"

// Mirrors mainloop.h, which INPUT_LIB has no include path to; identifies the
// main-menu/setup loop, whose cursor is hidden (VitaMenuCursorHidden()).
extern short _current_loop;
#define SETUP_LOOP 4

// set while the in-game options panel is open (wrapper.c)
extern uchar wrapper_panel_on;
// set while the help / controls screen is shown (olh.c)
extern uchar olh_overlay_on;

// The buttons and the left stick are the game's and the menus' actions (vitapad.c), and
// in cyberspace the right stick too; no keys
extern int vita_in_cyberspace(void);
extern void vitapad_button(int button, int down);
extern void vitapad_pump_end(void);
extern int vitapad_sticks_swapped(void);

// Whether neither a menu nor the help screen is in front: the right stick moves the
// cursor or looks
static bool no_menu_in_front(void) {
    return _current_loop != SETUP_LOOP && !wrapper_panel_on && !olh_overlay_on;
}

// Menus are driven by the focus highlight, so unless the Vita option shows it the cursor is
// neither drawn there (see bitmap_cursor_drawfunc()) nor moved by the right stick; touch still works
bool VitaMenuCursorHidden(void) {
    return !gShockPrefs.showCursor && !no_menu_in_front();
}

#define VITA_TEXT_BUFFER_SIZE 32

enum
{
    CONTROLLER_R_DEADZONE = 4000,
    VITA_FULLSCREEN_WIDTH = 960,
    VITA_FULLSCREEN_HEIGHT = 544
};

// cursor movement speed
const float CURSOR_SPEED = 0.000005f;
// bigger value correndsponds to faster pointer movement speed with bigger stick axis values
const float CONTROLLER_AXIS_SPEEDUP = 1.03f;
// size of rear swap for MFD switching
const float MFD_SWIPE_SIZE = 0.3f;
const float GYRO_SPEED_MOD = 0.05f;

extern SDL_GameController *gameController;
extern SDL_Sensor *vitaGyro;
extern ShockPrefs gShockPrefs;

// rear touchpad stuff
SDL_FingerID first_finger_rear_id = 0;
int16_t num_rear_touches = 0;
float rear_start_pos_y = 0;

// all kind of control related stuff
static int stickX[2], stickY[2]; // left and right, before any deadzone; right and down > 0
uint32_t lastControllerTime = 0;
float emulatedPointerPosX;
float emulatedPointerPosY;
SDL_FingerID firstFingerId = 0;
int16_t numTouches = 0;

int relativeRightXAxis = 0;
int relativeRightYAxis = 0;

// hacky way of dealing with Vita text input
char vita_input_text[VITA_TEXT_BUFFER_SIZE];
int vita_text_input_active;
static int vita_ime_entered;             // the keyboard last closed with its Enter (VitaKeyboardEntered)
int per_frame_keydown_emulation = 0;
int text_input_active = 0;
int current_char_position = 0;
int current_key_down = 1;


void EmulateTextInput()
{
    if (!text_input_active)
        return;

    char current_char = vita_input_text[current_char_position];

    if (current_key_down && per_frame_keydown_emulation) {
        SDL_Event ev_txt;
        ev_txt.type = SDL_TEXTINPUT;
        ev_txt.text.text[0] = current_char;
        ev_txt.text.text[1] = '\0';
        SDL_PushEvent(&ev_txt);
    } else {
        // use only lower case for button up events
        if (isupper(current_char)) {
            current_char = tolower(current_char);
        }

        SDL_Event ev_kbd;
        ev_kbd.type = SDL_KEYUP;
        ev_kbd.key.state = SDL_RELEASED;
        ev_kbd.key.keysym.mod = SDL_GetModState();
        ev_kbd.key.keysym.sym = current_char;
        ev_kbd.key.keysym.scancode = SDL_GetScancodeFromKey(current_char);
        SDL_PushEvent(&ev_kbd);
        current_char_position++;
    }

    current_key_down = current_key_down ? 0 : 1;

    if (current_char_position >= VITA_TEXT_BUFFER_SIZE || vita_input_text[current_char_position] == '\0') {
        current_char_position = 0;
        // the save slots' mode only sends key-ups and so can end on 0, which
        // would make the next text's first character a key-up alone
        current_key_down = 1;
        text_input_active = 0;
    }
}

// The stick that moves (the left one, unless controls.txt swaps them), before any
// deadzone, vitapad.c having its own: -32768 to 32767, left and up < 0
void VitaPadMoveStick(int *x, int *y)
{
    const int stick = vitapad_sticks_swapped() ? 1 : 0;
    *x = stickX[stick];
    *y = stickY[stick];
}

// The stick that looks, or moves the cursor (the right one, unless they're swapped):
// 0 within its deadzone
void VitaPadLookStick(int *x, int *y)
{
    const int stick = vitapad_sticks_swapped() ? 0 : 1;
    *x = abs(stickX[stick]) > CONTROLLER_R_DEADZONE ? stickX[stick] : 0;
    *y = abs(stickY[stick]) > CONTROLLER_R_DEADZONE ? stickY[stick] : 0;
}

// The gyro's turn and pitch for this frame in cyberspace, as get_mouselook_vel() gives
// them in free look, but whether the system cursor shows or not.
void VitaPadGyro(int *vx, int *vy)
{
    *vx = relativeRightXAxis;
    *vy = relativeRightYAxis;
}

void ProcessControllerAxisMotion()
{
    const uint32_t currentTime = SDL_GetTicks();
    const uint32_t deltaTime = currentTime - lastControllerTime;
    lastControllerTime = currentTime;
    int lookX, lookY;
    VitaPadLookStick(&lookX, &lookY);

    // in cyberspace the right stick turns and pitches (fly(), vitapad.c), the
    // cursor staying at the centre; only the gyro goes through relativeRight*Axis
    const bool rightStickAims = !vita_in_cyberspace() || !no_menu_in_front();
    relativeRightXAxis = rightStickAims ? (int)((0.000005f + 0.000001f * gShockPrefs.controllerAimingSpeed) * lookX * deltaTime) : 0;
    relativeRightYAxis = rightStickAims ? (int)((0.000005f + 0.000001f * gShockPrefs.controllerAimingSpeed) * lookY * deltaTime) : 0;

    if ((lookX != 0 || lookY != 0) && !VitaMenuCursorHidden() && rightStickAims) {
        int physical_width, physical_height;
        SDL_GetWindowSize(window, &physical_width, &physical_height);

        const int16_t xSign = (lookX > 0) - (lookX < 0);
        const int16_t ySign = (lookY > 0) - (lookY < 0);

        emulatedPointerPosX += pow(abs(lookX), CONTROLLER_AXIS_SPEEDUP) * xSign * deltaTime
                            * CURSOR_SPEED * ((float)physical_width / VITA_FULLSCREEN_WIDTH);
        emulatedPointerPosY += pow(abs(lookY), CONTROLLER_AXIS_SPEEDUP) * ySign * deltaTime
                            * CURSOR_SPEED * ((float)physical_height / VITA_FULLSCREEN_HEIGHT);

        if (emulatedPointerPosX < 0)
            emulatedPointerPosX = 0;
        else if (emulatedPointerPosX >= physical_width)
            emulatedPointerPosX = physical_width - 1;

        if (emulatedPointerPosY < 0)
            emulatedPointerPosY = 0;
        else if (emulatedPointerPosY >= physical_height)
            emulatedPointerPosY = physical_height - 1;

        SDL_Event ev;
        ev.type = SDL_MOUSEMOTION;
        ev.motion.x = emulatedPointerPosX;
        ev.motion.y = emulatedPointerPosY;
        SDL_PushEvent(&ev);
    }

    // gyro controls
    if (gShockPrefs.gyroAiming) {
        float gyro[3] = { 0.f };
        SDL_SensorGetData(vitaGyro, gyro, 3);
        relativeRightXAxis += (int)(-gyro[1] * (gShockPrefs.gyroAimingSpeed + 5) * deltaTime * GYRO_SPEED_MOD);
        relativeRightYAxis += (int)(-gyro[0] * (gShockPrefs.gyroAimingSpeed + 5) * deltaTime * GYRO_SPEED_MOD);
    }
}

void HandleControllerAxisEvent(SDL_ControllerAxisEvent motion)
{
    if (motion.axis == SDL_CONTROLLER_AXIS_LEFTX)
        stickX[0] = motion.value;
    else if (motion.axis == SDL_CONTROLLER_AXIS_LEFTY)
        stickY[0] = motion.value;
    else if (motion.axis == SDL_CONTROLLER_AXIS_RIGHTX)
        stickX[1] = motion.value;
    else if (motion.axis == SDL_CONTROLLER_AXIS_RIGHTY)
        stickY[1] = motion.value;
}

// The Vita's keyboard, opened here and not by SDL, whose keyboard can't start
// on a text. What SDL did once it closes, VitaPollKeyboard does.
static int vita_ime_open, vita_ime_min, vita_ime_max;
static SceWChar16 vita_ime_initial[VITA_TEXT_BUFFER_SIZE];
static SceWChar16 vita_ime_text[SCE_IME_DIALOG_MAX_TEXT_LENGTH + 1];

static void VitaOpenKeyboard(void)
{
    static SceWChar16 no_title[1];
    SceImeDialogParam param;

    memset(vita_ime_text, 0, sizeof(vita_ime_text));
    // as SDL had it, but for the text it starts on, how long it may get and
    // its letters: plain ASCII, all the game takes
    sceImeDialogParamInit(&param);
    param.supportedLanguages = 0;
    param.languagesForced = SCE_FALSE;
    param.type = SCE_IME_TYPE_BASIC_LATIN;
    param.option = 0;
    param.textBoxMode = SCE_IME_DIALOG_TEXTBOX_MODE_WITH_CLEAR;
    param.maxTextLength = vita_ime_max;
    param.title = no_title;
    param.initialText = vita_ime_initial;
    param.inputTextBuffer = vita_ime_text;
    vita_ime_open = sceImeDialogInit(&param) >= 0;
    if (!vita_ime_open)
        vita_text_input_active = 0;
}

void VitaStartTextInput(int emulate_every_frame, const char *initial, int min_length, int max_length)
{
    int i;

    // SDL lets the text events through, without a keyboard of its own
    SDL_SetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD, "0");
    SDL_StartTextInput();
    vita_text_input_active = 1;
    per_frame_keydown_emulation = emulate_every_frame;
    vita_ime_entered = 0;
    // each keyboard's text starts afresh, whatever the last one left
    text_input_active = 0;
    current_char_position = 0;
    current_key_down = 1;
    if (vita_ime_open)
        return;

    vita_ime_max = max_length < 1 ? 1 : max_length > VITA_TEXT_BUFFER_SIZE - 1 ? VITA_TEXT_BUFFER_SIZE - 1 : max_length;
    vita_ime_min = min_length > vita_ime_max ? vita_ime_max : min_length;
    for (i = 0; initial[i] != '\0' && i < vita_ime_max; i++)
        vita_ime_initial[i] = (unsigned char)initial[i];
    vita_ime_initial[i] = 0;
    VitaOpenKeyboard();
}

// The keyboard closed: its text goes to the game as SDL's text event, then
// Enter, if it was closed with its Enter. Enter on too short a text opens the
// keyboard again, on what it was opened with. A save slot's keyboard closed
// with ○ types nothing, changed or not, and the slot's name stays (New
// Game's, typed a letter a frame, gets its text either way).
static void VitaPollKeyboard(void)
{
    SceImeDialogResult result;
    SDL_Event ev;
    char text[VITA_TEXT_BUFFER_SIZE];
    int i, n = 0;

    if (!vita_ime_open || sceImeDialogGetStatus() != SCE_COMMON_DIALOG_STATUS_FINISHED)
        return;
    memset(&result, 0, sizeof(result));
    sceImeDialogGetResult(&result);
    sceImeDialogTerm();
    vita_ime_open = 0;

    for (i = 0; vita_ime_text[i] != 0 && n < VITA_TEXT_BUFFER_SIZE - 1; i++)
        if (vita_ime_text[i] < 0x80)
            text[n++] = (char)vita_ime_text[i];
    text[n] = '\0';
    if (result.button == SCE_IME_DIALOG_BUTTON_ENTER && n < vita_ime_min) {
        VitaOpenKeyboard();
        return;
    }
    vita_ime_entered = result.button == SCE_IME_DIALOG_BUTTON_ENTER;

    if (n > 0 && (vita_ime_entered || per_frame_keydown_emulation)) {
        memset(&ev, 0, sizeof(ev));
        ev.type = SDL_TEXTINPUT;
        SDL_strlcpy(ev.text.text, text, sizeof(ev.text.text));
        SDL_PushEvent(&ev); // ends the keyboard's wait (see SDL_TEXTINPUT)
    } else {
        vita_text_input_active = 0;
    }
    if (result.button == SCE_IME_DIALOG_BUTTON_ENTER) {
        memset(&ev, 0, sizeof(ev));
        ev.type = SDL_KEYDOWN;
        ev.key.state = SDL_PRESSED;
        ev.key.keysym.sym = SDLK_RETURN;
        ev.key.keysym.scancode = SDL_SCANCODE_RETURN;
        SDL_PushEvent(&ev);
        ev.type = SDL_KEYUP;
        ev.key.state = SDL_RELEASED;
        SDL_PushEvent(&ev);
    }
}

int VitaKeyboardEntered(void)
{
    return vita_ime_entered;
}

int VitaKeyboardOpen(void)
{
    return vita_text_input_active;
}

int VitaKeyboardShown(void)
{
    return vita_ime_open;
}

enum { kNumKBevents = 128, kNumMouseEvents = 128 };

// queue keyboard events, created in pump_events(), consumed by kb_next()
static kbs_event kbEvents[kNumKBevents];
static int nextKBevent = 0; // where next to insert (also, if 0 there are no events)

static void addKBevent(const kbs_event *ev) {
    if (nextKBevent < kNumKBevents) {
        kbEvents[nextKBevent] = *ev;
        ++nextKBevent;
    } else {
        // printf("WTF, the kbEvents queue is full?!");
        // drop the oldest event
        memmove(&kbEvents[0], &kbEvents[1], sizeof(kbs_event) * (kNumKBevents - 1));
        kbEvents[kNumKBevents - 1] = *ev;
    }
}

// same for mouse events, also created in pump_events(), consumed by mouse_next()
static ss_mouse_event mouseEvents[kNumMouseEvents];
static int nextMouseEvent = 0;

// latest mouse state as input for MousePollProc() in mouse.c
ss_mouse_event latestMouseEvent;

static void addMouseEvent(const ss_mouse_event *ev) {
    latestMouseEvent = *ev;

    if (nextMouseEvent < kNumMouseEvents) {
        mouseEvents[nextMouseEvent] = latestMouseEvent;
        ++nextMouseEvent;
    } else {
        // printf("WTF, the mouseEvents queue is full?!");
        // drop the oldest event
        memmove(&mouseEvents[0], &mouseEvents[1], sizeof(ss_mouse_event) * (kNumMouseEvents - 1));
        mouseEvents[kNumMouseEvents - 1] = latestMouseEvent;
    }
}

int MouseX;
int MouseY;

int MouseChaosX;
int MouseChaosY;

extern bool MouseCaptured;

void SetMouseXY(int mx, int my) {
    int physical_width, physical_height;
    SDL_GetWindowSize(window, &physical_width, &physical_height);

    int w, h;
    w = physical_width;
    h = physical_height;

    float scale_x = (float)physical_width / w;
    float scale_y = (float)physical_height / h;

    int x, y;
    if (scale_x >= scale_y) {
        x = (physical_width - w * scale_x) / 2;
        y = 0;
    } else {
        x = 0;
        y = (physical_height - h * scale_y) / 2;
    }

    bool inside = (mx >= x && mx < x + w && my >= y && my < y + h);
    bool focus = (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS); //checking mouse focus isn't what we want here

    if (!inside && focus) {
        if (mx < x)
            mx = x;
        if (mx > x + w - 1)
            mx = x + w - 1;
        if (my < y)
            my = y;
        if (my > y + h - 1)
            my = y + h - 1;
    }

    if (focus) {
        MouseX = mx;
        MouseY = my;
    }

    SDL_ShowCursor((!focus || (!inside && !MouseCaptured)) ? SDL_ENABLE : SDL_DISABLE);
}

void get_mouselook_vel(int *vx, int *vy);

extern bool TriggerRelMouseMode;

static SDL_bool saved_rel_mouse = FALSE;

// the Mac's key codes, which the game has for the letters typed
uchar Ascii2Code[95] = {
    0x31, // space
    0x12, // !
    0x27, // "
    0x14, // #
    0x15, // $
    0x17, // %
    0x1A, // &
    0x27, // '
    0x19, // (
    0x1D, // )
    0x1C, // *
    0x18, // +
    0x2B, // ,
    0x1B, // -
    0x2F, // .
    0x2C, // /
    0x1D, // 0
    0x12, // 1
    0x13, // 2
    0x14, // 3
    0x15, // 4
    0x17, // 5
    0x16, // 6
    0x1A, // 7
    0x1C, // 8
    0x19, // 9
    0x29, // :
    0x29, // ;
    0x2B, // <
    0x18, // =
    0x2F, // >
    0x2C, // ?
    0x13, // @
    0x00, // A
    0x0B, // B
    0x08, // C
    0x02, // D
    0x0E, // E
    0x03, // F
    0x05, // G
    0x04, // H
    0x22, // I
    0x26, // J
    0x28, // K
    0x25, // L
    0x2E, // M
    0x2D, // N
    0x1F, // O
    0x23, // P
    0x0C, // Q
    0x0F, // R
    0x01, // S
    0x11, // T
    0x20, // U
    0x09, // V
    0x0D, // W
    0x07, // X
    0x10, // Y
    0x06, // Z
    0x21, // [
    0x2A, // backslash
    0x1E, // ]
    0x16, // ^
    0x1B, // _
    0x32, // `
    0x00, // a
    0x0B, // b
    0x08, // c
    0x02, // d
    0x0E, // e
    0x03, // f
    0x05, // g
    0x04, // h
    0x22, // i
    0x26, // j
    0x28, // k
    0x25, // l
    0x2E, // m
    0x2D, // n
    0x1F, // o
    0x23, // p
    0x0C, // q
    0x0F, // r
    0x01, // s
    0x11, // t
    0x20, // u
    0x09, // v
    0x0D, // w
    0x07, // x
    0x10, // y
    0x06, // z
    0x21, // {
    0x2A, // |
    0x1E, // }
    0x32  // ~
};

// A mouse button at the cursor, for the screen's parts that only work by pointing
// (MFDs, inventory, keypads...): vitapad.c's click, and its fire, use and quick use
// off the 3D view (right: the right button, as the inventory's drop; shifted: a
// shift click, as its pick up)
void VitaPadClick(int right, int down, int shifted)
{
    ss_mouse_event mouseEvent = {0};

    if (right) {
        mouseEvent.type = down ? MOUSE_RDOWN : MOUSE_RUP;
        mouseEvent.buttons = down ? (1 << MOUSE_RBUTTON) : 0;
    } else {
        mouseEvent.type = down ? MOUSE_LDOWN : MOUSE_LUP;
        mouseEvent.buttons = down ? (1 << MOUSE_LBUTTON) : 0;
    }
    mouseEvent.x = MouseX;
    mouseEvent.y = MouseY;
    mouseEvent.timestamp = mouse_get_time();
    mouseEvent.modifiers = shifted ? 1 : 0;
    addMouseEvent(&mouseEvent);
}

// The system keyboard doesn't take the touch panels from the game: a key
// tapped on it was also a tap on what lies under it (a save slot, which then
// got the save). So a finger that touches while the keyboard is open is the
// keyboard's, to its release, even once the keyboard has closed (the finger on
// its Enter). A finger already down when it opened ends as usual.
#define IME_FINGERS_MAX 10
static struct {
    SDL_TouchID touch;
    SDL_FingerID finger;
} ime_fingers[IME_FINGERS_MAX];
static int ime_finger_count;

static bool KeyboardTakesTouch(const SDL_TouchFingerEvent *event)
{
    int i;

    for (i = 0; i < ime_finger_count; i++) {
        if (ime_fingers[i].touch == event->touchId && ime_fingers[i].finger == event->fingerId) {
            if (event->type == SDL_FINGERUP)
                ime_fingers[i] = ime_fingers[--ime_finger_count];
            return true;
        }
    }
    if (!vita_ime_open)
        return false;
    if (event->type == SDL_FINGERDOWN) {
        if (ime_finger_count < IME_FINGERS_MAX) {
            ime_fingers[ime_finger_count].touch = event->touchId;
            ime_fingers[ime_finger_count].finger = event->fingerId;
            ime_finger_count++;
        }
        return true;
    }
    return event->type == SDL_FINGERMOTION;
}

// In cyberspace the cursor lives at the centre, where R fires and L uses. A touch
// moves it (steering while held, taps on the software list or the MFDs), and it
// goes back once the game's double-click wait after the release is over (both
// timings follow the Input page's double-click bar), so the second tap of a
// double tap still finds it where the first left it: moving it away would drop
// the pending click (ui_flush_mouse_events(), event.c). A new touch cancels it.
extern ushort uiDoubleClickTime, uiDoubleClickDelay;
void middleize_mouse(void);
static uint32_t cyberRecentreAt; // mouse_get_time() ticks; 0: nothing to do

static void CyberRecentreCursor(void)
{
    if (!cyberRecentreAt || numTouches > 0 || (int32_t)(mouse_get_time() - cyberRecentreAt) < 0)
        return;
    cyberRecentreAt = 0;
    if (!vita_in_cyberspace() || !no_menu_in_front())
        return;

    middleize_mouse();

    ss_mouse_event centre = {0};
    centre.type = MOUSE_MOTION;
    centre.x = MouseX;
    centre.y = MouseY;
    centre.timestamp = mouse_get_time();
    addMouseEvent(&centre);
}

void HandleTouchEvent(SDL_TouchFingerEvent event)
{
    if (KeyboardTakesTouch(&event))
        return;

    // SDL2's Vita touch backend has changed the numeric ID assigned to the front panel
    // across versions (0, then 1+); look it up by device index instead of hardcoding it,
    // since front is always registered as touch device index 0.
    SDL_TouchID frontTouchId = SDL_GetTouchDevice(0);

    // ignore back touchpad
    if (event.touchId != frontTouchId) {
        if (event.type == SDL_FINGERDOWN) {
            ++num_rear_touches;
            if (num_rear_touches == 1) {
                first_finger_rear_id = event.fingerId;
                rear_start_pos_y = event.y;
            }
        } else if (event.type == SDL_FINGERUP) {
            --num_rear_touches;
        }

        if (first_finger_rear_id == event.fingerId) {
            if (event.type == SDL_FINGERUP) {
                float swipe_size = event.y - rear_start_pos_y;

                if (fabs(swipe_size) > MFD_SWIPE_SIZE) {
                    uint32_t mfd_id = event.x < 0.5f ? MFD_LEFT : MFD_RIGHT;

                    if (swipe_size > 0) {
                        mfd_next_slot(mfd_id);
                    } else {
                        mfd_previous_slot(mfd_id);
                    }
                }
            }
        }

        return;
    }

    if (event.type == SDL_FINGERDOWN) {
        ++numTouches;
        if (numTouches == 1) {
            firstFingerId = event.fingerId;
        }
        cyberRecentreAt = 0;
    } else if (event.type == SDL_FINGERUP) {
        --numTouches;
        if (numTouches == 0 && vita_in_cyberspace()) {
            // the double-click wait, from the release (a little more, to be sure)
            cyberRecentreAt = mouse_get_time() + uiDoubleClickTime + uiDoubleClickDelay * 5 + 14;
            if (!cyberRecentreAt)
                cyberRecentreAt = 1;
        }
    }

    if (firstFingerId == event.fingerId) {
        int physical_width, physical_height;
        SDL_GetWindowSize(window, &physical_width, &physical_height);

        emulatedPointerPosX = (float)(VITA_FULLSCREEN_WIDTH * event.x - destRect.x) * ((float)(physical_width) / destRect.w);
        emulatedPointerPosY = (float)(VITA_FULLSCREEN_HEIGHT * event.y - destRect.y) * ((float)(physical_height) / destRect.h);

        float emulatedPointerPosDX = (float)(VITA_FULLSCREEN_WIDTH * event.dx) * ((float)(physical_width) / destRect.w);
        float emulatedPointerPosDY = (float)(VITA_FULLSCREEN_HEIGHT * event.dy) * ((float)(physical_height) / destRect.h);

        if (emulatedPointerPosX < 0)
            emulatedPointerPosX = 0;
        else if (emulatedPointerPosX >= physical_width)
            emulatedPointerPosX = physical_width - 1;

        if (emulatedPointerPosY < 0)
            emulatedPointerPosY = 0;
        else if (emulatedPointerPosY >= physical_height)
            emulatedPointerPosY = physical_height - 1;

        {
            // call this first; it sets MouseX and MouseY
            if (SDL_GetRelativeMouseMode() == SDL_TRUE) {
                SetMouseXY(MouseX + emulatedPointerPosDX, MouseY + emulatedPointerPosDY);
            } else {
                SetMouseXY(emulatedPointerPosX, emulatedPointerPosY);
            }

            ss_mouse_event mouseEvent = {0};
            mouseEvent.type = MOUSE_MOTION;
            mouseEvent.x = MouseX;
            mouseEvent.y = MouseY;
            mouseEvent.buttons = 0;
            mouseEvent.buttons |= (1 << MOUSE_LBUTTON);
            mouseEvent.timestamp = mouse_get_time();
            addMouseEvent(&mouseEvent);

            if (TriggerRelMouseMode) {
                TriggerRelMouseMode = FALSE;

                SDL_SetRelativeMouseMode(SDL_TRUE);
                // throw away this first relative mouse reading
                int mvelx, mvely;
                get_mouselook_vel(&mvelx, &mvely);
            }
        }

        if (event.type == SDL_FINGERDOWN || event.type == SDL_FINGERUP) {
            bool down = (event.type == SDL_FINGERDOWN);
            ss_mouse_event mouseEvent = {0};

            mouseEvent.type = down ? MOUSE_LDOWN : MOUSE_LUP;
            mouseEvent.buttons |= down ? (1 << MOUSE_LBUTTON) : 0;

            bool shifted = ((SDL_GetModState() & KMOD_SHIFT) != 0);

            mouseEvent.x = MouseX;
            mouseEvent.y = MouseY;
            mouseEvent.timestamp = mouse_get_time();
            mouseEvent.modifiers = (shifted ? 1 : 0);
            addMouseEvent(&mouseEvent);
        }
    }
}

void pump_events(void) {
    SDL_Event ev;

    VitaPollKeyboard();
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
        case SDL_QUIT:
            // a bit hacky at this place, but this would allow exiting the game via the window's [x] button
            exit(0); // TODO: I guess there is a better way.
            break;

        // The on-screen keyboard's only (VitaPollKeyboard(), EmulateTextInput()): its
        // Enter, and the release of a letter typed as text, below
        case SDL_KEYUP:
        case SDL_KEYDOWN: {
            const SDL_Keycode sym = ev.key.keysym.sym;
            const bool down = ev.key.state == SDL_PRESSED;
            kbs_event keyEvent = {0};

            if (sym == SDLK_RETURN)
                keyEvent.code = 0x24;
            else if (sym >= 32 && sym <= 126 && !down)
                keyEvent.code = Ascii2Code[sym - 32];
            else
                break;
            keyEvent.ascii = sym;
            keyEvent.state = down ? KBS_DOWN : KBS_UP;
            addKBevent(&keyEvent);
        } break;

        case SDL_TEXTINPUT: {
            // the on-screen keyboard's whole text (VitaPollKeyboard), and not one
            // of New Game's letters, which come this way too (EmulateTextInput)
            bool from_keyboard = vita_text_input_active;

            if (vita_text_input_active) {
                // New Game's name is typed a letter a frame (EmulateTextInput);
                // a save slot's, here and now
                text_input_active = per_frame_keydown_emulation;
                strncpy(vita_input_text, ev.text.text, VITA_TEXT_BUFFER_SIZE);
                vita_text_input_active = 0;

                if (per_frame_keydown_emulation) {
                    return;
                }
            }
            uint32_t len = strlen(ev.text.text);

            // for every utf8 char in null-terminated string
            for (uint32_t i = 0; i < len; i++) {
                int ch = ev.text.text[i];

                // ignore if non-printable key
                if (!isprint(ch))
                    continue;

                kbs_event keyEvent = {0};

                keyEvent.modifiers = 0;

                // if uppercase, lower it and set shift modifier
                if (isupper(ch)) {
                    ch = tolower(ch);
                    keyEvent.modifiers |= KB_MOD_SHIFT;
                }

                // get code for this printable ascii key
                int c = Ascii2Code[ch - 32];

                keyEvent.code = c;
                keyEvent.ascii = ch;

                // this is a key down event; key up will be handled in event case above
                keyEvent.state = KBS_DOWN;
                addKBevent(&keyEvent);

                // typed, not held: released at once (New Game's letters have their own
                // release, EmulateTextInput())
                if (from_keyboard) {
                    keyEvent.state = KBS_UP;
                    addKBevent(&keyEvent);
                }
            }
        } break;

        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP: {
            bool down = (ev.button.state == SDL_PRESSED);
            ss_mouse_event mouseEvent = {0};
            mouseEvent.type = 0;

            mouseEvent.buttons = 0;

            switch (ev.button.button) {
            case SDL_BUTTON_LEFT:
                mouseEvent.type = down ? MOUSE_LDOWN : MOUSE_LUP;
                mouseEvent.buttons |= down ? (1 << MOUSE_LBUTTON) : 0;
                break;

            case SDL_BUTTON_RIGHT:
                mouseEvent.type = down ? MOUSE_RDOWN : MOUSE_RUP;
                mouseEvent.buttons |= down ? (1 << MOUSE_RBUTTON) : 0;
                break;

                // case SDL_BUTTON_MIDDLE: // TODO: is this MOUSE_CDOWN/UP ?
                // break;
            }

            if (mouseEvent.type != 0) {
                bool shifted = ((SDL_GetModState() & KMOD_SHIFT) != 0);

                mouseEvent.x = MouseX;
                mouseEvent.y = MouseY;
                mouseEvent.timestamp = mouse_get_time();
                mouseEvent.modifiers = (shifted ? 1 : 0);
                addMouseEvent(&mouseEvent);
            }
        } break;

        case SDL_MOUSEMOTION: {
            // call this first; it sets MouseX and MouseY
            if (SDL_GetRelativeMouseMode() == SDL_TRUE)
                SetMouseXY(MouseX + ev.motion.xrel, MouseY + ev.motion.yrel);
            else
                SetMouseXY(ev.motion.x, ev.motion.y);

            ss_mouse_event mouseEvent = {0};
            mouseEvent.type = MOUSE_MOTION;
            mouseEvent.x = MouseX;
            mouseEvent.y = MouseY;
            mouseEvent.buttons = 0;
            if (ev.motion.state & SDL_BUTTON_LMASK)
                mouseEvent.buttons |= (1 << MOUSE_LBUTTON);
            if (ev.motion.state & SDL_BUTTON_RMASK)
                mouseEvent.buttons |= (1 << MOUSE_RBUTTON);
            mouseEvent.timestamp = mouse_get_time();
            addMouseEvent(&mouseEvent);

            if (TriggerRelMouseMode) {
                TriggerRelMouseMode = FALSE;

                SDL_SetRelativeMouseMode(SDL_TRUE);
                // throw away this first relative mouse reading
                int mvelx, mvely;
                get_mouselook_vel(&mvelx, &mvely);
            }
        } break;

        case SDL_MOUSEWHEEL:
            if (ev.wheel.y != 0) {
                ss_mouse_event mouseEvent = {0};
                mouseEvent.type = ev.wheel.y < 0 ? MOUSE_WHEELDN : MOUSE_WHEELUP;
                mouseEvent.x = MouseX;
                mouseEvent.y = MouseY;
                mouseEvent.buttons = 0;
                mouseEvent.timestamp = mouse_get_time();
                addMouseEvent(&mouseEvent);
            }
            break;

        case SDL_WINDOWEVENT:
            switch (ev.window.event) {
            case SDL_WINDOWEVENT_MOVED:
            case SDL_WINDOWEVENT_RESIZED:
                break;

            case SDL_WINDOWEVENT_FOCUS_GAINED:
                SDL_SetRelativeMouseMode(saved_rel_mouse);
                if (saved_rel_mouse == SDL_TRUE) {
                    // throw away this first relative mouse reading
                    int mvelx, mvely;
                    get_mouselook_vel(&mvelx, &mvely);
                }
                SDL_ShowCursor(SDL_DISABLE);
                break;

            case SDL_WINDOWEVENT_FOCUS_LOST:
                saved_rel_mouse = SDL_GetRelativeMouseMode();
                SDL_SetRelativeMouseMode(SDL_FALSE);
                SDL_ShowCursor(SDL_ENABLE);
                break;
            }
            break;
            case SDL_FINGERDOWN:
            case SDL_FINGERUP:
            case SDL_FINGERMOTION:
                HandleTouchEvent(ev.tfinger);
                break;
            case SDL_CONTROLLERDEVICEREMOVED:
                if (gameController != NULL) {
                    const SDL_GameController* removedController = SDL_GameControllerFromInstanceID(ev.jdevice.which);
                    if (removedController == gameController) {
                        SDL_GameControllerClose(gameController);
                        gameController = NULL;
                    }
                }
                break;
            case SDL_CONTROLLERDEVICEADDED:
                if (gameController == NULL) {
                    gameController = SDL_GameControllerOpen(ev.jdevice.which);
                }
                break;
            case SDL_CONTROLLERAXISMOTION:
                HandleControllerAxisEvent(ev.caxis);
                break;
            case SDL_CONTROLLERBUTTONDOWN:
            case SDL_CONTROLLERBUTTONUP:
                vitapad_button(ev.cbutton.button, ev.cbutton.state == SDL_PRESSED);
                break;
        }
    }
    ProcessControllerAxisMotion();
    vitapad_pump_end();
    CyberRecentreCursor();
    EmulateTextInput();
}

//===============================================================
//
// This section is adapted from:
// kbMac.c - All the keyboard handling routines that are specific to the Macintosh.
//
//===============================================================

//------------------
//  Globals
//------------------
int pKbdStatusFlags;

//---------------------------------------------------------------
//  Startup and keyboard handlers and initialize globals.   Shutdown follows.
//---------------------------------------------------------------
int kb_startup(void *v) {
    pKbdStatusFlags = 0;

    nextKBevent = 0;

    return (0);
}

int kb_shutdown(void) { return (0); }

//---------------------------------------------------------------
//  Get and set the global flags.
//---------------------------------------------------------------
int kb_get_flags() { return (pKbdStatusFlags); }

//---------------------------------------------------------------
//  Get the next available key from the event queue.
//---------------------------------------------------------------
kbs_event kb_next(void) {
    kbs_event retEvent = kb_look_next();
    // kb_look_next() doesn't remove events from the queue, this function does,
    // right here (but only if there actually was an event in the queue, of course):
    if (nextKBevent > 0) {
        --nextKBevent;
        memmove(&kbEvents[0], &kbEvents[1], sizeof(kbs_event) * (kNumKBevents - 1));
    }
    return retEvent;

}

//---------------------------------------------------------------
//  See if there is a key waiting in the queue.
//---------------------------------------------------------------
kbs_event kb_look_next(void) {
    kbs_event retEvent = {0xFF, 0x00};

    int flags = kb_get_flags();
    if (flags & KBF_BLOCK) {
        while (nextKBevent == 0) {
            pump_events();
        }
    }

    if (nextKBevent > 0) {
        retEvent = kbEvents[0];
    }
    return retEvent;

}

//---------------------------------------------------------------
//  Flush keyboard events from the event queue.
//---------------------------------------------------------------
void kb_flush(void) {
    // http://mirror.informatimago.com/next/developer.apple.com/documentation/Carbon/Reference/Event_Manager/event_mgr_ref/function_group_5.html#//apple_ref/c/func/FlushEvents
    // FlushEvents(keyDownMask | autoKeyMask, 0);
    nextKBevent = 0; // this flushes the keyboard events already buffered - TODO is that desirable?
}

//---------------------------------------------------------------
//  Return the state of the indicated key (scan code).
//---------------------------------------------------------------

//---------------------------
//
// MOUSE STUFF
//
//---------------------------

// ---------------------------------------------------------
// mouse_next gets the event in the front event queue,
// and removes the event from the queue.
// res = ptr to event to be filled.
//	---------------------------------------------------------
//  For Mac version: Get event from the normal Mac event queue for mouse events.
//  The events looked for depend on the 'mouseMask' setting.

errtype mouse_next(ss_mouse_event *res) {
    if (nextMouseEvent <= 0)
        return ERR_DUNDERFLOW;

    *res = mouseEvents[0];

    --nextMouseEvent;
    memmove(&mouseEvents[0], &mouseEvents[1], sizeof(ss_mouse_event) * (kNumMouseEvents - 1));

    return OK;
}

errtype mouse_flush(void) {
    // FlushEvents(mouseDown | mouseUp, 0);
    //   Spew(DSRC_MOUSE_Flush,("Entering mouse_flush()\n"));
    // mouseQueueIn = mouseQueueOut = 0;
    nextMouseEvent = 0;
    // TODO: anything else?
    return OK;
}

errtype mouse_get_xy(short *x, short *y) {
    *x = MouseX;
    *y = MouseY;

    return OK;
}

void middleize_mouse(void) {
    int w, h;

    SDL_GetWindowSize(window, &w, &h);
    emulatedPointerPosX = w / 2;
    emulatedPointerPosY = h / 2;

    MouseX = latestMouseEvent.x = w / 2;
    MouseY = latestMouseEvent.y = h / 2;
}

void get_mouselook_vel(int *vx, int *vy) {
    if (SDL_ShowCursor(SDL_QUERY) == SDL_ENABLE)
        *vx = *vy = 0;
    else {
        *vx = relativeRightXAxis;
        *vy = relativeRightYAxis;

        *vx += MouseChaosX;
        MouseChaosX = 0;
        *vy += MouseChaosY;
        MouseChaosY = 0;
    }
}

errtype mouse_put_xy(short x, short y) {
    MouseX = x;
    MouseY = y;

    return OK;
}

void set_mouse_chaos(short dx, short dy) {
    MouseChaosX = dx;
    MouseChaosY = dy;
}

void sdl_mouse_init(void) { nextMouseEvent = 0; }
