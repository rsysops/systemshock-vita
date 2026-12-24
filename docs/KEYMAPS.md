# Keymaps: PS Vita and Vita3K

The Vita build only reads the Vita's controller, touch panels and gyro — it
never reads a host keyboard directly. When running in Vita3K, your keyboard
drives Vita3K's *emulated* Vita pad, which the game then sees exactly as it
would real hardware. The Vita3K keys below are the emulator's defaults; they
can be rebound in Vita3K under **Controls**.

The buttons and the left stick are handled in `src/GameSrc/vitapad.c`: during
play each button does one of the game's actions, called directly, and on the
other screens it is a menu action given to that screen. No button is sent as a
PC key; the last column below shows the original game's key for the same
action. The right stick, the touch panels, the gyro and the on-screen keyboard
are in `src/Libraries/INPUT/Source/sdl_events.c`.

## Gameplay

| Action | Vita input | Vita3K default key | The original's key / mouse |
|---|---|---|---|
| Move forward / back | Left stick up / down | `W` / `S` | `w` / `s` |
| Run (forward only) | Left stick fully up | `W` | `W` (shift+w) |
| Strafe left / right | Left stick left / right | `A` / `D` | `a` / `d` |
| Aim / move cursor | Right stick | `I` / `J` / `K` / `L` | Mouse motion |
| Jump | × | `X` | `Space` |
| Cycle stance Stand → Crouch → Prone | ○ | `C` | `t` / `g` / `b` |
| Quick use / item pickup | □ | `Z` | Shift + LMB |
| Next weapon | △ | `V` | `Tab` |
| Grab / arm selected grenade | D-pad ↑ | `↑` | `u` |
| Toggle free look / cursor mode | D-pad ↓ | `↓` | `f` |
| Lean left / right | D-pad ← / → | `←` / `→` | `q` / `e` |
| Use | L | `Q` | LMB |
| Attack | R | `E` | RMB |
| Menu | START | `Enter` | `Esc` |
| Use selected drug | SELECT | `Right Shift` | `o` |
| Cursor + click | Front touch | Mouse click / drag (default touch mode) | Mouse motion + LMB |
| Previous / next page on left or right MFD | Rear touch: swipe up / down on the left or right half | Press `T` to switch to rear touch, then drag vertically | — |
| Aiming (on by default) | Gyro | Not available from the keyboard (needs a host controller with motion sensors) | Mouse-look delta |

Gyro aiming, analog/gyro look speed and the cursor in menus can be changed on
the **Input** page of the game menu. Inverting the vertical look (Mouselook) is
not in the menu: set `invert-mousey = yes` in the prefs file.

Tuning values:

- Left stick (`vitapad.c`), analog: no walking up to `MOVE_DEADZONE = 7000`,
  full speed from `MOVE_FULL = 31000` (of 32767); as the D-pad in menus, past
  `MENU_STICK_DEADZONE = 15000`.
- Right stick deadzone (`sdl_events.c`): `CONTROLLER_R_DEADZONE = 4000`.
- Rear touch swipe must cover more than `MFD_SWIPE_SIZE = 0.3` of the panel
  height.

## Cyberspace

Cyberspace has its own set of bindings (`cyber_binds[]` in
`src/GameSrc/vitapad.c`): each button does one of the game's actions, called
directly, not through a PC key. The sticks fly, analog: the further a stick is
pushed, the faster. They drive the game's joystick control bank (`fly()`, same
file). The cursor stays at the centre of the
view, where R fires and L and □ act: the right stick doesn't move it. A touch
does, while the finger is down and a little after: it goes back to the
centre once the game's double-click wait after the release is over (0.2 s
or so at the Input page's default Double-click, up to about 0.6 s at its
right end), so a double tap on the software list (Decoy, Recall, Turbo...),
an MFD or an object works. In the original the mouse is the cursor, and
nothing moves it back.

