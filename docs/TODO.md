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

Documentation:
* Bump to 1.0
* Explain the changes from the parent project + screenshots in README

Features:
* FOV
* Modifications?
* Quick save?

Fixes:
* Audio mixing
* Crash when hibernated Vita?
* Seen with a resource trace (2026-12-03): load_savegame_names() calls ResCloseFile() even when ResOpenFile() failed (a negative number, read out of bounds); splshpal.res is never closed (one number held for good)
* In-game menu: after paging with L / R through Load or Save, its title ("Select game to load.", "Select which slot to save game into.") stays drawn over the next pages and the main list, until the menu is closed; the Load page reached with L shows no title
* Start room (save 1, at=1:26.5,21.9 heading 184): walking forward about one square (to y=20.96) turns the view to the ceiling; walking back levels it at once. Seen only with vitactl's input (2026-11-29): check by hand whether the original game does the same

Performance:
* Optional: FPS lock 30 option
* Improve performance (GPU) (ongoing)

User interface:
* Optional: "Double-click to..."
* Optional: Revoir l'écran d'aide / tuto
* Optional: with Menu Cursor off, a pointer move still moves the menu's focus to the button under the hidden pointer (opanel_hover in wrapper.c): ignore pointer moves while it is hidden? (vitactl's presses nudge the pointer, so its tests jump the focus; see sync-vita's TODO)
