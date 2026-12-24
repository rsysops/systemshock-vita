#!/usr/bin/env python3
"""Checks on the PC what run-auto.py relies on to read the Vita's screen and
files: the readers of drive.py, against captures of an earlier run whose
content is known.

  tests/vita/readers_test.py [CAPTURES] [SAVE]

CAPTURES: the full run of 2026-12-05 (default docs/profiles-2026-12-05, kept
out of git). SAVE: a save or CurrentGame.dat, to read its name.
"""
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image, ImageDraw            # noqa: E402

import drive            # noqa: E402

failed = 0


def check(what, got, want):
    global failed
    ok = got == want
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} {what}: {got}" + ("" if ok else f", expected {want}"))


def main():
    folder = sys.argv[1] if len(sys.argv) > 1 else os.path.join(drive.ROOT, "docs", "profiles-2026-12-05")
    if not os.path.isdir(folder):
        print(f"no captures in {folder}", file=sys.stderr)
        return 2

    def pic(name):
        return drive.picture(os.path.join(folder, name))

    # Each reader on its own screen, and on screens it must not take for it.
    lists = {"quick-pass/34-s2-slot8.png": ("save", 8), "quick-pass/31-o2-load.png": ("load", 1),
             "23-s5-circle.png": ("load", 8), "24-s5-no.png": ("load", 8)}
    for name, (page, slot) in lists.items():
        check(name + " list, slot", (drive.list_page(pic(name)), drive.selected_slot(pic(name))), (page, slot))
    main_list = {"21-menu-state.png": "save", "67-focus.png": "load", "quick-pass/26-o2-back-main.png": "options"}
    for name, cell in main_list.items():
        check(name + " focus", drive.focused_cell(pic(name)), cell)
    check("22-s5-question.png question", drive.question_focus(pic("22-s5-question.png")), "no")
    entries = {"02-a3-mainmenu.png": "intro", "n1-1.png": "new", "n1-2.png": "credits", "n1-3.png": "continue"}
    for name, entry in entries.items():
        check(name + " main menu", drive.main_menu_focus(pic(name)), entry)
    keyboards = ("n4-kb.png", "quick-pass/43-s2-kb3.png")
    for name in keyboards:
        check(name + " keyboard", drive.keyboard_open(pic(name)), True)

    others = {"129-o3-options.png", "130-o3-audio.png", "quick-pass/22-o1-bar-grabbed.png",
              "03-a3-loaded.png", "144-home.png", "quick-pass/00-bubble.png", "22-s5-question.png",
              *lists, *main_list, *entries, *keyboards}
    for what, reader, own in (
            ("list page", drive.list_page, lists), ("main list", drive.focused_cell, main_list),
            ("question", drive.question_focus, {"22-s5-question.png"}),
            ("main menu", drive.main_menu_focus, entries), ("keyboard", drive.keyboard_open, keyboards)):
        wrong = sorted(n for n in others - set(own) if reader(pic(n)))
        check(f"{what} on other screens", wrong, [])

    for name in ("144-home.png", "16-u4-killed.png", "quick-pass/00-home.png", "01-u4-bubbles.png"):
        for app, near in (("profile", (710, 130)), ("game", (140, 286))):
            at = drive.find_bubble(pic(name), app)
            check(f"{name} {app} bubble", bool(at) and abs(at[0] - near[0]) < 30 and abs(at[1] - near[1]) < 30, True)
    check("no bubble on LiveArea's page", drive.find_bubble(pic("quick-pass/00-bubble.png")), None)
    check("the same page twice", drive.differs(pic("23-s5-circle.png").crop((250, 370, 710, 544)),
                                               pic("24-s5-no.png").crop((250, 370, 710, 544))), 0.0)

    # A text compared by its own pixels: the same words over another view, or other words.
    def on(back, words, ink):
        im = Image.new("RGB", (300, 60))
        im.putdata([back((x * 7 + y * 13) % 40) for y in range(60) for x in range(300)])
        draw = ImageDraw.Draw(im)
        draw.fontmode = "1"         # hard edges, as the game's fonts
        for i, word in enumerate(words):
            draw.text((10 + 90 * i, 20), word, fill=ink, font_size=20)
        return im

    dark, blue = (lambda v: (v // 2, v // 2, v)), (lambda v: (60 + v, 60 + v, 120 + v))
    for ink, colour in (("hint", (104, 180, 40)), ("help", (240, 20, 36)), ("target", (150, 200, 40)),
                        ("editor", (101, 179, 39))):
        first = on(dark, ("Help", "Music", "Info"), colour)
        if ink != "editor":         # which is on a plain green
            check(f"{ink}: the same words over another view", drive.same_ink(first, on(blue, ("Help", "Music", "Info"), colour), ink), True)
        check(f"{ink}: another word", drive.same_ink(first, on(dark, ("Prof.", "Music", "Info"), colour), ink), False)

    # The log, fed in pieces cut anywhere, as it is read while the game runs.
    with open(os.path.join(folder, "profile-final.txt"), encoding="utf-8") as f:
        text = f.read()
    whole, pieces = drive.Log(), drive.Log()
    whole.feed(text)
    for i in range(0, len(text), 99991):
        pieces.feed(text[i:i + 99991])
    check("log in pieces", [r.raw for r in pieces.lines] == [r.raw for r in whole.lines], True)
    check("log's sessions", len(whole.heads), 10)
    seconds = whole.seconds()
    check("log's screens", sorted({r.mode for r in seconds}), ["0", "1", "4", "6"])
    by_t = {r["t"]: r for r in seconds[:1000]}
    check("in the menu at t=151", (by_t["151"].paused, by_t["151"].playing), (True, False))
    check("playing at t=203", (by_t["203"].paused, by_t["203"].playing), (False, True))
    check("place at t=203", by_t["203"].place, ("1", 30.5, 22.62, 270.0))
    check("main menu at t=20", (by_t["20"].in_game, by_t["20"].place), (False, None))
    check("cyberspace seen", any(r.place and r.place[0] == "14c" for r in seconds), True)

    import importlib.util
    spec = importlib.util.spec_from_file_location("run_auto", os.path.join(drive.HERE, "run-auto.py"))
    auto = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(auto)
    check("U3 on the last session", auto.gpu_startup(whole.heads[-1]), [])
    broken = [whole.heads[-1][0], whole.heads[-1][1].replace("under=0", "under=3")]
    check("U3 on a wrong one", len(auto.gpu_startup(broken)), 1)
    ids = [t for t, _ in auto.catalogue()]
    check("quick pass in the catalogue", [t for t in auto.QUICK if t not in ids], [])
    check("by hand and semi left out", [t for t in ("U5", "U6", "S7", "S8", "R8", "I3", "S4") if t in ids], [])

    check("settings read", drive.read_prefs(os.path.join(folder, "prefs-o3.txt")).get("gamma"), "29")
    if len(sys.argv) > 2:
        print(f"     {sys.argv[2]} holds: {drive.save_name(sys.argv[2])!r}")
    print(f"{failed} failed" if failed else "all passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