| Action | Vita input | Vita3K default key | Does |
|---|---|---|---|
| Fly forward (analog) | Left stick up or down | `W` / `S` | Joystick bank: thrust, up to the keys' |
| Fly forward (full) | D-pad ↑ or ↓ | `↑` / `↓` | Joystick bank: thrust, the keys' |
| Roll left / right (analog) | Left stick left / right | `A` / `D` | Joystick bank: roll |
| Roll left / right | D-pad ← / → | `←` / `→` | Joystick bank: roll, the keys' |
| Turn and pitch (analog) | Right stick: up looks up | `I` / `J` / `K` / `L` | Joystick bank: turn, climb / dive |
| Turn and pitch | Gyro | — | as free look did |
| Look at what's at the centre (its name) / use it (double tap) / fly forward (held) | L | `Q` | A left click at the cursor |
| Use what's at the centre, at once | □ | `Z` | The view's use (`view3d_pad_use()`) |
| Fire at the centre, one shot a press (the game's rule there) | R | `E` | The view's fire (`view3d_pad_fire()`) |
| Next combat software (pulser, drill...) | △ | `V` | `cycle_weapons_func()` |
| Menu | START | `Enter` | `wrapper_options_func()` |
| Steer towards the finger while held; tap or double-tap the software list (Decoy, Recall, Turbo...) and the MFDs | Front touch | Mouse drag | Mouse motion + LMB; the cursor back at the centre after the double-click wait |

- The game has no flying backward (no cyberspace move for it, and every
  thrust it sets is forward), so the left stick and the D-pad fly forward
  both ways: the D-pad does what the left stick does. With a button and a
  stick on the same control, the stronger wins.
- Using: only info nodes are used by clicking; anything else gets the
  game's message to fly into it (`use_object_in_3d()`, `input.c`).
- ×, ○ and SELECT do nothing: jumping, the body's posture (which the next
  thrust sets back to standing, `physics_run()`) and its drugs mean nothing to
  flying. An action of the body bound to a button in cyberspace does nothing
  there (the `sets` of `actions[]`, `vitapad.c`), and the other way round.
- Turbo, Fake ID, Decoy and Recall are actions a button can do, but none has
  one by default: a double tap in the software list uses them.
- The rear touch and the inventory keep their on-foot meaning.
- Free look isn't needed: the right stick always steers. Free look on when
  going in is on again when coming out (not after a load).
- The right stick at full turns as fast as the PC keys; the **Input** page's
  Look Speed scales it on the same curve as on foot, (5 + speed) / 15: 10,
  the default, is the keys' speed at full push, 0 a third of it. Above 10
  only a partial push turns faster: the turn is capped at the keys' speed,
  the game's own most.
- `invert-mousey = yes` flips the right stick's pitch, and the gyro's.
- Roll and pitch don't depend on how the body stood at the terminal: the
  original divided them by its height then (up to 4 times slower prone), as
  the body's height filter isn't updated in cyberspace; `physics_run()`
  takes the standing value there.
