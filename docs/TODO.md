Controls:
* Add in-game keybinds editor
* Cameras have only 1 axis on movement?
* Cyberspace controls are bad? Could add rear touchscreen controls as option?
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
* TESTING.md, found by the full run of 2026-12-05:
  * S6 can't be done: the game has never allowed a save in cyberspace ("Cannot save games in cyberspace.", can_save_now() in wrapper.c), so the "Save N" without a floor can't be offered there. Rewrite or drop it
  * `TEST bridge` loads with the bridge off: its "force bridge control" lever on the left wall (a double touch, one step forward) turns it on. R4 and P3 should say so, and how to get on it and under it
  * `TEST level3` faces a dark corridor with an invisible mutant: R6 and P4 should say where the translucent things are and how to see them
  * A4, P5 and P7 need a route from `TEST start` through doors into other music zones
  * R5 needs the way out of cyberspace from `TEST cyber`, and P6 a lift to ride (the way out and a lift ride weren't measured)
  * U5 and U6: the system box's OK takes × twice (the first only focuses it); a touch doesn't close it

Features:
* FOV
* Modifications?
* Quick save?

Fixes:
* Audio mixing
* Crash when hibernated Vita?
* Seen with a resource trace (2026-12-03): splshpal.res is never closed (one number held for good)
* In-game menu: after paging with L / R through Load or Save, its title ("Select game to load.", "Select which slot to save game into.") stays drawn over the next pages and the main list, until the menu is closed; the Load page reached with L shows no title. Also without L / R (2026-12-05): × on a save slot, ○ on the keyboard, ○ again: "Type name for savegame and hit ENTER." stays over the main list and the Options page
* In-game menu, Input page (2026-12-05): the 12-letter labels overflow their buttons in every language, their first letter on the button's left border ("Menu Cursor", "Popup Cursor", "Curseur menu", "Menü-Cursor"); wrapper.c's custom_strings says a button fits about 12 characters
* New Game screen (2026-12-05): a 19-letter name (the most the keyboard takes, e.g. 19 "A") is drawn past the Name field and off the screen's right edge
* In-game menu (2026-12-05): after the help screen (△), the MFDs behind the menu stay blank until the menu is closed
* In-game menu, bars (2026-12-05): check their steps. The Double-click bar can't be put back on its default by hand: from 21845, moved and brought back to the centre it read 20695, and seven presses right gave 55188. Its value follows the bar's pixels (sliderbase in wrapper.c), so the default may fall between two steps; see whether the other bars (gamma, volumes, look speeds) have the same gaps
* Profile build (2026-12-05): a `vitactl kill` loses profile.txt's last seconds (about 25 s of lines in U6), so a measurement ended that way comes up short: flush the log more often, or when the app is suspended or closed
* Profile build's overlay (2026-12-05): on single frames it reads fps=0.0 frame=0.00/0.00 ms, and music= jumps (54 %, 0 %) where the log shows normal values
* Start room (save 1, at=1:26.5,21.9 heading 184): walking forward about one square (to y=20.96) turns the view to the ceiling; walking back levels it at once. Seen only with vitactl's input (2026-11-29): check by hand whether the original game does the same

Performance:
* Optional: FPS lock 30 option
* Improve performance (GPU) (ongoing)
* A heavy place not in TESTING.md's list (2026-12-05, `TEST log`): level 1 at about 20.8,19.3 facing north (at=1:20.79,19.25,47@0), by the first keypad door: 39 to 45 fps, render3d 17-19 ms, traverse 11-12 ms, gpupolys 49-69. Slower than the listed heavy places (48 to 57 fps): measure it, then list it as normal or work on it

User interface:
* Optional: "Double-click to..."
* Optional: Revoir l'écran d'aide / tuto
* Main menu, Menu Cursor on (2026-12-05, O8): just after a launch no cursor shows, and the right stick alone doesn't bring it (two tries, 0.8 and 1 s); after a first touch it shows and the stick moves it, there and on the Continue list
* Optional: with Menu Cursor off, a pointer move still moves the menu's focus to the button under the hidden pointer (opanel_hover in wrapper.c): ignore pointer moves while it is hidden? (vitactl's presses nudge the pointer, so its tests jump the focus; see sync-vita's TODO)
