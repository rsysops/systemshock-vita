# Testing the game on the Vita

What to check in the game, on a real Vita, to see that the changes of this
fork work and keep working: the Vita's controls and menus, saving, logs and
music, the GPU renderer and its three-core fallback, the smoothness work,
the smooth shadows and the profile build. These are not code tests. Each
one is played: by Claude with `vitactl` (buttons, touch, shots, recordings,
the files the game writes), or by anyone by hand.

The PC tests in `tests/` check the code that can run on a PC; they are
listed in [Not covered here](#not-covered-here) and not repeated.

## Contents

- [Last passes](#last-passes)
- [How to use it](#how-to-use-it)
- [Run it with the script](#run-it-with-the-script)
- [Before you start](#before-you-start)
- [The test saves](#the-test-saves)
- [Quick pass](#quick-pass)
- [U: start-up](#u-start-up)
- [I: input](#i-input)
- [N: main menu and New Game](#n-main-menu-and-new-game)
- [O: the in-game menu](#o-the-in-game-menu)
- [S: saving and loading](#s-saving-and-loading)
- [A: logs, music and sound](#a-logs-music-and-sound)
- [R: drawing](#r-drawing)
- [P: speed and smoothness](#p-speed-and-smoothness)
- [F: fixed bugs](#f-fixed-bugs)
- [Normal, not failures](#normal-not-failures)
- [Which tests for which change](#which-tests-for-which-change)
- [Not covered here](#not-covered-here)

## Last passes

The last run each test passed in, filled in after each run (see
[How to use it](#how-to-use-it)). "—": no pass recorded yet.

| test | last pass | commit | build |
|---|---|---|---|
| Quick pass | 2026-12-06 | 779cdc28 | profile |
| U1 | 2026-12-22 | 82080f74 | profile |
| U2 | 2026-12-05 | b253b569 | game |
| U3 | 2026-12-06, 2026-12-05 | 779cdc28, b253b569 | profile, game |
| U4 | 2026-12-06 | 779cdc28 | profile |
| U5 | 2026-12-05 | b253b569 | game |
| U6 | 2026-12-05 | d19a1e84 | profile |
| I1 | 2026-12-05 | d19a1e84 | profile |
| I2 | 2026-12-05 | d19a1e84 | profile |
| I3 | 2026-12-05 | d19a1e84 | profile |
| I4 | 2026-12-06 | 779cdc28 | profile |
| I5 | 2026-12-05 | d19a1e84 | profile |
| N1 | 2026-12-22 | 6a297705 | profile |
| N2 | 2026-12-22 | 6a297705 | profile |
| N3 | 2026-12-22 | 6a297705 | profile |
| N4 | 2026-12-22 | 6a297705 | profile |
| N5 | 2026-12-22 | 6a297705 | profile |
| N6 | 2026-12-22 | 6a297705 | profile |
| N7 | 2026-12-22 | 6a297705 | profile |
| O1 | 2026-12-22 | f9b10d7d | profile |
| O2 | 2026-12-06 | 779cdc28 | profile |
| O3 | 2026-12-22 | f9b10d7d | profile |
| O4 | 2026-12-06 | 779cdc28 | profile |
| O5 | 2026-12-06 | 779cdc28 | profile |
| O6 | 2026-12-06 | 779cdc28 | profile |
| O7 | 2026-12-06 | 779cdc28 | profile |
| O8 | 2026-12-22 | 6a297705 | profile |
| O9 | 2026-12-22 | 6a297705 | profile |
| O10 | 2026-12-06 | 779cdc28 | profile |
| O11 | 2026-12-05 | d19a1e84 | profile |
| O13 | 2026-12-22 | f9b10d7d | profile |
| S1 | 2026-12-06 | 779cdc28 | profile |
| S2 | 2026-12-06 | 779cdc28 | profile |
| S3 | 2026-12-06 | 779cdc28 | profile |
| S4 | 2026-12-05 | d19a1e84 | profile |
| S5 | 2026-12-06 | 779cdc28 | profile |
| S6 | 2026-12-06 | a86de52f | profile |
| S7 | 2026-12-05 | b253b569 | game |
| S8 | 2026-12-06 | 779cdc28 | profile |
| A1 | 2026-12-06 | 779cdc28 | profile |
| A2 | 2026-12-05 | d19a1e84 | profile |
| A3 | 2026-12-05 | d19a1e84 | profile |
| A4 | 2026-12-06 | a86de52f | profile |
| A5 | 2026-12-05 | d19a1e84 | profile |
| R1 | 2026-12-06 | 779cdc28 | profile |
| R2 | 2026-12-06 | 779cdc28 | profile |
| R3 | 2026-12-05 | d19a1e84 | profile |
| R4 | 2026-12-06 | a86de52f | profile |
| R5 | 2026-12-23 | 681a100b | profile |
| R6 | 2026-12-06 | a86de52f | profile |
| R7 | 2026-12-06 | 779cdc28 | profile |
| R8 | 2026-12-05 | d19a1e84 | profile |
| P1 | 2026-12-06 | 779cdc28 | profile |
| P2 | 2026-12-06 | a86de52f | profile |
| P3 | 2026-12-06 | a86de52f | profile |
| P4 | 2026-12-06 | a86de52f | profile |
| P5 | 2026-12-06 | a86de52f | profile |
| P6 | 2026-12-06 | a86de52f | profile |
| P7 | 2026-12-06 | a86de52f | profile |
| F1 | 2026-12-05 | d19a1e84 | profile |
| F2 | 2026-12-06 | 779cdc28 | profile |

## How to use it

- Each test has an ID (`S3`), a tag, the commits it covers, then **Do**
  (what to do), **Pass** (what must be seen) and **Record** (what goes in
  the report).
- The tags:
  - **auto**: `vitactl` alone can run it and read the result;
  - **semi**: it needs the user's eyes, ears or hands for part of it;
  - **by hand**: it changes files on the Vita (renames, files put there),
    so each change is asked for first and undone after.
- After a change, run the [quick pass](#quick-pass), then the tests that
  [the changed code](#which-tests-for-which-change) calls for. Before a
  merge into `dev` or `master`, run the whole catalogue.
- A failed test is recorded and the run goes on with the next one. A crash,
  a freeze or an error dialog stops the run: take a shot, say what was
  being done, and show the user.
- After a run, each test that passed gets the run's date, the short
  commit the main menu showed and the build (game or profile) in
  [Last passes](#last-passes). A failed or skipped test keeps its old row,
  and a `-dirty` build doesn't count. The Quick pass row changes only when
  all nine of its steps pass in one run, on the same build.
- Claude runs it through the `vita-testing` skill: the project's facts
  (vitactl's path, the folders, what is never touched) are in
  `.claude/vita-testing.md`.

## Run it with the script

`tests/vita/run-auto.py` plays most of the (auto) tests by itself, without
Claude, and writes a report:

```bash
tests/vita/run-auto.py --for-change # the tests the change calls for
tests/vita/run-auto.py              # all it knows, about an hour
tests/vita/run-auto.py --quick      # the quick pass, about 20 minutes
tests/vita/run-auto.py --pick       # tick the tests in a list first
tests/vita/run-auto.py --only O1,S1-S3,F     # these, the F ones all
tests/vita/run-auto.py --list       # which tests it has, and their time
```

It needs Python 3 with Pillow, ffmpeg, and vitactl, found through the
`VITACTL` environment variable or `.claude/vita-testing.md`. On the Vita: the
cable in, the VitaSync plugin running, no other game open, and System Shock
Profile on one of the home screen's first three pages, not in a folder. It
tests the profile build installed; `--install` first builds one and asks
before copying it over.

**After a change**, `--for-change` reads which files git says changed (not
committed yet, or else in the last commit; with `--for-change dev`, since the
branch left `dev`) and runs the tests of their rows in
[Which tests for which change](#which-tests-for-which-change), the quick pass
for a file in none of them. It says which tests of those rows it can't run.
With `--list`, it only lists them. The build installed must hold the change.

**The timed tests are shorter** than written below, unless `--long` is given:
20 s of measuring instead of a minute (P1, P2, A5), half the time (R7), 45 and
20 s (U4), three rounds instead of ten (F2). Use `--long` before a merge, or
when a figure looks odd.

**The report** is `report.html` (and `report.md`) in
`/tmp/systemshock-tests-DATE-TIME/`, or in `--dest DIR`, next to every shot
and recording. A test's result is one of:

- **pass**, **FAIL**: judged by the script, from the log, the files and what
  it reads on the screen;
- **look**: for you to judge. A picture has no approved one yet or isn't the
  same any more, the picture is never twice the same, there is a sound to
  listen to, or a speed is under the expected one;
- **skipped**: its test save isn't in its slot, or the game build isn't
  installed.

The rows for [Last passes](#last-passes) are at the end, when the build's
commit is known and clean. A test on "look" that you judge good gets its row
by hand.

**The approved pictures.** Look at the pictures in `report.html`, then
`tests/vita/run-auto.py --approve DIR` (with `--only O1,O6` for some tests)
makes them the ones the next runs are compared with. They are kept in
`tests/vita/refs/`, which git ignores, as no capture is committed here. After a
wanted change of the look, approve the new ones the same way. Of the menu's
hint and descriptions, the help screen, a target's name and the controls editor,
only the text is compared, by its colour, not the view behind it.

**What it changes on the Vita.** It saves to slot 8 only, and stops if a save
in slots 1 to 7 changes. Settings are changed through the menu and put back.
Anything else is asked first: copying the test saves in, putting yours or
`prefs.txt` back. `prefs.txt`, `controls.txt` and every save are copied to
`DIR/before/` at the start. It deletes nothing, so `profile.txt` goes on
growing.

**The buttons.** The tests press them as in `tests/vita/controls.txt`. If the
Vita's `controls.txt` is another one, the script asks once to use its own for the
run, and puts yours back at the end; without a yes it stops there. A new default
layout doesn't change the tests' one.

The code is in `run-auto.py` (the tests, the report) and `drive.py` (vitactl,
the log, what a shot shows, the menus). Two things the tests rely on, found
while writing them: a press right after a stick lets go is lost (200 ms are
enough), and a double tap needs about 100 ms between its two taps.

## Before you start

- **Which build.** The profile build (System Shock Profile, `SHOK00002`,
  `./build.sh profile`) is the game plus the profiler: every test runs on
  it, and the ones that read `profile.txt` need it. Its overlay (six lines
  of figures) is in every shot; that's normal. U2 and part of U3 need the
  game's own build (System Shock, `SHOK00001`, `./build.sh`).
- **The setup.**

  ```bash
  VITACTL=...                         # from .claude/vita-testing.md
  DEST=/tmp/systemshock-$(date +%Y%m%d-%H%M); mkdir -p "$DEST"
  $VITACTL watch start                # add --audio for the A tests
  ```

  Every shot goes to `$DEST`, numbered: `$VITACTL shot "$DEST/01-<what>.png"`.
  Look at each one before the next input.
- **Which commit.** The main menu's bottom-right corner shows
  `v00.82 (<commit>)`, `-dirty` after it for a build with uncommitted
  changes. It must match `git rev-parse --short HEAD` of the build that
  was installed.
- **The settings.** Pull `prefs.txt` first and keep it:
  `$VITACTL pull ux0:data/systemshock/prefs.txt "$DEST/prefs-before.txt"`.
  A test that changes a setting puts it back through the menu. At the end,
  pull it again and compare; a difference is put back through the menu,
  or the backup is pushed back with the user's OK.
- **The log.** For the tests that read `profile.txt`, delete it and the
  `gpudumps` folder first (the log is appended to, never cleared), with
  the user's OK for each delete. Note the overlay's `check=` number when
  moving from one test to the next: it is in every line and marks the
  place in the log ([PROFILING.md](PROFILING.md), "Quick start").
- **The Profiler page** (the in-game menu's main list, its third row): set
  Profile to **Timings** for the P tests, and to **Checks** for the R tests.
  Variants stays on **1 only** unless a test says otherwise.
- **Moving.** Menus are moved with the D-pad (× select, ○ back, L / R
  change page, START close), which is steadier than touch for automation.
  In the game:
  - the left stick walks and strafes; the right stick moves the cursor,
    and turns the view once D-pad ↓ has switched to free look (↓ again
    switches back);
  - □ picks up the item under the cursor, if it is in reach;
  - the full screen view: touch the icon at the top of the left column
    (about 38,145), and again to go back;
  - START skips the credits (× and ○ don't); × skips the intro.
- **Quitting.** `$VITACTL kill`, from inside the game: it presses PS, then
  peels the game's LiveArea page off from its top-right corner (the same as
  `$VITACTL press PS`, then `$VITACTL swipe 885 60 300 450 600`). Checked
  on 2026-12-05 from the paused in-game menu. Before sync-vita's commit
  2636b7b, `kill` had the VitaSync plugin kill the process instead, which
  crashed the Vita: with an older `vitactl.py`, do PS and the swipe by
  hand. The files a test reads can be pulled while the game runs.

## The test saves

Places are reached by loading a save made once by the user and only ever
loaded by the tests. They are kept in
[tests/vita/saves/](../tests/vita/saves/), under the names the game gives
them: `savgam00.dat` is slot 1, `savgam06.dat` slot 7. `tests/vita/run-auto.py`
checks that they are in their slots and offers to copy those that aren't;
by hand, `$VITACTL push` them to `ux0:data/systemshock/`, after a copy of
the saves already there. Slot 8 is the save tests' scratch slot: they may
overwrite it, and they write to no other. To make a save again, play to the
place, Save from the in-game menu into the slot given, and pull the file
over the one in `tests/vita/saves/`. The tests go by slot number:
the names in the table are only labels, and a save kept under the keyboard's own `Save N (floor)` does as well. With the
profile build, the log's `at=level:x,y,z@heading` field
([PROFILING.md](PROFILING.md), "The HUD and loading") says where the
player stood.

| slot | name | where | used by |
|---|---|---|---|
| 1 | `TEST start` | Level 1, the start room just after a New Game, the briefcase in view. The room on the right is dark | R1, R2, R3, P1, P5, P7, I2 |
| 2 | `TEST hallway` | Level 1, in front of the bulkhead door of the medical room, the door open, looking down the hallway (about `at=1:17.9,21.1`, facing north). The heaviest place found on level 1 | P2, P8, R7, I1, I5 |
| 3 | `TEST grid` | In front of a grid puzzle panel, not solved, a logic probe in the inventory | F1 |
| 4 | `TEST bridge` | Level 2, at the start of the force bridge (squares 23 to 26 across, 29 along) | R4, P3 |
| 5 | `TEST cyber` | In front of a cyberspace terminal | R5, S6, P6 |
| 6 | `TEST level3` | Level 3, squares 27 to 29 / 32 to 36: a dark corridor (lit at its east end) with an invisible mutant | R6, P4 |
| 7 | `TEST log` | Level 1, a few steps before SHODAN's message by the first keypad door (a new log not yet received), the data reader in the inventory | A1, A2 |
| 8 | scratch | Overwritten by the S tests | S1 to S5 |

If a save is missing from its slot, the tests that use it are skipped and
the report says so.

## Quick pass

About 20 minutes, after any change, in this order (each step leads to the
next):

1. U1: launch, logos, intro.
2. U2 (game build) or U3 (profile build): version, GPU start-up.
3. N3 then N5: New Game screen, start a game.
4. O1, O2: the in-game menu.
5. S2, S3: saving to slot 8 and loading it back.
6. R1, then R7 for two minutes (Profiler on Checks).
7. P1, the first row of the [P table](#p-speed-and-smoothness), for one
   minute (Profiler on Timings).
8. A1 (load `TEST log`).
9. F2: back to the main menu, the intro again.

## U: start-up

### U1. Launch and logos (auto)

Commits: 7f61c08a, 2a521899, 7fee0575, 23a36c12, 82080f74.

- **Do:** start the app from LiveArea. Take a shot every second through
  the logos, and one between the last logo and the intro movie
  (`$VITACTL record 20 "$DEST/u1-launch.mkv" &` from the touch on the
  bubble, then `analyze` it). For the first-launch case only (a run with
  no `prefs.txt`, see O8), press × and touch the screen while the logos
  play.
- **Pass:**
  - the logos draw and the game doesn't hang on the first splash;
  - the screen is black between the last logo and the movie, with no
    ghost outline of the logo;
  - on a first launch, the intro plays: no main menu flashes before it
    and no tap reaches it;
  - after the intro, or on a later launch, the main menu shows, with
    Play Intro, New Game, Credits and Continue (about 20 s after the
    touch on the bubble: the title picture stays up a while).
- **Record:** the shots, the length of the start (`analyze`), anything
  drawn wrong.

### U2. The version (auto, game build)

Commits: 8f7d1015, c88eacb6, 2fe0e3ce.

- **Do:** on the main menu, a shot of the bottom-right corner.
- **Pass:** `v00.82 (<commit>)` in the menu's red, with a black drop
  shadow, readable over the picture; the commit is the installed build's.
- **Record:** the string read.

### U3. GPU start-up (auto)

Commits: 27a6901d; the GPU steps 8073eae2, b4265841, 623844dd, e2972d57,
e74fd584, 68e65aef, 4106d50a; 50e6db2a, 07d70cc1; the smooth shadows
(e0c00843 to 7be370f8).

- **Do:**
  - Profile build: launch, wait for the main menu, pull `profile.txt`
    and `gpu.txt` (no need to quit).
  - Game build: launch, play a minute, quit, `$VITACTL stat
    ux0:data/systemshock/gpu.txt`.
- **Pass:**
  - `profile.txt` line 1: `fixdiv_check mismatches=0/...`.
  - Line 2, `gpu: ready ...`:
    - `index_check mismatches=0/256`, `textures=on`;
    - `texture_check plain=0 table=0 light=0 wrap=0`, `colour_check 0 0 0`;
    - `tluc=on:...` with `tluc_check under=0 twice=0 kept=0 mixed=0`;
    - `tlucbm=on` with `tlucbm_check opaque=0 trans=0 table=0 twice=0`;
    - `side=on`, `display_check 0 0 0`.
  - `gpu.txt` (profile build): `side check drawn: 0 0 0 0 wrong`, and
    the same zeros on the display, colour, translucency and translucent
    bitmap checks.
  - Game build: no `gpu.txt` newer than this run. The game writes one
    only when something failed: a new one is a failure, and it says what.
- **Record:** line 2 whole, the dates of `gpu.txt`.

### U4. The profile build (auto, profile build)

Commits: effcb41a, 3f5a331e, ef2d78be, fbb0b7df, 42d194be, 536b26d2,
45b0ac89.

- **Do:** in LiveArea, look for both bubbles. Start System Shock Profile,
  load `TEST start`. In the menu, the Profiler page: set Profile to
  Checks, then Variants to Alternate, a shot each. Play a minute. Set
  both back (Timings, 1 only), play a minute, quit. Launch again and open
  the Profiler page. Pull `profile.txt`.
- **Pass:**
  - System Shock and System Shock Profile are two apps, installed side by
    side, with the same saves and settings;
  - the overlay's six lines of figures show over the picture;
  - the Profiler page has its two entries, and L / R reach it from the
    other pages;
  - the log has one line a second, `checks=1` and alternating `var=0` /
    `var=1` (20 s each) in the first minute, `checks=0` and one `var` in
    the second, never two settings in one line; `spike` lines name their
    longest pieces;
  - after the relaunch, the page shows Timings and 1 only (`profile`,
    `profile-variants` in `prefs.txt`).
- **Record:** the shots, the lines where the settings changed.

### U5. Missing data (by hand)

Commit: 9ca286ba.

- **Do:** with the user's OK, rename
  `ux0:data/systemshock/res/data/intro.res` (`$VITACTL mv`), launch, take
  a shot of the message, close it with × pressed twice (the first press
  only shows the focus, as in every system box; vitactl's taps don't reach
  this box, a tap by hand does). Then rename it back, with the same OK
  noted, and launch again.
- **Pass:**
  - a system box: "System Shock's data files are missing. This port needs
    the data of System Shock: Classic Edition. Copy its DATA and SOUND
    folders into ux0:data/systemshock/res/. Missing: res/data/intro.res";
  - closing it goes back to LiveArea, with no crash;
  - with the file back, the game starts as in U1.
- **Record:** the shot; that the file is back (`$VITACTL stat`).

### U6. Without the shader compiler (by hand, optional)

Commits: 27a6901d, 4ee1af12, b2dfd4b8, 03b0981f, a959bd84.

This renames a system file in `ur0:`: only with the user's explicit OK,
and the rename back is checked before anything else is done.

- **Do:** rename `ur0:data/libshacccg.suprx`, launch the profile build,
  close the message with × twice (as in U5), load `TEST start`, stand still for 30 s, quit. Rename it back, check
  with `$VITACTL stat`, launch again.
- **Pass:**
  - before the logos: "libshacccg.suprx is not installed in ur0:data/.
    Without it the game cannot use the GPU and will run poorly.";
  - the game runs on three cores: it looks the same, with the original
    shadows (no dim teal in the dark room);
  - `fps` about 45 in the start room in full screen; `gpuscenes=0`;
    `gpu.txt` says `no shader compiler: 0x...`;
  - with the file back, line 2 of the log is as in U3.
- **Record:** the shot of the message, the `fps` median, that the file is
  back.

## I: input

### I1. START and SELECT (auto)

Commit: 477b1c9a.

- **Do:** in the game, START, a shot, START. With a drug selected in the
  inventory, SELECT, a shot.
- **Pass:** START opens and closes the in-game menu; SELECT uses the
  selected drug (its count goes down, its effect shows). Berserk's colours come
  and go: look for them for a few seconds.
- **Record:** the shots.

### I2. Touch (auto)

Commit: 9b3f5097.

- **Do:** load `TEST start`. Touch an inventory item, then an MFD button;
  drag a finger over the view. Swipe up then down on the rear pad, on its
  left half, then its right half (`$VITACTL swipe --rear 240 400 240 100`,
  then `240 100 240 400`; `720` across for the right half).
- **Pass:** front touches click where touched and the drag moves the
  cursor; each rear swipe changes the page of the MFD on its side; the
  rear pad never clicks.
- **Record:** a shot after each.

### I3. Gyro (semi)

- **Do:** Input page, Gyro Aiming on. The user tilts the Vita left and
  right. Then Gyro Aiming off, the same.
- **Pass:** with it on, the view follows the tilt; with it off, it
  doesn't move.
- **Record:** what the shots show; Gyro Aiming put back as it was.

### I4. Nothing leaks out of the menus (auto)

Commits: 065fb55d, 1e51900a, 24ed5a56.

- **Do:**
  - In the game, standing, open the menu and press every button once:
    the D-pad, the left stick, L, R, ×, ○, □, △, SELECT. Then close it
    with START, and a shot.
  - New Game screen: move the left stick and the D-pad with the name
    field focused.
- **Pass:**
  - in the menu, the buttons move the focus or do what the menu says, and
    nothing else: no click under the cursor;
  - after closing, the player is still standing, in the same place, with
    the same weapon;
  - the name doesn't change with the stick or the D-pad;
  - back in the game, the left stick moves and the D-pad leans and grabs.
- **Record:** a shot before and after.

### I5. The double-click bar (semi)

Commit: a76d4865.

- **Do:** load `TEST hallway`, for its STAMUP patch (`TEST start` has only the pipe
  already in hand: a double touch on it shows nothing). With the bar at its
  default (centred), touch STAMUP once, then twice quickly; load again after
  each use. Move the bar to its left end and try again. Quit and launch
  again, and look at the bar. Then load `TEST hallway` again and look at it. Put the
  bar back to the centre.
- **Pass:**
  - at the default, one touch selects at once, a double touch uses;
  - at the left end, a double touch must be quicker;
  - the bar is where it was left after a relaunch and after loading a
    save (`double-click` in `prefs.txt`).
- **Record:** whether the double touch was taken at each setting.

### I6. The full map (by hand)

- **Do:** load `TEST hallway`, open the map MFD and its FULL button.
  - Scroll with the left stick, then the D-pad; zoom with △ and □; move the
    cursor with the right stick, and click a side button with × and with L.
  - Tap an empty spot of the map, type a note, Enter. Tap it, then the
    message line: change it with Enter, then again but closed with ○. Tap
    another empty spot and close the keyboard with ○.
  - Leave with ○; go back in, and leave with START.
- **Pass:**
  - the map scrolls the way pushed, the stick faster the further it is
    pushed, and nothing scrolls once let go;
  - the note shows what was typed; ○ leaves it as it was, and leaves no note
    on the other spot;
  - no button types a letter, and none acts on the player: same weapon,
    drugs and grenades after leaving.
- **Record:** a shot of the map with its note.

### I7. The modifier and controls.txt (by hand)

What each button does is in KEYMAPS.md, "The modifier (SELECT)" and
"The file: controls.txt". The `TEST` saves have little hardware and no
one-shot software: the buttons for those the player doesn't have do nothing.

- **Do:**
  - With a drug selected: SELECT tapped; held a second; held while another
    button is pressed. SELECT + each button, for what the player has.
  - SELECT + START, then leave the map with START.
  - Hold SELECT + a button, let go of SELECT first, then of the button.
  - Quit, keep a copy of `ux0:data/systemshock/controls.txt`, delete it and
    launch. Then change it: two buttons swapped, `modifier = l`, a set's
    sticks swapped, a line that means nothing, no `options`. Launch, and
    try them. Put the copy back.
- **Pass:**
  - only the tap uses the drug;
  - each second action happens once, and the button's own doesn't; nothing
    stays held;
  - the deleted file is written again, with the defaults;
  - the changed buttons, modifier and sticks do as the file says, in play
    only: the menus' and the map's buttons don't change; the line that means
    nothing leaves the default; START opens the menu.
- **Record:** what each showed; that the file is as it was.

## N: main menu and New Game

### N1. Moving in the main menu (auto)

Commit: 24ed5a56.

- **Do:** on the main menu, press down four times, a shot after each,
  then up. Do it once with saves in place and, if a card without saves is
  at hand, once without.
- **Pass:**
  - the focus moves one entry a press and wraps;
  - Continue is skipped when there is no save;
  - × opens the focused entry, ○ goes back;
  - □ and △ do nothing.
- **Record:** the shots.

### N2. START on the credits (auto)

Commit: 1dce72c5.

- **Do:** Credits, wait two seconds, START.
- **Pass:** back to the main menu.
- **Record:** the shot.

### N3. The New Game screen (auto)

Commits: cb3df98f, 0bd6d871, 68d990dc.

- **Do:**
  1. New Game: the keyboard opens; type `Tester`, confirm.
  2. A shot: the focus is on Name.
  3. Change one difficulty (down, then right), ○ out, New Game again.
  4. On Name, ×.
- **Pass:**
  - confirming the keyboard neither reopens it nor starts the game;
  - the focus stays on Name after typing;
  - back on the screen, the focus is on Name again, not on the difficulty
    left last time; the difficulties keep the values set (the game resets
    them only when it sets up the main menu, at launch and back from a
    game, as the original does);
  - the keyboard opens on the last name typed, in small letters
    (`tester`: the game keeps a name's letters small and draws them as
    capitals), and the name shows once, with no letters drawn over others.
- **Record:** the shots.

### N4. Name rules (auto)

Commits: 68d990dc, 7e4c63d1.

- **Do:** on the New Game keyboard, type 15 "a", confirm. Then × on Name,
  clear the name with the keyboard's backspace, confirm.
- **Pass:** the keyboard stops at 10 characters; the 10 "A" draw to the
  field's right end (the last one's tip touches its frame: 10 is the
  limit chosen, wider letters such as W or M may pass the frame); an
  empty name reopens the keyboard.
- **Record:** the shots.

### N5. START starts the game (auto)

Commit: 1dce72c5.

- **Do:** on the New Game screen, focus on a difficulty, START.
- **Pass:** the game starts (the intro of level 1, or the start room).
- **Record:** the shot.

### N6. The first letter of a name (auto)

Commit: f2b82d65.

- **Do:** save to slot 8 under a name of odd length (`Bob`). Quit to the
  main menu, New Game, type `Alice`.
- **Pass:** the name reads `Alice`, not `lice`.
- **Record:** the shot.

### N7. The intro again and again (auto)

Commit: 23a36c12.

- **Do:** from the main menu, Play Intro; skip it after ten seconds.
  Five times. Record the fifth (`--audio`).
- **Pass:** no crash, no freeze; the sound is in time with the picture;
  each skip is back on the main menu in under two seconds.
- **Record:** `analyze` of the last one.

## O: the in-game menu

### O1. Layout and focus (auto)

Commits: c10bc753, 94e3c1e5, 24ed5a56.

- **Do:** START, a shot of the main list; open Audio, Input and Options
  in turn, a shot of each. On a bar, × to grab it, a shot, ← and →, ×.
- **Pass:**
  - the main list: Save, Load, Audio on the first row; Input, Options,
    Quit on the second; Profiler alone on a third (profile build only);
  - buttons are the same size on every page and sit on the panel's grid;
  - each page opens with the focus on its top-left item, drawn lighter
    green; a grabbed bar turns yellow-green and ← / → move it;
  - the hint at the top left of the view reads "△ Help □ Music (SELECT)
    Info". On the profile build its overlay covers the text: only the
    hint's green outline shows, which is enough there.
- **Record:** the shots.

### O2. Back, close and pages (auto)

Commits: d54bbf97, 94e3c1e5, 20c10327.

- **Do:** from the main list, open Options; ○; ○. Open the menu again,
  Audio, then R five times, then L five times. Open Load, a slot, START.
- **Pass:**
  - ○ goes back one screen with the focus on the entry it came from; ○
    on the main list closes the menu;
  - there is no Return button anywhere;
  - L / R go through Save, Load, Audio, Input and Options, then Profiler
    on the profile build, and wrap (Save is skipped where the game can't
    be saved);
  - START on a question closes the whole menu, with nothing loaded.
- **Record:** the shots.

### O3. A tap doesn't move a bar (auto)

Commit: c3592e74.

- **Do:** open the menu, touch Options. A shot. Back, touch Audio.
- **Pass:** Gamma, then the music volume, are where they were: the bar
  that appears under the finger didn't move.
- **Record:** the shots, compared with `prefs.txt` (`gamma`,
  `music-level`).

### O4. Setting descriptions (auto)

Commit: b44f6ef2.

- **Do:** Options page, SELECT, a shot; move the focus over each item, a
  shot each; go to the main list; close the menu and open it again.
- **Pass:**
  - a box under the hint describes the focused setting, and changes with
    the focus (on Save Templ.: "Uses a template to name saves, for
    example: Save 3 (Medical)");
  - it is hidden on the main list, Save and Load;
  - it is off when the menu opens again.
- **Record:** the shots.

### O5. Help and music keys (auto)

Commits: 97d524c4, a1122b3c, 60a3c3b5.

- **Do:** in the menu, a shot of the hint at the top left, then △, a shot; ×.
  Again with ○ and △ to close. Then □ twice, with the sound recorded
  (`--audio`).
- **Pass:**
  - the hint says "△ Help □ Music (SELECT) Info";
  - △ shows the help screen, with the inventory in place of the panel,
    drawn sharp, and Vita labels: "CONTINUE GAME", "BRINGS THIS SCREEN
    BACK", "USE / ATTACK", "SWIPE REAR PAD FOR MFD PAGES";
  - ×, ○ and △ each close it;
  - closed, the MFDs beside the menu show their pages again at once (paneled),
    as before △, not blank until the menu closes, and the inventory's page
    button is still lit;
  - □ stops the music, □ again brings it back.
- **Record:** the shots, `analyze` of the sound.

### O6. French and German (auto)

Commits: 1dce72c5, 80c56c56, a1122b3c, b44f6ef2, a86de52f.

- **Do:** Options → Language → French. A shot of each menu page, the
  hint, the help screen, a SELECT description, Quit (answer No), and the
  controls editor: its table and its list, on foot and in cyberspace. Then
  German, the same. Then back to the language the user had.
- **Pass:**
  - every label is translated and fits its button, clear of its
    borders (in English too: "Menu Curs.", "Popup Curs.", "Log Auto");
    descriptions fit in three lines;
  - French: hint "Aide" / "Infos", "Curs. menu", "Lect. journ.",
    "Modèle Sauv", Off /
    On as "Non" / "Oui", Quit asks "Quitter la partie ?", help "CONTINUER
    LE JEU";
  - German: "Hilfe" / "Info", "Menüzeiger", "Popup-Info", "Auto-Logs",
    "Sp.-Vorlage", Quit asks "Spiel beenden?",
    help "SPIEL FORTSETZEN".
- **Record:** the shots; the language put back.

### O7. What is no longer in the menu (auto)

Commits: 1db83a24, 630ee35f, 9284c270, a54214ac, 03b0981f, 662af6ee,
a959bd84.

- **Do:** a shot of every page.
- **Pass:** no video mode (nor its gold resolution button), renderer,
  MIDI player or output, detail level, sound channels, mouse hand,
  joystick, mouselook or OpenGL item; the game runs at 960x544 (shots are
  sharp, the HUD at full size).
- **Record:** the shots.

### O8. Settings kept (auto)

Commits: c7025f36, 98828677, a6b2adb8, 6197aae3, a76d4865, 6a297705.

- **Do:** change these from their current values: the music off (□),
  Popup Curs., Menu Curs., Log Auto. Quit, launch again, look at
  each; on the main menu, before any touch, push the right stick up
  and left. Put each back, quit, launch, and look again.
- **Pass:**
  - each one is as left after the relaunch, both times;
  - with the music off, the main menu and the game are silent after the
    relaunch;
  - with Menu Curs. on, a cursor shows in the menus and the right stick
    moves it, on the main menu too just after the launch, before any
    touch (it starts in the middle); off, there is none, and touch still
    selects.
- **Record:** the shots, and `prefs.txt` against `prefs-before.txt`.

### O9. Quit goes to the main menu (auto)

Commit: a96b9c3e.

- **Do:** in the game, menu, Quit, Yes. Then New Game (START), in the
  game START, a shot.
- **Pass:** Quit lands on the main menu, not on LiveArea; in the new game
  the menu opens and shows no stray cursor.
- **Record:** the shots.

### O10. Settings written only when changed (auto)

Commit: adb89bb4.

- **Do:** `$VITACTL stat ux0:data/systemshock/prefs.txt`. Open the
  menu, Options, change nothing, close. `stat` again. Then change one
  setting, close, `stat`, and put it back.
- **Pass:** the date doesn't change when nothing did; it does after a
  change.
- **Record:** the three dates.

### O11. The small font (auto)

Commit: 1e4a9db8.

- **Do:** load `TEST start`; shots of the MFDs, the inventory, a target's
  name, the menu.
- **Pass:** the small text is sharp, not blocky, and nothing is cut off
  or drawn over something else.
- **Record:** the shots.

### O12. Volumes kept through loads and New Game (auto)

The music bar's end plays as loud as its old default, 75, did; the
volumes of `prefs.txt` are the player's, and a save's are not used.

- **Do:** with the game closed, put `music-volume = 72` in `prefs.txt` in
  place of `music-level`; launch, load slot 1, open and close the menu.
  Then, the game closed, `music-level = 96`, `sfx-volume = 80` and
  `alog-volume = 90`; launch. Load slots 1 to 7 in turn, opening and
  closing the menu after each and looking at the Audio page; then a New
  Game, the same. Last, Log Auto. on, load slot 7, walk into the log and
  open and close the menu while it plays. Put `prefs.txt` back.
- **Pass:**
  - the old file's 72 is written back as `music-level = 96`, with no
    `music-volume`;
  - after each load, the New Game and the log, `prefs.txt` still has 96,
    80 and 90, and the Audio page's bars are where slot 1 put them;
  - by ear, on the Vita: the music at the bar's end, the new default, is
    as loud as before.
- **Record:** the `prefs.txt` read after each step, and the Audio page's
  shots.

### O13. Bars' defaults and steps (auto)

Commit: f9b10d7d.

The default's mark gives the default itself, even where it falls between
two pixels (Double-click, 21845 at pixel 12.67, gave 20695); the look
speeds move one value a press. PC side: `tests/sliderbar/run.sh`.

- **Do:** start from the defaults (`double-click = 21845`, `gamma = 29`,
  `vita-gyro-speed = 5`, `vita-controller-speed = 10`, the volumes at
  their ends). On the Input page, grab Double-click: → three times, ←
  three times, ×; grab Gyro Speed: →, ×, close the menu and read
  `prefs.txt`, then the same with ←. Look Speed the same. On Options,
  Gamma → twice, ← twice; on Audio, a volume ← twice, → twice. Close the
  menu and read `prefs.txt` after each page.
- **Pass:**
  - Double-click's handle stops on the mark on the way back, and
    `double-click = 21845`;
  - each press moves Gyro Speed and Look Speed by one: 6 then 5, 11 then
    10; from 0 to the end takes 15 (gyro) and 25 presses;
  - Gamma is back at 29, the volume at its end;
  - each handle at its default sits on its mark.
- **Record:** the shots of each bar at its default, and the `prefs.txt`
  reads.

### O14. The controls editor (auto)

Commit: bf12cfda.

START, Input, Controls: KEYMAPS.md, "In the game: the editor". It changes
`ux0:data/systemshock/controls.txt`: by hand, keep a copy first and put it back
at the end.

- **Do:**
  - Load `TEST start`, open it: the table and the list of the actions, on foot and
    in cyberspace (O6 has them in French and German). Close it.
  - Leaving by START each time: ○ in the list after moving in it; △ given
    "Change stance", which ○ has; SELECT + □ given "Full screen view", which no
    button has, and □ on SELECT + →; the sticks swapped, and D-pad ↑ as the
    modifier.
  - Play: △, D-pad ↑ + □, the right stick up. Quit, launch, the same.
  - □ on START's action. Reset (×, then × again), a tap on △'s action and one on
    "Stand", reset again.
  - Open it in full screen, and in cyberspace (`TEST cyber`).
- **Pass:**
  - every text whole, none over another; it opens on the set being played;
  - `controls.txt` has the change of each visit and no other: △ and ○ swapped,
    ↑'s second action now SELECT's; with nothing changed, it keeps its date;
  - the buttons do what the table says, at once and after a launch;
  - the menu keeps its button; the taps do as ×; both resets give the same;
  - closed, the view, the MFDs and the menu are as before it, paneled or in full
    screen.
- **By hand**, after a change of its look: whether it reads well on the Vita's own
  screen, and how moving around in it feels.
- **Record:** the shots, what `controls.txt` had when it wasn't as expected.

## S: saving and loading

Every save goes to slot 8. Overwriting it needs no question each time:
the test saves are in slots 1 to 7 and are only loaded.

### S1. The save names (auto)

Commits: 68d990dc, 376f97ee.

- **Do:** Options → Save Templ. on. Save to slot 8: note the name the
  keyboard opens on and confirm it. Save to slot 8 again.
- **Pass:**
  - the keyboard opens on "Save N (Floor)", N one more than the highest
    such number among the saves' names, whatever their case; the second
    save offers N + 1 (French "Sauvegarde N (...)", German "Spielstand N
    (...)");
  - with Save Templ. off, it opens on the slot's own name.
- **Record:** the names offered.

### S2. Only Enter saves (auto)

Commits: 2013efb7, b4cd0906.

- **Do:** Save, slot 8, × (the keyboard opens), ○. Then × on it again,
  clear the name, Enter. Then a name of spaces only, Enter. Then a name,
  Enter.
- **Pass:** ○ saves nothing and leaves the slot's name, and the line over
  the slots reads "Select which slot to save game into." again; an empty or
  spaces-only name opens the keyboard again; only Enter on a name saves.
- **Record:** the slot's name after each step.

### S3. A quick save that loads back (auto)

Commits: bc59a4cd, 34e9af3e.

- **Do:** load `TEST start`, walk a few steps, pick something up (□, the
  cursor on an item in reach). Save to slot 8 with a recording running
  (`record 6 ... &`). Walk away, then Load slot 8, Yes, with a recording.
  `analyze` both, and read each freeze's `spike` line in `profile.txt`.
- **Pass:**
  - the save's freeze lasts about one second (it took 9 to 12 s before
    these commits): 0.88 to 1.16 s on 2026-12-03, three saves each on
    f92c9072 and the build before it, just after loading `TEST start`.
    It varies with the game's state, through the line's `respack`: the
    first save after a load is the slowest, and after a longer session
    one took 1.54 s (`respack=577`). A longer one is judged against the
    build before the change, at the same spot;
  - the load is about 0.7 s;
  - the loaded game is the saved one: place, inventory, health;
  - no `savgam07.dat.tmp` or `.new` is left (`$VITACTL ls
    ux0:data/systemshock/`).
- **Record:** both times, the shots.

### S4. PS held back during a save (semi)

Commit: 17e6c462.

- **Do:** save to slot 8 and press PS during the wait cursor
  (`$VITACTL press PS` at once after the ×). After the save, press PS
  again, and come back to the game.
- **Pass:** nothing happens until the save ends; after it, PS goes to
  LiveArea as usual; the save loads (S3).
- **Record:** the shots. The power button isn't tried: a sleep is a known
  crash (TODO.md).

### S5. The load question (auto)

Commits: 94e3c1e5, 20c10327.

- **Do:** Load, slot 8: a shot. ○. Again, then No. Again, then Yes.
- **Pass:** "Load this save?" (French "Charger cette sauvegarde ?",
  German "Diesen Spielstand laden?"), No above Yes with the focus; ○ and
  No go back to the slots; Yes loads.
- **Record:** the shots.

### S6. No save in cyberspace (auto)

Commit: a959bd84.

The game has never saved in cyberspace; this checks that the menu says so
and that L / R don't stop on a Save page it can't show.

- **Do:** load `TEST cyber`, double-tap the terminal to go into
  cyberspace. START, × on Save Game. START again, Load Game, then L and R.
  ○ back to the main list.
- **Pass:**
  - × on Save Game closes the menu (as the original game does), and the
    message line says "Cannot save games in cyberspace.";
  - L from Load goes to the last page (Profiler in the profile build,
    Options in the game build) and R from there back to Load: Save is
    skipped, with no message;
  - no save file changes (`$VITACTL ls`).
- **Record:** the shots.

### S7. A stopped save is finished (by hand)

Commits: 4999e625, 34e9af3e.

The game replaces a slot through `savgamNN.dat.tmp` (a partial copy, only
ever deleted) and `savgamNN.dat.new` (a whole one, renamed into place);
each time the main menu sets up, it finishes what a stop left. This
plays that stop with files put there, in slot 8 only, with the user's OK
for each push and each delete.

- **Do:**
  1. Push any small file as `ux0:data/systemshock/savgam07.dat.tmp`. Go
     to the main menu (Quit), then `$VITACTL ls`.
  2. Pull `savgam00.dat` (slot 1) and push it as `savgam07.dat.new`. Go
     to the main menu, then `ls`, and look at slot 8 in Load.
- **Pass:** 1: the `.tmp` is gone and slot 8 is as it was. 2: the `.new`
  is gone, and slot 8 holds slot 1's game, under its name.
- **Record:** the listings; slot 8 is then just a copy of slot 1.

### S8. A failed save (by hand)

Commits: f2077413, ca66c4c9.

No hook forces a save to fail and a full card can't be set up. A folder
in the way of the save's first file makes it fail. The folder needs a
file in it: an empty one is deleted by the save's `remove()` of a
leftover `.tmp` (`file_replace_finish()` in `filecopy.c`), and the save
then goes through (seen on 2026-12-06).

- **Do:** with the user's OK for each change on the Vita, copy
  `savgam07.dat` to `$DEST` first. `$VITACTL mkdir
  ux0:data/systemshock/savgam07.dat.tmp`, then `push` a small file into
  it; save to slot 8. The box takes × twice (the first gives OK the
  focus). Then load slot 8. Afterwards `rm` the file and `rmdir` the
  folder.
- **Pass:** a system box: "The game couldn't be saved. Check that the
  memory card isn't full, then try again. Existing saves have not been
  altered."; the save slots come back with slot 8 focused under its old
  name; `savgam07.dat` is the same as its copy, byte for byte, with no
  `.new` beside it; it still loads.
- **Record:** whether the box showed; the checksums; that the folder is
  gone.

## A: logs, music and sound

Start the video with `--audio` for these.

### A1. A log plays on arrival (auto)

Commits: 6197aae3, 29cac4eb.

- **Do:** Log Auto on, Messages on Both. Load `TEST log`, walk to the
  message, recording. Then load it again with Log Auto off.
- **Pass:** on: the message plays as it arrives, voice and text (the
  music stops for it, `music=0%`);
  off: it doesn't play, as in the original: "You have new mail." shows
  and the E icon flashes at the right edge, with no voice and the music
  going on; the MFDs may stay as they were (the sender's face goes to an
  MFD slot that isn't necessarily on screen).
- **Record:** `analyze` of the first, the shots.

### A2. A log, from start to end (semi)

Commits: 9d9bc637, 23a36c12.

- **Do:** play a log whole with a recording (`record 60 ... --before 2`);
  the user listens. Play another, cancel it halfway, start it again.
- **Pass:**
  - no freeze when it starts (one used to be 1.6 to 5.4 s);
  - the voice has no gaps and fades at its end;
  - the music comes back after it;
  - cancel and restart work.
- **Record:** `analyze`: freezes, silences, the start's delay.

### A3. The first sounds (auto, profile build)

Commit: 65a33543.

- **Do:** right after launching, load `TEST start`: fire a weapon, open a
  door, pick up an object, in the first minute. Quit, pull `profile.txt`.
- **Pass:** no `sndload` in the lines; `sndready=115/115` before the first
  menu.
- **Record:** the line where `sndready` reaches 115, any `spike` line
  near a first sound.

### A4. Music zones and the audio thread (auto, profile build)

Commits: 6c75512f, 9d83adc1, 07d70cc1.

The level 1 music zone edge at hand is the lift's door, between squares
15,36 and 15,37 (on level 2, 15,39 and 15,40). The test saves are at
mission difficulty 1, where a bulkhead on the way to the lift stays
locked: start a New Game instead, combat 0 and mission 0 (the name "test"
is already filled in).

The doors on the way open with a double-tap, free look off (D-pad ↓), and
shut again after a second or two: free look back on and walk through at
once. Or with free look on, □: it uses what is under the crosshair (so does
the script, the keypad and the lift's panel too). The route (`at=`, headings 0 = +y, 90 = +x):

1. From the bed (`30.5,22.6`) walk west down into the start room, to about
   `26.7,23.0`; its door is north (`26.7,23.7`).
2. Through it, west to `20.5,25.5`, south round the console to
   `20.5,22.6`, then `21.0,21.1` and `20.4,20.5`.
3. Face about 237: the keypad on the left of the green door. Double-tap
   the keypad (at mission 1, as in `TEST start`, that is what opens the
   door; no code), turn right to about 282 and walk through, to
   `18.3,20.9`.
4. North: the bulkhead at `17.9,22.7`, then up the hallway along x 17.4
   to `16.3,34.7`: a second bulkhead (the one locked at mission 1), to
   `16.0,36.5`.
5. The lift's orange door at `15.5,36.7`, into the lift (`15.3,37.7`).
   Cross it out and in a few times: facing about 158 from inside,
   double-tap, walk out a square and back.
6. The lift's panel: face about 245, look down a little, double-tap it;
   the floors show in the left MFD. Tap 2; on level 2 cross its door the
   same way; back with 1.

- **Do:** the route above, the crossings and the two rides (about five
  minutes). Pull `profile.txt`.
- **Note:** on the way, a trigger of the original game turns On-line help
  off and saves the settings: put it back after (the script does).
- **Pass:** no `spike` line where the music's change of zone
  (`fade_into_location` in its `notes=`) took more than about 15 ms;
  `mcb0=0`, `amask=60000`; `cutwait` under 1 ms.
- **Record:** the longest spikes and where they were (`at=`).

### A5. The music player (auto, profile build)

Commit: de40d5c4.

- **Do:** in the game with music, one minute; pull `profile.txt`.
- **Pass:** `music` about 12% of a core (DOSBox OPL3, the default); the
  instruments sound right to the user.
- **Record:** the `music` median.

## R: drawing

The profile build, Profile on **Checks**, so that every picture is also
checked (R7). These are about what the picture looks like; the figures
are in the P tests.

### R1. Smooth shadows in the start room (auto)

Commits: e0c00843, 2526be3e, f5a738cf, b162ec14 (SHADOWS.md steps 1 to
3b).

- **Do:** load `TEST start`; shots facing the dark room on the right, the
  lit room, and a wall up close.
- **Pass:** the dark room is a dim teal, not black; the light changes
  smoothly, in full colour, without the 8-bit bands; textures are where
  they should be. SHADOWS.md, "What a capture should show" in each step,
  is the reference.
- **Record:** the shots.

### R2. Over the view (auto)

Commits: 7be370f8, 42628ddc, 4106d50a, 2a07e880.

- **Do:** load `TEST start` and, a shot each: the options panel open and
  the Gamma bar moved (then put back); the zoom box (a quick double-tap
  on the closed briefcase opens it in an MFD, with a recording: the box
  lasts about a third of a second; a drag turns the view, and □ sends an
  object to the inventory without a box; load again for the other view,
  as the briefcase stays open); a video mail if one is at hand; the help
  screen; the cursor across the view's edge; the map (`TEST hallway`:
  the map MFD's FULL, then DONE). Do it in full screen and in the
  paneled view.
- **Pass:**
  - behind the panel, the gamma and the help, the view stays smooth;
  - the zoom box is a plain white box in both views and leaves no trail
    on the panels;
  - the cursor draws over the view's edge with nothing left behind;
  - the map, the menus and the cutscenes have the original look
    (normal).
- **Record:** the shots.

### R3. Paneled and full view, and the compass (auto)

Commits: 4106d50a, 42628ddc, ca759e68.

- **Do:** load `TEST start`; switch between full screen and the paneled
  view three times, a shot each; turn the compass on and turn around.
- **Pass:** each switch shows the right layout at once, with no old
  frame left; the compass marks stay inside the view and match the
  heading in both views.
- **Record:** the shots.

### R4. The force bridge (auto)

Commits: 50e6db2a, 14fd1682.

The save starts with the bridge off, at `at=2:23.0,28.5` facing 37°. Its
lever is on the left wall: one step forward, then a double tap on it with
free look off ("force bridge control"). The bridge then spans x 23.5 to
26.5 along y 29.5, at height 141 (the floor at either end is 143); the
trench under it is at 79, with stairs back up at about x 24.4, y 30.5.

- **Do:** load `TEST bridge`, turn the bridge on. Free look on (D-pad ↓),
  turn right to 91° (along the bridge), strafe left onto it and walk to
  its middle (about `24.5,29.5`); shots looking down through it. Then
  strafe left off its side into the trench, go back under it to about
  `25.7,29.7`, face about 255° and look up; shots.
- **Pass:** the bridge is translucent, coloured once (not twice over),
  with what is behind it showing through.
- **Record:** the shots.

### R5. Cyberspace (semi)

Commits: 68e65aef, 681a100b (the controls).

The cyberspace controls are twin-stick since 681a100b (KEYMAPS.md,
Cyberspace): the left stick pushed up or down flies forward
(the game has no flying backward), faster the further, and its left and
right roll; the D-pad does the same; the right stick turns and pitches at
once, up looking up, with no free look; ×, ○ and SELECT do nothing alone
(SELECT held gives △ □ ○ × the one-shot software); the cursor
stays at the centre: a touch moves it, and it goes back once a double tap
can't follow. Before (2026-12-06), the left stick pulled back flew
forward and the right stick steered only in free look. The view on arrival
varies (see TODO.md). vitactl gets in and moves fine. `run-auto.py`'s P6
steers on the picture since 2026-12-22 (the pyramids' brown-orange, not the
health node's brighter orange): out in under 40 s in three runs out of
three with the old controls. With the new ones (2026-12-23) its steering
speeds (`TURN_SPEED`, `PITCH_SPEED`) were measured, each way (turn right
0.84, left 0.65; pitch with the stick down 0.65, up 0.77 pixels a
millisecond, at the default Look Speed); the health node, straight ahead on
arrival, was taken for the exit (its plates' dark rims and its cube's
shaded sides are brown too): `exit_star()` now refuses brown with more of
the node's yellow; and its first search turns 600 ms less and pitches once
more, which brought the exit into sight right after it: out after 39 s of
flying.

- **Do:** load `TEST cyber`, double-tap the terminal to go in; move and
  turn for 30 s, shots. The controls: left stick up a little, then fully
  (slow, then fast), and the same down (forward too); D-pad ↑ and ↓
  (forward, full speed; one let go while the other is held keeps flying);
  left stick left and right, then D-pad ← and → (both roll, the same way); right stick in each direction (turns and
  pitches at once, up looks up); ×, ○ and SELECT (nothing: no drug used); R (fires at the centre); △ (the next combat software);
  □ on an info node (reads it);
  a touch held off-centre (steers; the cursor back at the centre a moment
  after); a double tap on Decoy or Recall in the software list (used, the
  cursor back at the centre after);
  the gyro, if on. Come out by the exit: a star of five orange pyramids
  behind the arrival point and above it. On arrival it is too close to
  fly into: fly forward a little (away from it), turn round with the right
  stick, pitch up about 60°, and fly into the star's centre. Back in the
  station: the left stick walks, the right stick moves the cursor, D-pad ↓
  turns free look on, × jumps, ○ crouches.
- **Pass:** the shaded polygons, lines and points draw, with no holes;
  coming in and out are quick (P6); the station looks as before after; each
  control does what the Do says, and nothing stays held after coming out.
- **Record:** the shots.

### R6. Translucent creatures and objects (auto)

Commits: 07d70cc1, 14fd1682.

The translucent thing at `TEST level3` is an invisible mutant (the log's
`tlucbm` in `gpukinds=`; combat difficulty 0, so it doesn't attack). It
wanders in the dark part of the corridor: ahead on arrival (facing west),
later for example north of about `29.5,27.8`, or just ahead when turning
west at the lit east end (about `35.5,27.8`). The background behind it is
always pitch black there, so there is nothing to see through or tint
(checked 2026-12-06, also in a recording by hand); only its label tells
where it is.

- **Do:** load `TEST level3`, with On-line help on (its line names what
  is under the cursor; a New Game's trigger turns it off, so the runner
  turns it on and back); shots with the mutant in view (`tlucbm` > 0
  in the log), the cursor on it.
- **Pass:** "INVISIBLE MUTANT" shows under the cursor, and nothing solid
  or doubled is drawn where it stands.
- **Record:** the shots and the `tlucbm` values.

### R7. The self-checks (auto, profile build, Checks)

Commits: 0ca600bf, 4ee1af12, b2dfd4b8; the GPU steps 8073eae2 to
4106d50a (a33ae6a4 and 409fc634: the help scan); a4e46d73, 9fb9857c; the
smooth shadows.

- **Do:** with `profile.txt` and `gpudumps/` cleared, Profile on Checks:
  two minutes in `TEST start` (walking, opening the menu), one in `TEST
  hallway`, and one each in `TEST bridge` and `TEST cyber` if time
  allows. Pull `profile.txt` and `gpudumps/`. Make pictures of a
  dump: `python3 -I docs/shadows_preview.py "$DEST/gpudumps/NN"`.
- **Pass** (the last line's totals; [PROFILING.md](PROFILING.md), "The
  self-checks' results"):
  - `check=0/n` and `leaks=0`;
  - `hudcheck=0/n`, `hudzero=0/n`;
  - `sidecheck=a/0/c`, with `a` most of `c` in the station;
  - `gpudiff` a few percent (7 to 9 % in `TEST start` on 2026-12-03);
  - `gpufallbacks=0`, `logdrop=0`;
  - each dump's `NN-info.txt` says `mismatch=0`.
- **Record:** the totals, the dumps' pictures.

### R8. The original shadows (by hand)

Commits: b162ec14, 7be370f8.

- **Do:** with the user's OK, pull `prefs.txt`, set `shadows = original`
  and push it back. Launch the profile build, load `TEST start`, shots as
  in R1, quit. Set `shadows = smooth` the same way.
- **Pass:** the log's line 2 says `side=off (original)` and its lines
  `side=0`; the dark room is black again, the 8-bit look; with `smooth`
  back, R1's look returns.
- **Record:** the shots of both.

## P: speed and smoothness

The profile build, Profile on **Timings**, `profile.txt` cleared. Stand
still for a minute where a test says, and take the median of the seconds
([PROFILING.md](PROFILING.md), "Analysing a capture"). The figures are
those of [PERFORMANCE.md](PERFORMANCE.md) and [SHADOWS.md](SHADOWS.md); a
figure clearly under them is a regression to look into, not a failure on
its own: compare at the same spot, on the same day, with the build before
the change.

| test | where | expected |
|---|---|---|
| P1 | `TEST start`, full screen, still | `fps=60.0`, `swapwait` > 0 |
| P2 | `TEST hallway`, facing north (heading about 0), the bulkhead open (it stayed open on its own for minutes on 2026-12-06): where it loads (about `17.9,21.1`), at the door (about `17.8,21.9`), then behind it (about `18.7,23.3`, through the door); paneled, then full screen | about 58 to 60 fps all six (2026-12-06: 60.0 and 60.0 where it loads, 58.7 and 58.5 at the door, 58.6 and 60.0 behind), with On-line help off |
| P3 | `TEST bridge`, on the bridge (about `24.5,29.5`, R4), then under it (about `25.7,29.7`, looking up); paneled, then full screen | 60 fps all four |
| P4 | `TEST level3`, a minute walking back and forth along the corridor (x about 28 to 36.5, y 27.8; in free look, D-pad ↓, turn round at each end); paneled, then full screen | paneled 60 fps throughout; full screen median 60, the slowest second about 53 (dips walking east, toward the lit end) |

Commits: 70d7763d, 4ee1af12, b2dfd4b8, the GPU steps, fc21dbb7, 60b02ca5,
50e6db2a, 07d70cc1, 42628ddc, the smooth shadows.

- **On-line help off** (Options) while measuring, as for the figures above:
  its search for the object in front (`helpscan`) costs about 2 ms a frame.
  With it on, the default, P2's places in full screen gave 59, 53 to 55 and
  56 to 58 fps on 2026-12-20. A place is not the same a quarter of a square
  further: 1 to 2 fps at the door.
- **Record:** for each, the medians of `fps`, `frame_avg`, `swapwait`,
  `render3d` and `gpuwait`, and `gpuscenes` (1 in the station).

### P5. Stutters (auto)

Commits: 65a33543, 9d9bc637, dc06bdf4, adb89bb4, 6c75512f, 9d83adc1,
536b26d2, 45b0ac89.

- **Do:** load `TEST start`; two minutes of play: double-tap the
  briefcase (a click on an object in the view); P7's walk through the
  door; on along A4's route through the keypad door and the bulkhead, up
  the hallway. The serv-bot there doesn't attack (combat 0). Then a mail:
  load `TEST log` and walk to it, as in A1 (the mail needs the data
  reader: in `TEST start` it is still on the floor, in `TEST log` it is in
  the inventory). Pull `profile.txt`; a load's own freeze is P6's.
- **Pass:** about one `spike` line a minute or fewer (0.6 at the last
  measure); none from a click, a mail or new art showing.
- **Record:** spikes a minute, the three longest and what they name.

### P6. Loading (auto)

Commits: bc59a4cd, dc06bdf4.

- **Do:** with recordings, `analyze` each freeze: New Game to the start
  room, a save (S3), a load (S3), into cyberspace and out by the exit
  (`TEST cyber`, R5: the script finds the exit on the picture and flies
  into it, see R5), the lift to level 2 and back (A4's route; `record
  15 … --before 2`, then tap the floor). The New Game's freeze hides
  behind the help screen's still picture: take it from its `spike` line
  (`frame=`), as for the others if a video is unclear. It is the line in
  the main menu (`mode=4`, `load_level_from_file` in `notes=`); the one
  after it, `olh_overlay`, is the help screen waiting for ×, not a freeze.
  The script leaves the lift to A4, which measures its two rides.
- **Pass:** about 0.85 s, 0.9 s, 0.7 s, 0.8 s in and 0.5 s out, and 0.4 to
  0.7 s.
- **Record:** each time.

### P7. A walk on video (auto)

- **Do:** load `TEST start`, then `$VITACTL record 30 "$DEST/p7-walk.mkv"
  &` and at once `$VITACTL run docs/runs/p7-walk.txt` (through the start room's
  door, about 8 s). `analyze` it. Paneled, then full screen (the icon at
  the top of the left column, after the load).
- **Pass:** about 60 frames a second at `--size 864x488` or `480x272`;
  no freeze; no sudden change that isn't the game's. In full screen the
  view keeps drifting after the walk and the consoles' screens animate: `analyze` flags those as sudden changes,
  and still stretches of 120 to 150 ms where the view stands still; the
  log's seconds tell (`fps=60`, no `spike` line).
- **Record:** `analyze`'s figures, the frames it flags.

### P8. Quitting from a heavy view (auto)

Commits: dec8c107 (the log's writer above the workers), 3ff09732 (the stall
watcher, `stall` lines: [PROFILING.md](PROFILING.md), "Stutters").

The freeze at quitting of S7c ([PERFORMANCE.md](PERFORMANCE.md), "The
freeze at quitting"): 21.2 s, a write of the log held for 30.8 s and the
settings' write waiting behind it.

- **Do:** Timings, On-line help off. Six rounds (ten with `--long`),
  paneled and full screen in turn: load `TEST hallway`, walk to the door
  (about `17.8,21.87`, facing north), stand 30 s (60 with `--long`). Put
  the view back to paneled, then in the same opening of the menu: Input,
  flip Popup Curs., ○, Quit, Yes. The quit then writes `prefs.txt`, as in
  S7c. Popup Curs. is put back at the end.
- **Pass:**
  - every quit reaches the main menu, and `prefs.txt` has the change;
  - the quit's longest frame is under 1.5 s (about 0.47 s as a rule);
  - `logio` stays under 2 s and `logdrop` doesn't grow;
  - no `stall` line of the writer's (`wrms` over 0), nor any over 1.5 s.
    The main thread's own long frames (a load or a save of about a
    second) are left out.
- **Look:** a stall or a write of 1.5 to 3 s (the card's own slow
  moments are 1 to 2 s): the note quotes the `stall` line.
- **Fail:** a quit over 3 s, a stall over 3 s, lines dropped.
- **Record:** the longest frames at the quits, `logio`, the `stall`
  lines.

## F: fixed bugs

### F1. A logic probe on a grid panel (auto)

Commits: 26b48072, 397e3ab6.

- **Do:** load `TEST grid`, open the panel, use the logic probe on it.
  Save to slot 8, load it, look at the panel.
- **Pass:** the panel is solved, the game goes on (it used to crash); it
  is still solved after the load.
- **Record:** the shots.

### F2. Switching screens (auto)

Commits: cfab535a, 3e7221ee, 7f61c08a.

- **Do:** ten times: main menu → Continue → in the game → menu, Quit →
  main menu → Play Intro, skipped. Continue opens the save list: load
  slot 1. Record the last round (30 s covers it).
- **Pass:** no crash, no frozen or torn frame at any switch.
- **Record:** `analyze` of the last round.

## Normal, not failures

- **With Checks on:** a hitch about three times a second (the checked
  frames, 68 to 110 ms), `fps` reading 61 to 63, `gpudiff` of a few
  percent (7 to 9 % in the start room). Stutters are judged with Timings,
  by the `spike` lines.
- **Starting the intro:** the main menu stays still and silent for about
  4.2 s before Play Intro starts (`resload` in the `spike` line), every
  time; × pressed then is lost.
- **The profile build's overlay** covers the top of the screen: the
  menu's hint (O1) among others.
- **The heavy places:** about 58 to 60 fps around the medical bulkhead
  (level 1, squares 17 to 18, 21 to 23, facing north), the door open;
  48 to 57 there and at 14,30 before 2026-12-06. About 57 on level 3, and
  slower standing views there (TODO.md). Those are the places' own weight
  ([PERFORMANCE.md](PERFORMANCE.md), S11 and S13).
- **Sound:** an audio log's voice starts 0.13 to 0.38 s late; about 8 ms
  the first time a music zone's score is read.
- **Look:** no smooth shadows on the map, the menus, the cutscenes and in
  cyberspace; the zoom box is white, not inverted.
- **The game's own:** the on-line help turns itself off past a door early
  in level 1; a lift ride takes 0.4 to 0.7 s; in cyberspace, voxel objects
  split a frame into several scenes.
- **Open items in [TODO.md](TODO.md):** the audio mix, a crash after the
  Vita sleeps (no test puts it to sleep).

## Which tests for which change

`run-auto.py --for-change` reads this table: a row's first words are in its
`FILES`, with the files they stand for.

| changed | tests |
|---|---|
| `src/MacSrc/VitaGpu.c`, the shaders, the 3D renderer, the multicore rasterizer | U3, R1 to R7, P1 to P4, P7, F2 |
| The smooth shadows, `shadows` | U3, R1, R2, R7, R8, P1, P2 |
| The HUD, `hudkeep.c`, the fonts | R2, R3, R7, O11, P5 |
| `src/GameSrc/wrapper.c`, the in-game menu | O1 to O10, O13, O14, S1, S2, S5, I4 |
| `src/GameSrc/setup.c`, the main menu, New Game | U1, U2, N1 to N7, O9 |
| `src/Libraries/INPUT/Source/sdl_events.c`, `src/GameSrc/vitapad.c`, `vitapad_edit.c`, the controls | I1 to I7, N1, N3, O1, O2, O14, P6 |
| Saving, `filecopy.c`, the resource files | S1 to S8, F1, P6 |
| `src/MacSrc/Prefs.c` | O3, O8, O10, I5, R8, P8 |
| Sound, music, audio logs | A1 to A5, N7, O5, P5 |
| Start-up, `src/MacSrc/Shock.c` | U1 to U6 |
| The profile build, `vprof.c` | U3, U4, R7, P1, P8 |
| Code removed or tidied, with nothing meant to change | the quick pass, then the tests of each area it touched |
| The help screen, `olh.c` | O5, O6 |
| Any language string | O5, O6 (and O14 for the controls editor's) |

## Not covered here

- **The PC tests** in `tests/`, each run with `tests/<name>/run.sh`:
  - `alog`: an audio log read whole matches it read in pieces (needs the
    game's DATA);
  - `filecopy`: `file_copy` and `file_replace` byte for byte, and a slot
    kept whole through failed renames and stops;
  - `fix_div`: the hardware-float division against the original, bit for
    bit;
  - `hudkeep`: a kept outlined text against the nine draws (needs
    `GAMESCR.RES`);
  - `rastq`: recorded and replayed draw calls against direct drawing, the
    threads, adding a worker during a job;
  - `resclose`: a failed write is reported (a full card simulated);
  - `resimage`: resources read from memory match those read from the card
    (needs DATA);
  - `respack`: packing in memory gives the same files as in place;
  - `shadelut`: the smooth shadows' colour table.
- **Can't be set off on purpose:** the "object system damaged" warning
  and its No (c42af66c), "Not enough graphics memory for the screen", a
  full card (S8 makes a save fail another way), a worker thread that fails to start
  (77ce7e64, `tests/rastq`).
- **The commits with nothing to see in the game:** the build
  (b6f87d85, afc44ede, 4d0c359d), the docs (6f8c2383 among them) and the
  TODO list, and the
  code taken out without a change in behaviour (00ef14a3, 4ad62175,
  d48521b8, c34fe346), which the quick pass covers.
- **Vita3K:** the fixes for its hangs (7f61c08a, 3e7221ee) are checked on
  the console by U1 and F2; Vita3K's own quirks aren't the console's.
