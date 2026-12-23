Controls:
* Add in-game keybinds editor
* Cameras have only 1 axis on movement?
* Cyberspace: rear touch steering as an option? (the pad is twin-stick since 681a100b: KEYMAPS.md, Cyberspace)
* Cyberspace: the view on arrival isn't always the same. Seen on 2026-12-06 (R5): the first four trips of the session faced the tunnel (the yellow block with a red cross up ahead); after trips that pitched and rolled a lot, every arrival came tilted, even after loading `TEST cyber` again (the station view the same). Something of the last trip's orientation outlives a load: check whether the original game does the same
* Gyro controls 2 axes sensitivity options
* Pass on the prefs.txt (all options)
* Refactor keybinds.txt to have the Vita inputs instead of PC keyboard
* Running
* Option: Enable touchscreen = None, Front, Rear, Both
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
* On-foot controls leak into cyberspace: the buttons that keep their on-foot keys there still act on the body's game. Seen on 2026-12-23: Berserk could be applied in cyberspace. SELECT (use drug, `o`) applied it, with no check for cyberspace in the game's code; it does nothing there now. Still to check, each in cyberspace: the rear touch's MFD swipes, and taps on the inventory. Checked on 2026-12-23: △ picks the next combat software and □ uses at the centre, both the game's own cyberspace meanings; D-pad ↑ now thrusts; ×, ○ and SELECT now do nothing (○ set the body's posture, which flight doesn't use). Compare with the original game, and give those buttons nothing (or a cyberspace use) where it doesn't allow them

Performance:
* Optional: FPS lock 30 option
* Improve performance (GPU) (ongoing)
* Heavy views at `TEST level3` (2026-12-06), standing: by the lift at about 37.7,26.6 facing 315°, 51 fps full screen (57 paneled), traverse 11.5 ms, render3d 17 ms; at about 29.5,27.8 facing east down the corridor with the view a little up (the ceiling lights), 42.7 fps paneled, traverse 16 ms, render3d 19 ms. Walking the corridor (P4) stays at 53 or more: measure these standing, then list them as normal or work on them
* A heavy place not in TESTING.md's list (2026-12-05, `TEST log`): level 1 at about 20.8,19.3 facing north (at=1:20.79,19.25,47@0), by the first keypad door: 39 to 45 fps, render3d 17-19 ms, traverse 11-12 ms, gpupolys 49-69. Slower than the listed heavy places (48 to 57 fps): measure it, then list it as normal or work on it
* On-line help in the heavy places (2026-12-20): on, as by default, it costs 3 to 5 fps in full screen around the medical bulkhead (`TEST hallway`: 53 to 55 fps at the door against 58.7 with it off), by its search for the object in front of the player (`helpscan`, about 2 ms a frame)

Testing:
* `tests/vita/run-auto.py` runs every (auto) test since 2026-12-22. Not tried yet: the cable pulled during a run, the test saves copied to the Vita, `--install`
* `vitactl shot` went stale (2026-12-22): with `vitactl watch` running since 12:09, by 15:20 a shot showed the screen 1 to 1.6 s late on still screens (a recording, the same capture, showed a press answered in 96 ms). The runner read the menus' focus one press behind, went one step too far (× on Continue played the intro, × on slot 8 hit slot 1), and S1, S2 failed; `watch stop` and `start` cured it. run-auto.py could restart the watch it didn't start, or check a shot's age, before a run

User interface:
* Optional: "Double-click to..."
* Optional: Revoir l'écran d'aide / tuto