- Deadzones: thrust `CYBER_THRUST_DEADZONE = 6000`, roll
  `CYBER_ROLL_DEADZONE = 12000` (so pushing up doesn't roll as well), the
  right stick `CYBER_TURN_DEADZONE = 4000` (`vitapad.c`).
- A button held from the station into cyberspace, or back, does nothing more
  until it's pressed again. One pressed during the loading acts as in the place
  arrived at.

## Unused inputs

These Vita3K bindings exist but do nothing in this port:

- `U` / `O` / `F` / `H` — L2 / R2 / L3 / R3 (not present on Vita hardware).
- `P` — PS button (handled by the system/emulator, not the game).
- `F11` — Vita3K fullscreen toggle (emulator only).

## Actions not reachable with the Vita controls

During gameplay the Vita input code only emits plain keys — never Shift, Ctrl
or Alt — and only these: `w` `W` `s` `a` `d` `Space` `t` `g` `b` `Tab` `Esc`
`o` `u` `f` `q` `e`, plus LMB, RMB, Shift+LMB and mouse motion (in
cyberspace the sticks fly without keys: see [Cyberspace](#cyberspace)). (In menus the
same buttons send navigation keys instead: see [Menus](#menus).) Any game action bound
to another key or to a modifier combination therefore has no button. This
applies to Vita3K too, since keyboard presses there become Vita buttons.

Default bindings come from `HotKeyLookup[]` and `MoveKeybindsDefault[]` in
`src/MacSrc/Prefs.c`.

| Action | PC key | On-screen alternative on Vita |
|---|---|---|
| Show help overlay | `Alt+O` | Options menu (START) → △ (also shown automatically at new game start, if on-line help is on) |
| Toggle on-line help | `Ctrl+H` | Options menu (START) → on-line help setting |
| Save / load game | `Ctrl+S` / `Ctrl+L` | Options menu (START) |
| Quit | `Ctrl+Q` | Options menu (START) |
| Toggle music | `Ctrl+M` | Options menu (START) → □ |
| Detail level | None | None: `detail` in `prefs.txt`, 0 (lowest) to 3 (highest, the default) |
| Pause | `P` | None (the options menu pauses the game while open) |
| Previous weapon | `Shift+Tab` | Tap the weapon in the inventory |
| Reload weapon (normal / swap ammo) | `Alt+Backspace` / `Ctrl+Backspace` | Tap the ammo buttons on the weapon MFD |
| Select grenade / select drug | `Ctrl+'` / `Ctrl+;` | Tap it in the inventory |
| Full / normal / map view | `Ctrl+F` / `Ctrl+D` / `Ctrl+A` | — |
| Clear fullscreen overlays | `Backspace` | — |
| Cycle HUD colour | `Alt+H` | — |
| Cancel audiolog | `Ctrl+.` | — |
| Hardware: bio scan, fullscreen, 360 view, lantern, shield, infrared, nav unit, data reader, booster, jumpjets | `1`–`9`, `0` (in that order) | Tap the side icon |
| MFD buttons | `F1`–`F10` | Tap the MFD button |
| Keypad digits | `0`–`9` | Tap the on-screen keypad |
| Lean up | `X` | — |
| Look up / down | `R` / `V` | Right stick / gyro |
| Turn / fast turn | `Z` / `C`, `←` / `→` (+ Shift) | Right stick / gyro |
| Cyberspace dive | `X` | Right stick down (see [Cyberspace](#cyberspace)) |
| Cheats: give all / physics / level up / level down | `Ctrl+2` … `Ctrl+5` | — |

### Rebinding via keybinds.txt

Hotkeys can be rebound in `ux0:data/systemshock/keybinds.txt`, which is
created with the defaults on first launch. An unreachable action can be moved
onto one of the plain keys above, but every one of them is already used, so
another action has to give up its key. Any action missing from the file gets
its default key back, so swap keys rather than deleting lines. For example, to
put the help overlay on SELECT during gameplay (it is already on △ in the
options menu):

```
bind  o                       "showhelp"
bind  alt+semicolon           "use_drug"
```

"Use selected drug" is then no longer reachable from the pad. Keeping both
needs a code change (`foot_binds[]` in `src/GameSrc/vitapad.c`).

## Menus

The main menu and the in-game options menu are navigated with a focus
highlight instead of the cursor. A button pressed there is a menu action
(`menu_binds[]` in `vitapad.c`), given to `intro_menu_action()` (`setup.c`) or
`opanel_menu_action()` (`wrapper.c`). Only the on-screen keyboard's text still
arrives as keys.

| Action | Vita input | Vita3K default key | Main menu | In-game options menu |
|---|---|---|---|---|
| Move the focus | D-pad / left stick (holding repeats) | `↑` `↓` `←` `→` / `W` `A` `S` `D` | yes | yes |
| Select / toggle an option / grab a bar | × | `X` | yes | yes |
| Back one screen | ○ | `C` | yes | yes |
| Previous / next page | L / R | `Q` / `E` | — | yes |
| Close the whole menu | START | `Enter` | — | yes |
| Start the game (New Game) | START | `Enter` | yes | — |
| Show the help / controls screen | △ | `V` | — | yes |
| Toggle music | □ | `Z` | — | yes |
| Show / hide the focused setting's description | SELECT | `Right Shift` | — | yes |
| Retype the character name (New Game) | × on the Name row | `X` | yes | — |
| Move the cursor (only with **Input → Menu Curs.** enabled) | Right stick | `I` `J` `K` `L` | yes | yes |

- **Cursor**: hidden by default in menus (main menu, in-game options menu, help
  screen), and the right stick doesn't move it there, so it can't move the
  focus. Touch still focuses and selects the entry under the finger. In game
  the cursor is unaffected. **Input → Menu Curs. → Enabled** shows it in
  menus again (`vita-cursor` in the prefs file; see `VitaMenuCursorHidden()` in
  `sdl_events.c`).
- **Focus follows the cursor** (cursor enabled): moving the cursor (right stick
  or touch) over an entry focuses it, and × then selects it.
- **Focus** (in-game menu): the focused control is drawn in a lighter green.
- **Bars** (gamma, volumes, look speeds, double-click): × grabs the focused bar (it turns
  yellow-green), Left/Right move it, and × or ○ release it. Changes apply live.
- **Pages** (L / R): Save, Load, Audio, Input, Options (and, in the profile
  build, Profiler: docs/PROFILING.md), wrapping. Save is
  skipped when saving isn't possible. A confirmation counts as the page that
  asked (loading a slot → Load). L / R do nothing on the main list.
- **Confirmations** (Quit, loading a save, saving with a damaged object
  system): No is on top and has the focus, Yes below it. No and ○ go back to
  the screen that asked.
- **Save slots**: × on a slot opens the on-screen keyboard on a name for the
  save, `Save N (floor)` (or the slot's own name, with **Options → Save
  Templ.** Off); its Enter saves under what it shows, 1 to 31 characters.
  Only that Enter saves: ○ closes the keyboard without saving, and × on the
  slot opens it again. Closing it with ○ leaves the slot as it was, name
  included. A slot isn't saved without a name (empty, or only spaces): the
  keyboard opens again.
- **New Game screen**: Up/Down cycle Name → the four difficulty categories →
  Start; Left/Right change the focused category's level; × on Start launches,
  and so does START from anywhere on the screen. START does nothing on the
  other main menu screens.
- □, △ and SELECT do nothing in the main menu. In the in-game menu, a "△ Help
  □ Music (SELECT) Info" hint is shown at the top left of the view.
- **Descriptions** (in-game menu): SELECT shows a short description of the
  focused setting on the Audio, Input and Options pages (and the profile
  build's Profiler page), in a box under the
  hint; it follows the focus, and SELECT again hides it. Where there is nothing
  to describe (the main list, Save, Load), no box is shown. Closing the menu
  turns descriptions off.
- **Help / controls screen**: ×, ○ or △ close it. This also applies to the one
  shown automatically at new game start. It works in fullscreen mode too (drawn
  over the view), but isn't available in cyberspace. Its keyboard and mouse
  boxes are reworded for the Vita (touch, pad buttons, rear touch), in English,
  French and German, and all its labels are redrawn with the game font for the
  current resolution, so they're sharp in hi-res modes.
- In the in-game menu, ○ goes back one screen (e.g. Audio → main list,
  focusing the entry you came from) and closes the menu from the main list;
  START closes the whole menu from any screen.
- The on-screen keyboard also opens automatically when entering the New Game
  screen, and when tapping the name field or a save slot.

## Full map, cutscenes and waits

The full map (the map MFD's FULL button; `amap_menu_action()` and
`amap_scroll()` in `src/GameSrc/amaploop.c`):

| Action | Vita input |
|---|---|
| Scroll | Left stick (analog) / D-pad |
| Move the cursor | Right stick |
| Click at the cursor (buttons, notes) | × / L, or tap it |
| Zoom out / in | □ / △ |
| Leave | ○ / START, or DONE |

- **Notes**: a click on an empty spot of the map puts a note there and opens
  the on-screen keyboard. Its Enter keeps the note, up to 31 characters; ○
  drops it. A click on a note shows it, and one on the message line then opens
  the keyboard on its text: Enter keeps the change (an empty text deletes the
  note), ○ leaves it as it was.
- **Cutscenes**: × or START skips.
- **Logos and video mails**: any button goes on.
- **Credits**: START, ○ or × end a pause; START and ○ leave on a whole page.
- **E-mails**: with the cursor on the text, × turns the page (and jumps), as L
  or a tap there does.

## Keyboard trap in Vita3K

Pressing a letter in Vita3K sends the *Vita input* bound to that key, not the
letter itself. For example, Vita3K `Q` is L1 → **Use**, not lean left, and
Vita3K `F` is L3 → nothing, not free-look toggle. Use the Vita3K column above,
not the PC Shockolate hotkeys.
