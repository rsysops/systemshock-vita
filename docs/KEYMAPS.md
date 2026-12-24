# Keymaps: PS Vita and Vita3K

The Vita build only reads the Vita's controller, touch panels and gyro — it
never reads a host keyboard directly. When running in Vita3K, your keyboard
drives Vita3K's *emulated* Vita pad, which the game then sees exactly as it
would real hardware. The Vita3K keys below are the emulator's defaults; they
can be rebound in Vita3K under **Controls**.

The buttons and the left stick are handled in `src/GameSrc/vitapad.c`: during
play each button does one of the game's actions, called directly, and on the
other screens it is a menu action given to that screen. No button is sent as a
PC key, and the game has no PC keys any more; the last column below shows the
original game's key for the same action. What the buttons do while playing can
be changed: see [Changing the controls](#changing-the-controls). The right
stick, the touch panels, the gyro and the on-screen keyboard are in
`src/Libraries/INPUT/Source/sdl_events.c`.

## Gameplay

The default layout, on foot:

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
| Use selected drug | SELECT, tapped (let go within 0.5 s) | `Right Shift` | `o` |
| The second actions | SELECT, held: [below](#the-modifier-select) | `Right Shift` | — |
| Cursor + click | Front touch | Mouse click / drag (default touch mode) | Mouse motion + LMB |
| Previous / next page on left or right MFD | Rear touch: swipe up / down on the left or right half | Press `T` to switch to rear touch, then drag vertically | — |
| Aiming (on by default) | Gyro | Not available from the keyboard (needs a host controller with motion sensors) | Mouse-look delta |

### The modifier (SELECT)

While SELECT is held, the other buttons have a second action:

| Button | On foot | In cyberspace |
|---|---|---|
| △ | Infrared | Turbo |
| □ | Reload | Decoy |
| ○ | Bio scan | Recall |
| × | Jump jets | Fake ID |
| L | Previous weapon | — |
| R | Booster | — |
| D-pad ↑ | Lantern | — |
| D-pad ↓ | Full screen | — |
| D-pad ← | Shield | — |
| D-pad → | 360 view | — |
| START | Full map | — |

- Hardware the player doesn't have does nothing, nor does the map without the
  navigation unit. The hardware is turned on and off, as its side icon does.
- SELECT pressed alone does its own action (on foot, the selected drug) when it
  is let go, if that is within `MODIFIER_TAP_MS = 500` ms and no other button
  was pressed. In cyberspace it has none.
- A button keeps the action it was pressed for until it's let go, whether
  SELECT still is held or not.
- In menus, on the full map and in cutscenes there are no second actions.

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

Cyberspace has its own set of bindings, which can be
[changed](#changing-the-controls) too. The sticks fly, analog: the further a
stick is pushed, the faster. They drive the game's joystick control bank
(`fly()`, `vitapad.c`).

The cursor stays at the centre of the view, where R fires and L and □ act: the
right stick doesn't move it. A touch does, while the finger is down and a little
after: it goes back to the centre once the game's double-click wait after the
release is over (0.2 s or so at the Input page's default Double-click, up to
about 0.6 s at its right end), so a double tap on the software list (Decoy,
Recall, Turbo...), an MFD or an object works. In the original the mouse is the
cursor, and nothing moves it back.

The default layout, in cyberspace:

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
| Turbo / Decoy / Recall / Fake ID | SELECT held + △ / □ / ○ / × | `Right Shift` + `V` / `Z` / `C` / `X` | As a double tap on it in the software list (`use_ware()`) |
| Menu | START | `Enter` | `wrapper_options_func()` |
| Steer towards the finger while held; tap or double-tap the software list (Decoy, Recall, Turbo...) and the MFDs | Front touch | Mouse drag | Mouse motion + LMB; the cursor back at the centre after the double-click wait |

- The game has no flying backward (no cyberspace move for it, and every
  thrust it sets is forward), so the left stick and the D-pad fly forward
  both ways: the D-pad does what the left stick does. With a button and a
  stick on the same control, the stronger wins.
- Using: only info nodes are used by clicking; anything else gets the
  game's message to fly into it (`use_object_in_3d()`, `input.c`).
- ×, ○ and SELECT do nothing alone: jumping, the body's posture (which the next
  thrust sets back to standing, `physics_run()`) and its drugs mean nothing to
  flying. An action of the body bound to a button in cyberspace does nothing
  there (the `sets` of `actions[]`, `vitapad.c`), and the other way round.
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

## Changing the controls

What each button and stick does while playing can be changed, on foot and in
cyberspace apart. The buttons of the menus and of the full map, the touch panels and
the gyro stay as they are.

### In the game: the editor

START, **Input**, **Controls** (`vitapad_edit.c`). It shows what each button does,
alone and with the modifier held, on foot or in cyberspace (L / R).

- × on a button opens the list of the actions, with the button each one is on.
  The button that did the action chosen takes the one this button had: they swap.
  An action no button did replaces the old one, which is then on no button.
- □ leaves the button with nothing to do. × on the sticks' line swaps them, on
  the modifier's takes the next button (the last choice is none), and on "Reset
  to defaults" twice puts everything back, on foot and in cyberspace.
- When the modifier changes, the second action of the new one goes to the old one.
- A change that would leave no button for the menu is refused.
- ○ goes back to the Input page and START leaves the menu. The changes are in use
  at once, and written to the file when the editor closes.

### The file: controls.txt

`ux0:data/systemshock/controls.txt` holds all of it. The game writes it with the
defaults when it isn't there, and reads it when it starts (`vitapad_load_binds()`,
`vitapad.c`); its first lines explain it and name every action. For example:

```
modifier = select
foot left_stick = move
foot right_stick = look
foot cross = jump
foot modifier+square = reload
cyber modifier+triangle = turbo
```

- `foot` is the station, `cyber` cyberspace. The buttons are `cross` `circle`
  `square` `triangle` `l` `r` `start` `select` `up` `down` `left` `right`, and
  `none` is no action. Case and spaces don't matter; `#` starts a comment.
- `modifier` is the button held for the second actions, `modifier+` before a
  button. With `modifier = none` there are none, and SELECT acts when pressed.
- A stick moves (`move`: walking, flying) or looks (`look`: the cursor, free
  look, steering). The two can be swapped, in each set; in menus and on the
  full map they stay as they are.
- A line missing or wrong leaves that button at its default. So does an action
  of the other set (`jump` in cyberspace).
- If no button opens the menu (`options`), START does.
- The file is written when it's missing (delete it to get the defaults back), and
  by the editor when something was changed there: comments added by hand are lost
  then.

### The actions

As the file names them (`actions[]`, `vitapad.c`), with the original's keys:

| Actions | Do | Where | The original's key |
|---|---|---|---|
| `jump` | Jump, while held (and the next page of the e-mail under the cursor) | foot | `Space` |
| `lean_left` `lean_right` | Lean, while held | foot | `q` / `e` |
| `look_up` `look_down` `turn_left` `turn_right` | Look and turn, while held | foot | `r` / `v`, `z` / `c` |
| `thrust` `roll_left` `roll_right` `fly_up` `fly_down` `fly_left` `fly_right` | Fly, while held | cyber | — |
| `fire` | Attack at the cursor; off the view, a right click | both | RMB |
| `click` | A left click at the cursor, anywhere | both | LMB |
| `use` | Use what's at the cursor; off the view, a click | both | Double click |
| `quick_use` | Use or pick up at once; off the view, a shift click | both | Shift + LMB |
| `look_at` | Name what's at the cursor | both | LMB |
| `stance_cycle` `stand` `crouch` `prone` | The stance | foot | `t` / `g` / `b` |
| `next_weapon` `previous_weapon` | The weapon (in cyberspace, the combat software) | both | `Tab` / `Shift+Tab` |
| `reload` `swap_ammo` | Reload, with the same ammunition or another | foot | `Alt+Backspace` / `Ctrl+Backspace` |
| `arm_grenade` `select_grenade` | Take the selected grenade in hand; select the next | foot | `u`, `Ctrl+'` |
| `use_drug` `select_drug` | Use the selected drug; select the next | foot | `o`, `Ctrl+;` |
| `free_look` | Free look or the cursor | foot | `f` |
| `options` `save_screen` `load_screen` | The in-game menu, or its Save or Load page | both | `Esc`, `Ctrl+S` / `Ctrl+L` |
| `full_view` `normal_view` | Full screen, or with the panels | both | `Ctrl+F` / `Ctrl+D` |
| `map_view` | The full map | foot | `Ctrl+A` |
| `clear_fullscreen` | Clear what is over the full screen view | both | `Backspace` |
| `help_overlay` | The help screen | foot | `Alt+O` |
| `object_help` | On-line help on or off | foot | `Ctrl+H` |
| `hud_color` | The next HUD colour | both | `Alt+H` |
| `music` | Music on or off | both | `Ctrl+M` |
| `cancel_audiolog` | Stop the audio log | both | `Ctrl+.` |
| `bioscan` `view_360` `lantern` `shield` `infrared` `nav_unit` `data_reader` `booster` `jumpjets` | The hardware, on or off | foot | `1`, `3` to `9`, `0` |
| `fullscreen_hardware` | The full screen hardware | both | `2` |
| `turbo` `fake_id` `decoy` `recall` | The one-shot software | cyber | — |
| `mfd_left_1` to `mfd_left_5`, `mfd_right_1` to `mfd_right_5` | The MFDs' buttons | foot | `F1` to `F10` |

The original's other keys have no action: pause (the menu pauses the game),
quit (in the menu), the keypad's digits (tap them) and the cheats. `keybinds.txt`,
the PC keys' file of earlier versions, isn't read any more and can be deleted.
The detail level is `detail` in `prefs.txt`, 0 (lowest) to 3 (highest, the
default).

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
