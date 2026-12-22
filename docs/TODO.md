Controls:
* Add in-game keybinds editor
* Cameras have only 1 axis on movement?
* Cyberspace controls are bad? Could add rear touchscreen controls as option? Seen on 2026-12-06 (R5): the left stick pulled back flies forward and pushed up pitches the view; the right stick turns and pitches only in free look (D-pad ↓), else it moves the cursor; a touch held off-centre steers. The exit of `TEST cyber` is too close to the arrival point to fly into at once. Also, the view on arrival isn't always the same: the first four trips of the session faced the tunnel (the yellow block with a red cross up ahead); after trips that pitched and rolled a lot, every arrival came tilted, even after loading `TEST cyber` again (the station view the same). Something of the last trip's orientation outlives a load: check whether the original game does the same
* Gyro controls 2 axes sensitivity options
* Pass on the prefs.txt (all options)
* Refactor keybinds.txt to have the Vita inputs instead of PC keyboard
* Running
* Option: Enable touchscreen = None, Front, Rear, Both
* Cumulative jumps (like Mario), is this normal? (yes)
* The game should use the vita code directly, not translating to a virtual keyboard first
* Optional: SELECT's first press after a load only switches the inventory to its actives page, the second uses the drug (use_drug_hotkey, as the original's "o" key): use it at the first press?

Documentation:
* Bump to 1.0
* Explain the changes from the parent project + screenshots in README
* Add an in-game manual? Use an online guide if possible

Features:
* FOV
* Modifications?
* Quick save?

Fixes:
* Audio mixing
* Crash when hibernated Vita?
* Seen with a resource trace (2026-12-03): splshpal.res is never closed (one number held for good)
* In-game menu, Save page (2026-12-06): after × on a slot then ○ on the keyboard, the line still says "Type name for savegame and hit ENTER." over the slots instead of "Select which slot to save game into." (it goes when the page is left)
* Main menu (2026-12-06, F2): coming back from the game (menu, Quit, Yes), one frame shows the main menu half drawn: a black screen with only "PLAY INTRO". The setup loop (setup.c) clears the screen when its mode changes and calls `journey_draw(draw_stuff)` with `draw_stuff` TRUE, that is part 1: only line 0, without the background; the whole menu comes with a later `journey_draw(0)`. From the parent project (dfe27908c). Not seen after the intro or at launch
* In-game menu (2026-12-05): after the help screen (△), the MFDs behind the menu stay blank until the menu is closed
* In-game menu (2026-12-06): "PAUSED" goes from the view after SELECT's description is hidden, a gamma change or a language change, and stays gone until the menu is closed. wrapper.c redraws the view (`opanel_render_view()` for SELECT and the gamma bar, `render_run()` in `language_dealfunc()`) without setting `redraw_paused`, which `draw_pause_string()` (gameloop.c) waits for, as `opanel_show_help()` does
* In-game menu, bars (2026-12-05): check their steps. The Double-click bar can't be put back on its default by hand: from 21845, moved and brought back to the centre it read 20695, and seven presses right gave 55188. Its value follows the bar's pixels (sliderbase in wrapper.c), so the default may fall between two steps; see whether the other bars (gamma, volumes, look speeds) have the same gaps
* Music volume (2026-12-20): `music-volume` in prefs.txt changes on its own, 72 to 71. A save holds its own volume, as the volume's square over 100, and loading it sets the game's (`load_music_level()`, wrapper.c): the next settings written then keep the save's volume, not the player's. New Game stores it rounded down (setup.c, `QUESTVAR_SET(MUSIC_VOLUME_QVAR, ...)`): 72 becomes 51, read back as 71 (miscqvar.h), so from the code each New Game loses one more. Checked on the Vita: after a load and the menu opened and closed, the test saves in slots 1, 2 and 5 give 72, those in 3, 6 and 7 give 71. From the code, not tried: closing the menu while a log plays would save the volume lowered for the log
* The memory card held up in heavy views (2026-12-20): standing at `TEST hallway`, mostly in full screen, a write of the profiler's log took 35 to 178 s (`logio=`), lines were dropped (`logdrop`), and the VitaSync plugin's file requests timed out. Every stall over 1 s came in seconds where the workers watched for jobs (`wspin` about 90 %, `wsleep` 0); none in some 6000 s with them asleep. Probably the three cores kept busy leave the system's file threads no time, and the same as the 30.8 s freeze that PERFORMANCE.md ("The freeze at quitting") leaves unexplained. Not tried: whether a save, the settings or an audio log wait as long there, and whether the normal build does it

Performance:
* Optional: FPS lock 30 option
* Improve performance (GPU) (ongoing)
* Heavy views at `TEST level3` (2026-12-06), standing: by the lift at about 37.7,26.6 facing 315°, 51 fps full screen (57 paneled), traverse 11.5 ms, render3d 17 ms; at about 29.5,27.8 facing east down the corridor with the view a little up (the ceiling lights), 42.7 fps paneled, traverse 16 ms, render3d 19 ms. Walking the corridor (P4) stays at 53 or more: measure these standing, then list them as normal or work on them
* A heavy place not in TESTING.md's list (2026-12-05, `TEST log`): level 1 at about 20.8,19.3 facing north (at=1:20.79,19.25,47@0), by the first keypad door: 39 to 45 fps, render3d 17-19 ms, traverse 11-12 ms, gpupolys 49-69. Slower than the listed heavy places (48 to 57 fps): measure it, then list it as normal or work on it
* On-line help in the heavy places (2026-12-20): on, as by default, it costs 3 to 5 fps in full screen around the medical bulkhead (`TEST hallway`: 53 to 55 fps at the door against 58.7 with it off), by its search for the object in front of the player (`helpscan`, about 2 ms a frame)

Testing:
* `tests/vita/run-auto.py` runs every (auto) test since 2026-12-22. Not tried yet: the cable pulled during a run, the test saves copied to the Vita, `--install`

User interface:
* Optional: "Double-click to..."
* Optional: Revoir l'écran d'aide / tuto
* Main menu, Menu Curs. on (2026-12-05, O8): just after a launch no cursor shows, and the right stick alone doesn't bring it (two tries, 0.8 and 1 s); after a first touch it shows and the stick moves it, there and on the Continue list
