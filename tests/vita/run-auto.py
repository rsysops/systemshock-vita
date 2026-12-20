#!/usr/bin/env python3
"""Runs the (auto) tests of docs/TESTING.md on the Vita, through vitactl, and
writes a report: what passed, what failed, what to look at.

  tests/vita/run-auto.py [--quick | --only O1,S3] [--dest DIR] [--install]
  tests/vita/run-auto.py --approve DIR [--only O1,O6]
  tests/vita/run-auto.py --list

  --quick        the quick pass only (docs/TESTING.md, "Quick pass")
  --only IDS     these tests only, comma-separated
  --dest DIR     where the shots, the recordings and the report go
                 (default /tmp/systemshock-tests-DATE-TIME)
  --install      first build the profile build and, once you say yes, copy it
                 over the installed one
  --approve DIR  make that run's pictures the references the next runs are
                 compared with. Look at them first, in its report.html
  --list         list the tests, and stop

Results: pass, FAIL, look (a picture for you to judge: no reference yet, or a
figure under the expected one), skipped, and not automated yet.

On the Vita: the profile build installed, its bubble on one of the home
screen's first three pages (not in a folder), no other game open, the VitaSync
plugin running, the cable in. vitactl.py is found
in .claude/vita-testing.md (VITACTL=) or the VITACTL environment variable.
Needs Pillow and ffmpeg.

Nothing on the Vita is deleted. Games are saved to slot 8 only; prefs.txt and
every save are copied to DIR/before first, and the run stops if a save in
slots 1 to 7 changes.

The tests load the saves of tests/vita/saves/ from slots 1 to 7. Those not on
the Vita are copied there once you say yes (else the tests that load them are
skipped), and your own saves are put back at the end, once you say yes again.
"""
import argparse
import datetime
import html
import json
import os
import re
import signal
import statistics
import subprocess
import sys
import time

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drive                                            # noqa: E402
from drive import HERE, ROOT, Refused, Stop, Vita       # noqa: E402

PASS, FAIL, LOOK, SKIP, LATER = "pass", "FAIL", "look", "skipped", "not automated yet"
NOT_RUN = "not run"
REFS = os.path.join(HERE, "refs")
QUICK = ("U1", "U3", "N3", "N5", "O1", "O2", "S2", "S3", "R1", "R7", "P1", "A1", "F2")
SAME = 0.005            # two pictures are the same under this share of changed pixels
RUN = {}                # test ID: the function that plays it


def test(tid, slots=()):
    """Registers the function that plays a test: it takes the Run, and
    returns (result, what was measured). slots: the test saves it loads."""
    def deco(fn):
        fn.slots = slots
        RUN[tid] = fn
        return fn
    return deco


def catalogue():
    """The (auto) tests, in docs/TESTING.md's order: [(ID, title)]."""
    with open(os.path.join(ROOT, "docs", "TESTING.md"), encoding="utf-8") as f:
        text = f.read()
    found = []
    for line in text.splitlines():
        m = re.match(r"### ([A-Z]\d+)\. (.+?) \(auto\b", line)
        if m:
            found.append((m[1], m[2]))
        elif (m := re.match(r"\| (P[1-4]) \| (.+?)[,:]? ", line)) and m[1] not in dict(found):
            place = re.match(r"\| P\d \| (`TEST \w+`)", line)
            if place:
                found.append((m[1], "Speed at " + place[1].strip("`")))
    return found


class Run:
    """One run: the Vita, the results folder, the pictures taken."""

    def __init__(self, vita, dest, quick=False):
        self.vita, self.dest, self.quick = vita, dest, quick
        self.tid = ""
        self.pictures = []          # {test, name, shot, box, result}

    def picture(self, name, box, shot=None, moving=False):
        """Takes a shot (or uses one) and compares its part in box with the
        approved one: True, False, or None without a reference. moving: never
        twice the same (the view after a walk), so always for you to judge."""
        path, im = shot or self.vita.shot(f"{self.tid.lower()}-{name}")
        same, ref = None, os.path.join(REFS, f"{self.tid}-{name}.png")
        if not moving and os.path.exists(ref):
            same = drive.differs(drive.picture(ref), im.crop(box)) < SAME
        self.pictures.append({"test": self.tid, "name": name, "box": list(box), "same": same, "moving": moving,
                              "shot": os.path.relpath(path, self.dest)})
        return same

    def judge_pictures(self):
        """The result of a test judged by its pictures."""
        mine = [p for p in self.pictures if p["test"] == self.tid]
        changed = [p["name"] for p in mine if p["same"] is False]
        new = [p["name"] for p in mine if p["same"] is None and not p["moving"]]
        moving = [p["name"] for p in mine if p["moving"]]
        if changed:
            return LOOK, f"not as the approved picture: {', '.join(changed)}"
        if new or not mine:
            return LOOK, f"no approved picture yet: {', '.join(new) or 'none taken'}"
        if moving:
            return LOOK, f"never twice the same picture, to judge each time: {', '.join(moving)}"
        return PASS, f"{len(mine)} pictures as approved"

    def verdict(self, bad, note):
        """What was checked by the script first, then the pictures."""
        if bad:
            return FAIL, "; ".join(bad) + f" ({note})"
        if not any(p["test"] == self.tid for p in self.pictures):
            return PASS, note
        result, pictures = self.judge_pictures()
        return result, f"{note}; {pictures}"


PANEL = (250, 370, 710, 544)        # the in-game menu, in the middle panel
VIEW = (80, 140, 900, 360)          # the 3D view, paneled, under the overlay
BARS = (250, 440, 710, 544)         # the same, under the message line and the first row
WALK = os.path.join(ROOT, "docs", "runs", "p7-walk.txt")


# ---- U: start-up ----

@test("U1")
def u1(run):
    vita, bad = run.vita, []
    vita.quit()
    took, film = vita.launch(record="u1-launch")
    parts = drive.bright_parts(drive.brightness(film))
    logos = [(a, b) for a, b in parts[1:] if b - a >= 2 and b < took]
    if len(logos) != 3:
        bad.append(f"{len(logos)} logos seen between black screens, not 3")
    for name, (a, b) in zip(("logo-1", "logo-2", "logo-3"), logos):
        run.picture(name, (0, drive.OVERLAY_H, 960, 544), vita.frame(film, (a + b) / 2, "u1-" + name))
    if took > 30:
        bad.append("the main menu is late (about 20 s expected)")
    return run.verdict(bad, f"main menu {took:.1f} s after the touch on Start, black after each logo")


def gpu_startup(head):
    """U3 on a session's first lines: what is wrong in them."""
    bad = []
    if len(head) < 2:
        return ["no gpu: line"]
    if "mismatches=0/" not in head[0]:
        bad.append(head[0])
    want = ("gpu: ready", "index_check mismatches=0/256", "textures=on",
            "texture_check plain=0 table=0 light=0 wrap=0",
            "colour_check red=0 green=0 blue=0", "tluc=on:",
            "tluc_check under=0 twice=0 kept=0 mixed=0", "tlucbm=on",
            "tlucbm_check opaque=0 trans=0 table=0 twice=0", "side=on",
            "display_check lit=0 mismatch=0 unmarked=0")
    return bad + [f"not \"{w}\"" for w in want if w not in head[1]]


@test("U3")
def u3(run):
    log = run.vita.log_read()
    if not log.heads:
        return FAIL, "no session began in profile.txt during the run"
    bad = gpu_startup(log.heads[-1])
    return (FAIL, "; ".join(bad)) if bad else (PASS, log.heads[-1][1])


@test("U4", slots=(1,))
def u4(run):
    vita, bad = run.vita, []
    vita.quit()
    for app in ("game", "profile"):
        if not vita.home(app):
            bad.append(f"no {drive.APPS[app]} bubble")
    vita.launch()
    vita.load(1)
    if not drive.profile_shown(vita.shot("u4-overlay")[1]):
        bad.append("the overlay's figures don't show")
    was = {k: vita.prefs()[k] for k in ("profile", "profile-variants")}
    plain = None
    try:
        for checks, variants in (("checks", "alternate"), ("timings", "one")):
            vita.setting("profile", checks)
            vita.setting("profile-variants", variants)
            page = vita.menu_page("profiler")
            vita.close_menu()
            time.sleep(1.5)
            since = vita.mark()
            time.sleep(65)
            rows = [r for r in vita.log_read().seconds(since) if r.playing]
            seconds = float(rows[-1]["t"]) - float(rows[0]["t"])
            if abs(seconds - (len(rows) - 1)) > 2:
                bad.append(f"{checks}: {len(rows)} lines in {seconds:.0f} s")
            if {r["checks"] for r in rows} != {"1" if checks == "checks" else "0"}:
                bad.append(f"{checks}: checks={'/'.join(sorted({r['checks'] for r in rows}))}")
            runs = [[rows[0]["var"], 0]]
            for r in rows:
                if r["var"] != runs[-1][0]:
                    runs.append([r["var"], 0])
                runs[-1][1] += 1
            if variants == "one" and len(runs) != 1:
                bad.append("one: the variant changes")
            # the first and the last stretch are cut by the minute's ends
            if variants == "alternate" and (len(runs) < 3 or {v for v, _ in runs} != {"0", "1"}
                                            or any(not 18 <= n <= 22 for _, n in runs[1:-1])):
                bad.append("alternate: " + " ".join(f"var={v} for {n} s" for v, n in runs))
            plain = page
        named = [r for r in vita.log_read().spikes() if "notes=" in r.raw]
        if vita.log.spikes() and not named:
            bad.append("no spike line names its longest pieces")
        vita.relaunch()
        now = vita.prefs()
        if (now["profile"], now["profile-variants"]) != ("timings", "one"):
            bad.append(f"after the relaunch: profile={now['profile']}, profile-variants={now['profile-variants']}")
        vita.load(1)
        if drive.differs(vita.menu_page("profiler")[1].crop(PANEL), plain[1].crop(PANEL)) > SAME:
            bad.append("after the relaunch, the Profiler page isn't as it was left")
    finally:
        for k, v in was.items():
            vita.setting(k, v)
    return run.verdict(bad, "two bubbles, checks and alternate for a minute, timings and one for another, "
                            "kept after a relaunch")


# ---- N: main menu and New Game ----

NAME_FIELD = (20, 150, 840, 220)    # the keyboard's text


def new_game(run):
    """New Game from the main menu, which opens the name's keyboard first."""
    vita = run.vita
    at_main_menu(vita)
    vita.main_to("new")
    vita.press("CROSS", settle=1.5)
    shot = vita.keyboard_shot("new-game")
    if not drive.keyboard_open(shot[1]):
        raise RuntimeError("New Game didn't open the keyboard")
    return shot


def confirm_name(run, what):
    """Enter on the name's keyboard; what is wrong on the screen behind."""
    vita = run.vita
    vita.type("\n")
    time.sleep(1.5)
    shot = vita.shot(what)
    if drive.keyboard_open(shot[1]):
        raise RuntimeError("confirming the keyboard opened it again")
    at = drive.new_game_focus(shot[1])
    return shot, [] if at == "name" else [f"the focus is on {at} after the keyboard, not on Name"]


def at_main_menu(vita):
    if vita.wait_for(lambda r: True, "line in the log").in_game:
        vita.to_main_menu()


@test("N2")
def n2(run):
    """START leaves the credits on a whole page only; while a page fills up
    it goes to the next line, as in the original game."""
    vita = run.vita
    at_main_menu(vita)
    vita.main_to("credits")
    vita.press("CROSS", settle=2)
    if drive.main_menu_focus(vita.shot("n2-credits")[1]):
        return FAIL, "x on Credits stays on the main menu"
    for i in range(1, 6):
        vita.press("START", settle=1.5)
        if drive.main_menu_focus(vita.shot("n2-after-start")[1]):
            return PASS, f"back on the main menu after START ({i} of them: one on a page not whole yet only ends a pause)"
    return FAIL, "the main menu isn't back after START five times"


@test("N3")
def n3(run):
    vita = run.vita
    new_game(run)
    vita.clear_field()
    vita.type("tester")
    time.sleep(1)                       # the last key's pop-up goes
    typed = vita.shot("n3-typed")[1].crop(NAME_FIELD)
    after, bad = confirm_name(run, "n3-confirmed")
    run.picture("name", (140, 124, 840, 176), after)
    vita.press("DOWN")
    vita.press("LEFT")
    changed = vita.shot("n3-difficulty")
    if drive.new_game_focus(changed[1]) != "combat":
        bad.append("down from Name isn't Combat")
    levels = (40, 250, 920, 490)
    if drive.differs(after[1].crop(levels), changed[1].crop(levels)) < 0.002:
        bad.append("left didn't change the difficulty")
    vita.press("CIRCLE", settle=1)
    again = new_game(run)
    if drive.differs(again[1].crop(NAME_FIELD), typed) > 0.01:
        bad.append("the keyboard doesn't open on the last name typed")
    bad += confirm_name(run, "n3-again")[1]
    vita.press("DOWN")                          # the focus as in "changed"
    if drive.differs(vita.shot("n3-kept")[1].crop(levels), changed[1].crop(levels)) > SAME:
        bad.append("the difficulties weren't kept")
    vita.press("UP")
    vita.press("CROSS", settle=1.5)
    again = vita.keyboard_shot("n3-on-name")
    if not drive.keyboard_open(again[1]):
        bad.append("x on Name doesn't open the keyboard")
    elif drive.differs(again[1].crop(NAME_FIELD), typed) > 0.01:
        bad.append("x on Name doesn't open the keyboard on the last name typed")
    return run.verdict(bad, "focus, difficulties and keyboard followed")


@test("N5")
def n5(run):
    vita = run.vita
    new_game(run)
    vita.clear_field()
    vita.type("tester")                         # an empty name isn't taken
    confirm_name(run, "n5-name")
    vita.press("DOWN")
    if drive.new_game_focus(vita.shot("n5-focus")[1]) != "combat":
        raise Refused("the focus isn't on a difficulty")
    since = vita.mark()
    vita.press("START")
    end = time.time() + 40                      # it opens on the help screen
    while not drive.help_screen(vita.shot("n5-started")[1]):
        if time.time() > end:
            return FAIL, "no help screen of a new game 40 s after START"
        time.sleep(1)
    vita.press("CROSS", settle=1)
    row = vita.wait_for(lambda r: r.playing, "new game", 20, since)
    level, x, y, _ = row.place
    ok = level == "1" and abs(x - 30.5) < 1 and abs(y - 22.6) < 1
    return (PASS if ok else FAIL), f"in the game at {row['at']}, after its help screen"


@test("N7")
def n7(run):
    vita, back, film = run.vita, [], None
    at_main_menu(vita)
    vita.ensure_watch(audio=True)
    for i in range(5):
        vita.main_to("intro")
        wait = vita.recording("n7-intro", 14) if i == 4 else None
        since = vita.mark()
        vita.press("CROSS", settle=0)
        vita.wait_for(lambda r: r.mode == drive.INTRO, "intro", 15, since)
        time.sleep(9)
        since = vita.mark()
        vita.press("CROSS", settle=0)
        began = time.time()
        vita.wait_for(lambda r: r.mode == drive.MENU, "main menu after the intro", 15, since)
        back.append(time.time() - began)
        film = wait and wait()
    note = f"five intros, back on the main menu in {max(back):.1f} s at most (with up to 1 s of the log's delay)"
    if max(back) > 3.2:
        return FAIL, note
    return LOOK, note + f". Is the sound in time with the picture? Play {os.path.basename(film)}"


# ---- O: the in-game menu ----

def pages(run):
    """The main list, then each page that isn't a list of saves, opened from it."""
    vita, shots = run.vita, {}
    vita.open_menu()
    shots["main list"] = vita.shot("main-list")
    for page in ("audio", "input", "options", "profiler"):
        shots[page] = vita.menu_page(page)
    return shots


@test("O1", slots=(1,))
def o1(run):
    vita, bad = run.vita, []
    vita.load(1)
    shots = pages(run)
    for page in ("options", "profiler"):
        if drive.lit_cell(shots[page][1]) != 0:
            bad.append(f"{page} doesn't open on its first button")
    for page, shot in shots.items():
        run.picture(page.replace(" ", "-"), PANEL, shot)
    _, plain = vita.menu_page("audio")
    vita.press("CROSS")
    held = vita.shot("o1-bar-held")
    run.picture("bar-held", PANEL, held)
    if drive.differs(held[1].crop(PANEL), plain.crop(PANEL)) == 0:
        bad.append("a bar taken with x looks the same")
    vita.press("LEFT")
    if drive.differs(vita.shot("o1-bar-left")[1].crop(PANEL), held[1].crop(PANEL)) == 0:
        bad.append("left doesn't move a bar taken with x")
    vita.press("RIGHT")
    vita.press("CROSS")
    vita.close_menu()
    return run.verdict(bad, "main list and four pages, a bar moved left and back")


@test("O2", slots=(1, 2))
def o2(run):
    vita, bad = run.vita, []
    start = vita.load(1)
    vita.menu_page("options")
    vita.press("CIRCLE", settle=0.8)
    at = drive.focused_cell(vita.shot("o2-back")[1])
    if at != "options":
        bad.append(f"back from Options, the focus is on {at}")
    since = vita.mark()
    vita.press("CIRCLE", settle=1)
    vita.wait_for(lambda r: r.playing, "closed menu after circle", 10, since + 1)

    shots = pages(run)
    order = ["input", "options", "profiler", "save", "load", "audio"]
    for button, want in (("R", order), ("L", order[-2::-1] + ["audio"])):
        vita.menu_page("audio")
        seen = []
        for _ in want:
            vita.press(button, settle=0.8)
            im = vita.shot("o2-" + button)[1]
            seen.append(drive.list_page(im) or next(
                (p for p in ("audio", "input", "options", "profiler")
                 if drive.differs(im.crop(PANEL), shots[p][1].crop(PANEL)) < SAME), "?"))
        if seen != want:
            bad.append(f"{button} goes through {' '.join(seen)}")

    vita.slot_to("load", 2)
    vita.press("CROSS", settle=0.8)
    if drive.question_focus(vita.shot("o2-question")[1]) != "no":
        bad.append("no question on a slot")
    since = vita.mark()
    vita.press("START", settle=1)
    row = vita.wait_for(lambda r: r.playing, "closed menu after START", 10, since + 1)
    if abs(row.place[1] - start.place[1]) + abs(row.place[2] - start.place[2]) > 0.5:
        bad.append(f"START on the question moved the player to {row['at']}")
    return run.verdict(bad, "back, close, L and R through six pages, START on a question")


@test("O3", slots=(1,))
def o3(run):
    vita, bad = run.vita, []
    vita.load(1)
    before = vita.prefs()
    for page, at in (("options", (480, 462)), ("audio", (624, 418))):
        _, want = vita.menu_page(page)
        vita.open_menu()
        vita.touch(*at, settle=1)
        _, im = vita.shot("o3-touched-" + page)
        if drive.focused_cell(im):
            bad.append(f"a touch doesn't open {page}")
        elif drive.differs(im.crop(BARS), want.crop(BARS)) > 0.001:
            bad.append(f"{page} opened by touch isn't as opened with x")
        vita.close_menu()
        time.sleep(2)
    now = vita.prefs()
    for key in ("gamma", "music-volume"):
        if now[key] != before[key]:
            bad.append(f"{key} went from {before[key]} to {now[key]}")
    return run.verdict(bad, f"touch opens the pages; gamma {now['gamma']}, music-volume {now['music-volume']}, not moved")


def cursor(vita, name):
    """Whether the right stick moves something on the main list: the share of
    the picture that changes. A touch on no button first, as it shows then."""
    vita.open_menu()
    vita.touch(624, 506)
    still = vita.shot(name)[1].crop(PANEL)
    vita.ctl("stick", "R", 40, 60, 250)
    time.sleep(0.5)
    return drive.differs(still, vita.shot(name + "-moved")[1].crop(PANEL))


@test("O8", slots=(1,))
def o8(run):
    vita, bad = run.vita, []
    keys = ("music", "popup-cursors", "vita-cursor", "autoplay-logs")
    vita.load(1)
    was = {k: vita.prefs()[k] for k in keys}
    other = {k: "no" if v == "yes" else "yes" for k, v in was.items()}

    def look(want, when):
        """Launches again: the settings, their pages, the music, the cursor."""
        for k, v in want.items():
            vita.setting(k, v)
        vita.relaunch()
        now = vita.prefs("prefs-o8.txt")
        bad.extend(f"{when}: {k} is {now[k]}, not {v}" for k, v in want.items() if now[k] != v)
        silent = want["music"] == "no"
        time.sleep(4)
        rows = [vita.log_read().last]
        vita.load(1)
        time.sleep(4)
        rows.append(vita.log_read().last)
        for row, where in zip(rows, ("main menu", "game")):
            if (row.num("music") < 3) != silent:
                bad.append(f"{when}: music {want['music']}, but music={row['music']} in the {where}")
        shots = {p: vita.menu_page(p)[1].crop(PANEL) for p in ("input", "options")}
        moved = cursor(vita, "o8-cursor")
        if (moved > 0.002) != (want["vita-cursor"] == "yes"):
            bad.append(f"{when}: menu cursor {want['vita-cursor']}, but {moved:.1%} of the menu moves with the stick")
        vita.close_menu()
        return shots

    try:
        first = {p: vita.menu_page(p)[1].crop(PANEL) for p in ("input", "options")}
        changed = look(other, "changed")
        for p in first:
            if drive.differs(first[p], changed[p]) < 0.001:
                bad.append(f"changed: the {p} page shows no change")
        again = look(was, "put back")
        for p in first:
            if drive.differs(first[p], again[p]) > 0.001:
                bad.append(f"put back: the {p} page isn't as before")
    finally:
        for k, v in was.items():
            vita.setting(k, v)
    return run.verdict(bad, "music, popup cursors, menu cursor and log autoplay changed, then put back: "
                            "kept after each relaunch")


@test("O9", slots=(1,))
def o9(run):
    vita, bad = run.vita, []
    vita.load(1)
    vita.open_menu()
    want = vita.shot("o9-menu")[1].crop(PANEL)
    vita.to_main_menu()
    if not drive.main_menu_focus(vita.shot("o9-main-menu")[1]):
        bad.append("Quit doesn't show the main menu")
    result, note = n5(run)
    if result != PASS:
        return result, note
    vita.open_menu()
    differ = drive.differs(want, vita.shot("o9-new-game")[1].crop(PANEL))
    if differ > 0.001:
        bad.append(f"the new game's menu isn't as in TEST start ({differ:.1%}): a stray cursor?")
    vita.close_menu()
    return run.verdict(bad, "Quit to the main menu; in the new game, the menu as in TEST start")


@test("O10", slots=(1,))
def o10(run):
    """The dates are read to the minute: a minute between each step."""
    vita, bad = run.vita, []

    def date():
        return vita.listing()["prefs.txt"][1]

    vita.load(1)
    was = vita.prefs()["popup-cursors"]
    dates = [date()]
    time.sleep(61)
    vita.menu_page("options")
    vita.close_menu()
    time.sleep(3)
    dates.append(date())
    if dates[1] != dates[0]:
        bad.append("written with nothing changed")
    try:
        time.sleep(max(0, 61 - 10))
        vita.setting("popup-cursors", "no" if was == "yes" else "yes")
        dates.append(date())
        if dates[2] == dates[1]:
            bad.append("the date doesn't change with a setting")
    finally:
        vita.setting("popup-cursors", was)
    return run.verdict(bad, f"dated {dates[0]}; menu opened and closed: {dates[1]}; a setting changed: {dates[2]}")


# ---- S: saving and loading ----

SLOT8 = "savgam07.dat"


def slot8(vita):
    """Slot 8's date and size, and its name."""
    there = vita.listing().get(SLOT8)
    return there, drive.save_name(vita.pull(f"{drive.DATA}/{SLOT8}", "slot8.dat")) if there else None


def confirm_save(run, name):
    """Types a name on the save's keyboard and Enter; waits for the game. The
    first line of the log's after it."""
    vita = run.vita
    vita.clear_field()
    vita.type(name)
    since = vita.mark()
    vita.type("\n")
    vita.wait_for(lambda r: r.playing, "game after the save", 30, since)
    time.sleep(1.5)
    return since


def confirm_offered(run):
    """Enter on the save's keyboard as it opened; slot 8's name after it."""
    vita = run.vita
    since = vita.mark()
    vita.type("\n")
    vita.wait_for(lambda r: r.playing, "game after the save", 30, since)
    time.sleep(1.5)
    return slot8(vita)[1]


@test("S1", slots=(1, 2, 3, 4, 5, 6, 7))
def s1(run):
    vita, bad, names = run.vita, [], []
    vita.load(1)
    was = vita.setting("save-template", "yes")
    word = r"(?:save|sauvegarde|spielstand) (\d+)"

    def highest():
        there = (drive.save_name(vita.pull(f"{drive.DATA}/{n}", "a-save.dat"))
                 for n in vita.listing() if re.fullmatch(r"savgam\d\d\.dat", n))
        return max((int(m[1]) for n in there if (m := re.match(word, n or "", re.I))), default=0)

    try:
        for _ in range(2):
            number = highest() + 1
            vita.save_keyboard()
            names.append(confirm_offered(run))
            if not re.fullmatch(word.replace(r"(\d+)", str(number)) + r" \(.+\)", names[-1] or "", re.I):
                bad.append(f"{names[-1]!r} offered, not \"Save {number} (floor)\"")
        vita.setting("save-template", "no")
        vita.save_keyboard()
        names.append(confirm_offered(run))
        if names[-1] != names[-2]:
            bad.append(f"template off: {names[-1]!r} offered, not the slot's name {names[-2]!r}")
    finally:
        vita.setting("save-template", was)
    return run.verdict(bad, "offered: " + ", ".join(map(repr, names)) + " (template off)")


@test("S2", slots=(1,))
def s2(run):
    vita, bad = run.vita, []
    vita.load(1)
    before = slot8(vita)
    vita.save_keyboard()
    vita.press("CIRCLE", settle=1)
    if slot8(vita) != before:
        return FAIL, "circle on the keyboard saved"
    vita.save_keyboard()
    for what, text in (("an empty name", ""), ("a name of spaces", "   ")):
        vita.clear_field()
        vita.type(text + "\n")
        time.sleep(1.5)
        if not drive.keyboard_open(vita.keyboard_shot("s2-again")[1]):
            bad.append(f"{what} doesn't open the keyboard again")
            break
        if slot8(vita) != before:
            return FAIL, f"{what} saved"
    if not bad:
        confirm_save(run, "autotest")
        name = slot8(vita)[1]
        if (name or "").lower() != "autotest":
            bad.append(f"slot 8 is named {name!r}, not autotest")
    return run.verdict(bad, "circle, nothing and spaces save nothing; a name saves")


def longest(spikes):
    return max((r.num("frame") for r in spikes), default=0)


@test("S3", slots=(1,))
def s3(run):
    vita, bad = run.vita, []
    inventory = (264, 400, 696, 530)    # under the message line
    vita.load(1)
    empty = vita.shot("s3-inventory")[1].crop(inventory)
    vita.touch(416, 312)                # the stimulant on the floor
    vita.press("SQUARE", settle=3)
    taken = vita.shot("s3-taken")[1].crop(inventory)
    if drive.differs(empty, taken) == 0:
        bad.append("square didn't pick the object up")
    vita.ctl("stick", "L", 128, 255, 500)
    time.sleep(2.5)
    place = vita.log_read().last.place
    vita.save_keyboard()
    since = confirm_save(run, "autotest")
    save = longest(vita.log_read().spikes(since))
    vita.ctl("stick", "L", 128, 0, 700)
    time.sleep(2)
    since = vita.mark()
    back = vita.load(drive.SCRATCH_SLOT)
    time.sleep(1.5)
    load = longest(vita.log_read().spikes(since))
    if back.place[0] != place[0] or max(abs(a - b) for a, b in zip(back.place[1:3], place[1:3])) > 0.1:
        bad.append(f"saved at {place}, loaded at {back.place}")
    if drive.differs(vita.shot("s3-loaded")[1].crop(inventory), taken) > SAME:
        bad.append("the inventory isn't the saved one")
    left = [n for n in vita.listing() if n.endswith((".tmp", ".new"))]
    if left:
        bad.append("left behind: " + ", ".join(left))
    if save > 3000 or load > 3000:
        bad.append("a freeze of seconds")
    note = f"save {save:.0f} ms (880 to 1540 seen before), load {load:.0f} ms (about 700)"
    if not bad and (save > 1600 or load > 1100):
        return LOOK, note + ": slower than before, compare with the last build at the same spot"
    return run.verdict(bad, note)


@test("S5", slots=(1,))
def s5(run):
    vita, bad = run.vita, []
    vita.load(1)
    if not slot8(vita)[0]:
        vita.save_keyboard()
        confirm_save(run, "autotest")
    vita.slot_to("load", drive.SCRATCH_SLOT)
    for button in ("CIRCLE", "CROSS"):          # back, then x on No
        vita.press("CROSS", settle=0.8)
        shot = vita.shot("s5-question")
        if drive.question_focus(shot[1]) != "no":
            return FAIL, "no question with the focus on No, above Yes"
        vita.press(button, settle=0.8)
        im = vita.shot("s5-back")[1]
        if drive.list_page(im) != "load" or drive.selected_slot(im) != drive.SCRATCH_SLOT:
            bad.append(("circle" if button == "CIRCLE" else "No") + " doesn't go back to slot 8")
            break
    run.picture("question", PANEL, shot)
    since = vita.mark()
    vita.load_slot(drive.SCRATCH_SLOT)
    if not any(r.num("input") > 200 for r in vita.log_read().spikes(since)):
        bad.append("Yes didn't load (no long frame in the log)")
    return run.verdict(bad, "circle and No go back to the slots, Yes loads")


@test("S6", slots=(1, 5))
def s6(run):
    vita, bad = run.vita, []
    vita.load(5)
    vita.free_look_off()
    vita.load(5)
    before = {n: v for n, v in vita.listing().items() if n.startswith("savgam")}
    time.sleep(1)
    since = vita.mark()
    vita.double_tap(476, 320)                   # the terminal
    vita.wait_for(lambda r: r.in_game and r.place[0].endswith("c"), "cyberspace after the double tap", 20, since)
    time.sleep(3)
    vita.open_menu()
    since = vita.mark()
    vita.press("CROSS", settle=0.6)             # Save Game: where the menu opens
    # "Cannot save games in cyberspace.", right of the overlay's last line
    count, last = drive.white(vita.shot("s6-message")[1], (520, 84, 760, 99))
    if count < 600 or not 682 <= last <= 698:
        bad.append("no \"Cannot save games in cyberspace.\" in the message line")
    vita.wait_for(lambda r: r.playing, "closed menu after x on Save Game", 10, since + 1)
    _, im = vita.menu_page("load")
    seen = [drive.list_page(im)]
    for button in ("L", "R"):
        vita.press(button, settle=0.8)
        im = vita.shot("s6-" + button)[1]
        seen.append(drive.list_page(im) or ("profiler" if drive.lit_cell(im) == 0 else "?"))
    if seen != ["load", "profiler", "load"]:
        bad.append(f"L then R from Load: {' '.join(map(str, seen))}")
    vita.press("CIRCLE", settle=0.8)
    if drive.focused_cell(vita.shot("s6-back")[1]) != "load":
        bad.append("circle doesn't go back to the main list, on Load Game")
    if {n: v for n, v in vita.listing().items() if n.startswith("savgam")} != before:
        bad.append("a save file changed")
    vita.load(1)
    return run.verdict(bad, "x on Save Game closes the menu with its message, L and R skip the Save page, no save changed")


# ---- A: logs, music and sound ----

@test("A1", slots=(1, 7))
def a1(run):
    vita, bad, seen = run.vita, [], {}
    vita.load(1)
    was = vita.setting("autoplay-logs", "yes")
    try:
        for value in ("yes", "no"):
            vita.setting("autoplay-logs", value)
            vita.load(7)
            since = vita.mark()
            vita.ctl("stick", "L", 128, 0, 2000)
            time.sleep(8)
            vita.shot("a1-" + value)
            rows = vita.log_read().seconds(since)
            seen[value] = [(r.num("alogcpu"), r.num("music")) for r in rows][-4:]
            if value == "yes":
                # To its end: the menu shut during a log saves the music's
                # lowered volume.
                vita.wait_for(lambda r: r.num("alogcpu") == 0 and r.num("music") > 0,
                              "end of the log", 180)
    finally:
        vita.setting("autoplay-logs", was)
    if not all(voice > 0 and music == 0 for voice, music in seen["yes"]):
        bad.append(f"on: the log doesn't play with the music stopped (voice, music: {seen['yes']})")
    if not all(voice == 0 and music > 0 for voice, music in seen["no"]):
        bad.append(f"off: the log plays, or the music stops (voice, music: {seen['no']})")
    return run.verdict(bad, "on: the voice plays and the music stops, then comes back; off: no voice")


@test("A3", slots=(1,))
def a3(run):
    vita, bad = run.vita, []
    since = vita.mark()
    vita.relaunch()
    menu = next(r for r in vita.log_read().seconds(since) if r.mode == drive.MENU)
    if menu["sndready"] != "115/115":
        bad.append(f"sndready={menu['sndready']} at the main menu")
    vita.load(1)
    time.sleep(1)
    since = vita.mark()
    vita.press("R", settle=1.5)                 # the lead pipe
    vita.touch(416, 312)                        # the stimulant on the floor
    vita.press("SQUARE", settle=1.5)
    vita.ctl("run", WALK)                       # the door
    time.sleep(1.5)
    log = vita.log_read()
    if log.last.place[2] < 25:
        bad.append(f"the door didn't open (at={log.last['at']})")
    late = [r.raw[:60] for r in log.seconds(since) + log.spikes(since) if r.num("sndload") > 0]
    if late:
        bad.append(f"sounds loaded while playing: {late[0]}")
    near = [r.num("frame") for r in log.spikes(since)]
    return run.verdict(bad, f"sndready={menu['sndready']} at the main menu; a blow, a pick-up and a door without "
                            f"a sndload, {len(near)} spikes" + (f" ({max(near):.0f} ms at most)" if near else ""))


@test("A5", slots=(1,))
def a5(run):
    vita = run.vita
    vita.load(1)
    was = vita.setting("music", "yes")
    try:
        time.sleep(3)
        since = vita.mark()
        time.sleep(60)
        music = statistics.median(r.num("music") for r in vita.log_read().seconds(since))
        vita.ensure_watch(audio=True)
        film = vita.recording("a5-music", 15)()
    finally:
        vita.setting("music", was)
    note = f"music={music:.1f}% of a core over a minute (about 12 expected)"
    if not 8 <= music <= 16:
        return FAIL, note
    return LOOK, note + f". Do the instruments sound right? Play {os.path.basename(film)}"


# ---- R: drawing ----

@test("R1", slots=(1,))
def r1(run):
    vita = run.vita
    vita.load(1)
    vita.full_screen(False)
    run.picture("as-loaded", VIEW, moving=True)
    vita.press("DOWN")                              # free look
    for name, side, ms in (("right", 255, 880), ("behind", 255, 880), ("left", 255, 880)):
        vita.ctl("stick", "R", side, 128, ms)
        time.sleep(0.5)
        run.picture(name, VIEW, moving=True)
    vita.press("DOWN")
    return run.judge_pictures()


def dumps(vita):
    """The frame dumps' notes on the Vita: {name: date}."""
    try:
        return {e["name"]: e["mtime"] for e in vita.files(lambda v: v.list(drive.DATA + "/gpudumps")[0])
                if e["name"].endswith("-info.txt")}
    except RuntimeError:
        return {}


@test("R7", slots=(1, 2))
def r7(run):
    vita, bad, before = run.vita, [], dumps(run.vita)
    vita.load(1)
    was = vita.setting("profile", "checks")
    try:
        for slot, seconds, full in ((1, 90, False), (1, 60, True), (2, 60, False)):
            vita.load(slot)
            vita.full_screen(full)
            end = time.time() + seconds
            while time.time() < end:
                vita.ctl("stick", "L", 128, 0, 600)
                vita.ctl("stick", "L", 128, 255, 600)
                vita.ctl("stick", "R", 255, 128, 500)
                time.sleep(2)
                if not full:
                    vita.open_menu()
                    vita.close_menu()
            vita.full_screen(False)
        last = vita.log_read().last
    finally:
        vita.setting("profile", was)
    for field in ("check", "hudcheck", "hudzero"):
        if not last[field].startswith("0/"):
            bad.append(f"{field}={last[field]}")
    for field in ("leaks", "gpufallbacks", "logdrop"):
        if last[field] != "0":
            bad.append(f"{field}={last[field]}")
    if last["hudzero"].endswith("/0"):
        bad.append("no full screen overlay checked (hudzero)")
    good, wrong, sides = map(int, last["sidecheck"].split("/"))
    if wrong or not sides or good < sides / 2:
        bad.append(f"sidecheck={last['sidecheck']}")
    differ, compared = map(int, last["gpudiff"].split("/"))
    if not compared or differ / compared > 0.15:        # 7 to 9 % is normal
        bad.append(f"gpudiff={last['gpudiff']}")
    new = [n for n, when in dumps(vita).items() if before.get(n) != when]
    for name in new:
        with open(vita.pull(f"{drive.DATA}/gpudumps/{name}", "gpudump-" + name)) as f:
            wrong = re.search(r"mismatch[=: ]+(\d+)", f.read())
        if not wrong or wrong[1] != "0":
            bad.append(f"{name}: {wrong[0] if wrong else 'no mismatch line'}")
    if not new:
        bad.append("no frame dump written")
    return run.verdict(bad, " ".join(f"{k}={last[k]}" for k in (
        "check", "leaks", "hudcheck", "hudzero", "sidecheck", "gpudiff", "gpufallbacks", "logdrop"))
        + f", {len(new)} dumps")


# ---- P: speed and smoothness ----

def measure(vita, seconds, full):
    """Medians of the log while nothing moves, paneled before and after. In 20 s
    parts, and the log is only read between them, the menu open: in the heavy
    places the game keeps the three cores busy, files wait for tens of
    seconds (the game's log too, which then drops lines), and reading one
    there would take part in what is measured."""
    rows = []
    for _ in range(-(-seconds // 20)):
        vita.close_menu()
        since = vita.mark()
        if full:
            vita.touch(*drive.VIEW_ICON)
        time.sleep(23)
        vita.press("START", settle=1)
        vita.wait_for(lambda r: r.paused, "line of the log with the menu open", 90, since)
        rows += [r for r in vita.log_read().seconds(since)
                 if r.playing and r["checks"] == "0" and r.mode == ("1" if full else "0")][1:-1]
        vita.press("START", settle=0.5)
        if full:
            vita.touch(*drive.VIEW_ICON)
    vita.close_menu()
    if len(rows) < seconds / 2:
        raise RuntimeError(f"only {len(rows)} seconds of play in the log out of {seconds}")
    return {f: statistics.median(r.num(f) for r in rows)
            for f in ("fps", "frame_avg", "swapwait", "render3d", "gpuwait", "gpuscenes")}


def speed(run, slot, least, seconds=60):
    """Standing where a save loads, paneled then full screen."""
    vita, notes, slow = run.vita, [], False
    vita.load(slot)
    was = {k: vita.setting(k, v) for k, v in (("profile", "timings"), ("profile-variants", "one"))}
    vita.load(slot)
    try:
        for full in (False, True):
            m = vita.without_video(lambda: measure(vita, seconds, full))
            slow |= m["fps"] < least
            notes.append(("full screen: " if full else "paneled: ")
                         + " ".join(f"{k}={v:.2f}" for k, v in m.items()))
    finally:
        vita.full_screen(False)
        for k, v in was.items():
            vita.setting(k, v)
    note = "; ".join(notes)
    if slow:
        return LOOK, f"under {least} fps, compare with the last build at the same spot. {note}"
    return PASS, note


@test("P1", slots=(1,))
def p1(run):
    return speed(run, 1, 59.5)


@test("P2", slots=(2,))
def p2(run):
    result, note = speed(run, 2, 57)
    return result, "where it loads only (the door and behind it need a route). " + note


@test("P7", slots=(1,))
def p7(run):
    vita, bad, notes = run.vita, [], []
    vita.load(1)
    vita.free_look_off()
    for full in (False, True):
        view = "full screen" if full else "paneled"
        vita.load(1)
        vita.full_screen(full)
        time.sleep(1.5)
        film = vita.recording("p7-" + view.replace(" ", "-"), 14)
        since = vita.mark()
        vita.ctl("run", WALK)
        time.sleep(1.5)
        log = vita.log_read()
        rows, spikes = log.seconds(since), log.spikes(since)
        if rows[-1].place[2] < 25:
            bad.append(f"{view}: not through the door (at={rows[-1]['at']})")
        least = min(r.num("fps") for r in rows)
        if least < 58:
            bad.append(f"{view}: a second at {least:.0f} fps")
        if spikes:
            bad.append(f"{view}: {len(spikes)} spikes, {longest(spikes):.0f} ms at most")
        stream = re.search(r"stream: (.+)", vita.analyze(film()))
        notes.append(f"{view}: {least:.0f} fps in the slowest second, video {stream[1] if stream else 'not analyzed'}")
    vita.full_screen(False)
    return run.verdict(bad, "; ".join(notes))


# ---- F: fixed bugs ----

@test("F2", slots=(1,))
def f2(run):
    vita, rounds, back = run.vita, 2 if run.quick else 10, []
    at_main_menu(vita)
    for i in range(rounds):
        vita.continue_from(1)
        time.sleep(1.5)
        vita.to_main_menu()
        vita.main_to("intro")
        since = vita.mark()
        vita.press("CROSS")
        vita.wait_for(lambda r: r.mode == drive.INTRO, "intro", 30, since)
        time.sleep(3)
        since = vita.mark()
        vita.press("CROSS")
        began = time.time()
        vita.wait_for(lambda r: r.mode == drive.MENU, "main menu after the intro", 15, since)
        back.append(time.time() - began)
        if drive.main_menu_focus(vita.shot(f"f2-round-{i + 1}")[1]) is None:
            return FAIL, f"round {i + 1}: the main menu isn't drawn after the intro"
    return PASS, f"{rounds} rounds, back from the intro in {max(back):.1f} s at most"


# ---- the report ----

def note_text(note):
    return re.sub(r"\s+", " ", note).strip()


def write_report(dest, results, pictures, about):
    """report.md, report.html and results.json (for --approve)."""
    when, commit, stopped = about["when"], about["commit"], about["stopped"]
    with open(os.path.join(dest, "results.json"), "w") as f:
        json.dump({"about": about, "results": results, "pictures": pictures}, f, indent=1)

    count = {r: sum(1 for x in results if x["result"] == r) for r in (PASS, FAIL, LOOK, SKIP, LATER, NOT_RUN)}
    summary = ", ".join(f"{n} {r}" for r, n in count.items() if n) or "no test run"
    build = f"Profile build, commit {commit}" if commit else (
        "Profile build, commit unknown (not the one in build-profile/)")
    passed = [x["id"] for x in results if x["result"] == PASS]
    rows = []
    if passed and commit and not commit.endswith("-dirty"):
        # F2 is shorter in the quick pass: no row of its own from there
        rows = [f"| {t} | {when[:10]} | {commit} | profile |" for t in passed
                if not (about["quick"] and t == "F2")]
        if about["quick"] and {x["result"] for x in results} <= {PASS, LOOK}:
            rows.insert(0, f"| Quick pass | {when[:10]} | {commit} | profile |"
                        + ("" if len(passed) == len(results) else "   <- once the \"look\" ones are judged good"))

    md = [f"# System Shock on the Vita: (auto) tests, {when}", "", f"{build}. {summary}.", ""]
    if stopped:
        md += ["**The run stopped early:**", "", "```", stopped, "```", ""]
    for note in about["notes"]:
        md += ["```", note, "```", ""]
    md += ["| test | result | measured |", "|---|---|---|"]
    md += [f"| {x['id']} {x['title']} | {x['result']} | {note_text(x['note']).replace('|', '/')} |"
           for x in results]
    if rows:
        md += ["", "Rows for docs/TESTING.md, \"Last passes\":", "", "```", *rows, "```"]
    elif passed:
        md += ["", "No \"Last passes\" rows: the commit is unknown, or the build has "
               "uncommitted changes."]
    with open(os.path.join(dest, "report.md"), "w") as f:
        f.write("\n".join(md) + "\n")

    e = html.escape
    body = []
    for x in results:
        shots = [p for p in pictures if p["test"] == x["id"]]
        body.append(f"<tr class='{x['result'].split()[0].lower()}'><td>{e(x['id'])}<td>{e(x['title'])}"
                    f"<td class=r>{e(x['result'])}<td>{e(x['note'])}")
        if shots and x["result"] in (FAIL, LOOK):
            body.append("<tr><td><td colspan=3 class=shots>")
            for p in shots:
                state = {True: "as approved", False: "changed", None: "no reference"}[p["same"]]
                body.append(f"<figure><a href='{e(p['shot'])}'><img src='{e(p['shot'])}'></a>"
                            f"<figcaption>{e(p['name'])}: {state}</figcaption></figure>")
    page = ("<!DOCTYPE html><html lang=en><meta charset=utf-8><title>Vita tests " + e(when) + "</title>"
            "<style>body{font:15px sans-serif;margin:2em;max-width:1200px}"
            "table{border-collapse:collapse;width:100%}td,th{text-align:left;vertical-align:top;"
            "padding:.4em .6em;border-top:1px solid #ccc}.r{white-space:nowrap;font-weight:bold}"
            ".pass .r{color:#176b2c}.fail .r{color:#b3131b}.look .r{color:#8a5a00}"
            ".skipped,.not{color:#666}figure{display:inline-block;margin:.3em}img{width:340px}"
            "pre{background:#f4f4f4;padding:1em;overflow:auto}</style>"
            f"<h1>System Shock on the Vita: (auto) tests, {e(when)}</h1><p>{e(build)}. {e(summary)}."
            + (f"<h2>The run stopped early</h2><pre>{e(stopped)}</pre>" if stopped else "")
            + "".join(f"<pre>{e(n)}</pre>" for n in about["notes"])
            + "<table><tr><th>test<th><th>result<th>measured" + "".join(body) + "</table>"
            + ("<h2>Rows for docs/TESTING.md, Last passes</h2><pre>" + e("\n".join(rows)) + "</pre>"
               if rows else "") + "</html>\n")
    with open(os.path.join(dest, "report.html"), "w") as f:
        f.write(page)
    return summary


def approve(dest, only):
    """A run's pictures become the references."""
    try:
        with open(os.path.join(dest, "results.json")) as f:
            pictures = json.load(f)["pictures"]
    except (OSError, ValueError, KeyError) as e:
        print(f"no run to approve in {dest}: {e}", file=sys.stderr)
        return 1
    os.makedirs(REFS, exist_ok=True)
    done = 0
    for p in pictures:
        if p["moving"] or only and p["test"] not in only:
            continue
        name = f"{p['test']}-{p['name']}.png"
        drive.picture(os.path.join(dest, p["shot"])).crop(p["box"]).save(os.path.join(REFS, name))
        print(("replaced " if p["same"] is False else "approved ") + name)
        done += 1
    print(f"{done} pictures in {os.path.relpath(REFS)}")
    return 0 if done else 1


# ---- the run ----

def ask(question):
    return sys.stdin.isatty() and input(f"{question} [y/N] ").strip().lower() in ("y", "yes")


def install(vita):
    """Builds the profile build and copies it over the installed one."""
    subprocess.run([os.path.join(ROOT, "build.sh"), "profile"], check=True)
    remote = f"ux0:app/{drive.APPS['profile']}/eboot.bin"
    if not vita.stat(remote):
        raise Stop("the profile build isn't installed: install build-profile/systemshock-profile.vpk "
                   "from VitaShell once")
    if not ask(f"Replace {remote} with the build just made?"):
        raise Stop("the new build wasn't copied (not confirmed)")
    vita.ctl("push", "--yes", os.path.join(ROOT, "build-profile", "systemshock.self"), remote,
             timeout=300)


def test_saves(vita):
    """The test saves in slots 1 to 7, copied there if you say so; the slots
    that hold something else."""
    other = vita.other_saves()
    if not other:
        return []
    print("these slots don't hold the test saves of tests/vita/saves/:")
    for n, there in other.items():
        name = there and drive.save_name(os.path.join(vita.dest, "before", n))
        print(f"  slot {int(n[6:8]) + 1}: " + (f"{name!r}, copied to {vita.dest}/before/{n}" if there else "empty"))
    if ask("Replace them with the test saves? Yours can be put back at the end."):
        vita.place_saves(other)
        return []
    return [int(n[6:8]) + 1 for n in other]


def saves_back(vita, notes):
    """The user's own saves, over the test saves this run copied there."""
    mine = [n for n in vita.placed if os.path.exists(os.path.join(vita.dest, "before", n))]
    if not mine:
        return
    commands = [["push", "--yes", os.path.join(vita.dest, "before", n), f"{drive.DATA}/{n}"] for n in mine]
    if ask(f"Put your own saves back in slots {', '.join(str(int(n[6:8]) + 1) for n in mine)}?"):
        for c in commands:
            vita.ctl(*c)
        vita.placed = []
        return
    notes.append("The test saves are still in slots " + ", ".join(str(int(n[6:8]) + 1) for n in mine)
                 + ". To put your own back:\n" + "\n".join(f"  {vita.tool} push {c[2]} {c[3]}" for c in commands))


def play(run, chosen, results, missing):
    """Each test in turn; a failed one doesn't stop the run. missing: the
    slots without their test save."""
    for tid, title in chosen:
        entry = {"id": tid, "title": title, "result": LATER, "note": ""}
        if tid in RUN and set(RUN[tid].slots) & set(missing):
            entry["result"] = SKIP
            entry["note"] = f"no test save in slot {', '.join(map(str, sorted(set(RUN[tid].slots) & set(missing))))}"
            print(f"{tid:4} {title} ... {SKIP}: {entry['note']}")
            results.append(entry)
        elif tid in RUN:
            run.tid = tid
            print(f"{tid:4} {title} ...", end=" ", flush=True)
            began = time.time()
            try:
                run.vita.check_alive()
                run.vita.recover()
                entry["result"], entry["note"] = RUN[tid](run)
            except Stop as e:
                entry["result"], entry["note"] = FAIL, f"the run stopped here: {str(e).splitlines()[0]}"
                results.append(entry)
                print(FAIL)
                raise
            except Refused as e:
                entry["result"], entry["note"] = FAIL, f"not played on: {e}"
            except Exception as e:      # noqa: BLE001  (a test's own error fails it)
                entry["result"], entry["note"] = FAIL, f"error: {e}"
            print(f"{entry['result']} ({time.time() - began:.0f} s) {note_text(entry['note'])[:150]}",
                  flush=True)
            results.append(entry)
            run.vita.check_saves()
        else:
            results.append(entry)


def settings_back(vita, notes):
    """prefs.txt as before the run: pushed back only if you say so."""
    path = os.path.join(vita.dest, "before", "prefs.txt")
    if not os.path.exists(path):
        return
    before, now = drive.read_prefs(path), vita.prefs("prefs-after.txt")
    changed = sorted(k for k in before.keys() | now.keys() if before.get(k) != now.get(k))
    if not changed:
        return
    what = "Settings not as before: " + ", ".join(f"{k} {before.get(k)} -> {now.get(k)}" for k in changed)
    print(what)
    remote = f"{drive.DATA}/prefs.txt"
    if ask(f"Put {remote} back (with the game closed)?"):
        vita.ctl("push", "--yes", path, remote)
    else:
        notes.append(f"{what}. To put them back, with the game closed:\n  {vita.tool} push {path} {remote}")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter,
                                usage=argparse.SUPPRESS, add_help=False)
    p.add_argument("-h", "--help", action="store_true")
    p.add_argument("--quick", action="store_true")
    p.add_argument("--only", default="")
    p.add_argument("--dest")
    p.add_argument("--install", action="store_true")
    p.add_argument("--approve", metavar="DIR")
    p.add_argument("--list", action="store_true")
    args = p.parse_args()
    if args.help:
        print(__doc__.strip())
        return 0

    tests = catalogue()
    only = {t.strip().upper() for t in args.only.split(",") if t.strip()}
    unknown = only - {t for t, _ in tests}
    if unknown:
        print(f"not (auto) tests of docs/TESTING.md: {', '.join(sorted(unknown))}", file=sys.stderr)
        return 2
    if args.approve:
        return approve(args.approve, only)
    if args.list:
        for tid, title in tests:
            print(f"{tid:4} {title}" + (" [quick pass]" if tid in QUICK else "")
                  + ("" if tid in RUN else f" ({LATER})"))
        return 0
    if only:
        chosen = [t for t in tests if t[0] in only]
    elif args.quick:
        chosen = sorted((t for t in tests if t[0] in QUICK), key=lambda t: QUICK.index(t[0]))
    else:
        chosen = tests

    now = datetime.datetime.now()
    dest = os.path.abspath(args.dest or f"/tmp/systemshock-tests-{now:%Y%m%d-%H%M}")
    os.makedirs(dest, exist_ok=True)
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(1))
    results, about = [], {"when": f"{now:%Y-%m-%d %H:%M}", "commit": None, "stopped": None, "notes": [],
                          "quick": args.quick and not only}
    vita = run = None
    try:
        vita = Vita(dest)
        run = Run(vita, dest, args.quick)
        vita.check_alive()
        if args.install:
            install(vita)
        about["commit"] = vita.installed_commit()
        print(f"installed profile build: {about['commit'] or 'commit unknown'}; results in {dest}")
        vita.backup()
        missing = test_saves(vita)
        vita.ensure_watch()
        vita.log_skip()
        if any(t in RUN for t, _ in chosen):
            vita.launch()
        play(run, chosen, results, missing)
        vita.quit()
        settings_back(vita, about["notes"])
    except (Stop, RuntimeError, OSError, subprocess.SubprocessError) as e:
        about["stopped"] = str(e)
        print(f"\nSTOPPED: {e}", file=sys.stderr)
        try:
            vita.shot("stopped")
        except Exception:       # noqa: BLE001  (the Vita may be gone)
            pass
    except KeyboardInterrupt:
        about["stopped"] = "Ctrl+C"
        print("\nstopped (Ctrl+C)")
    finally:
        if vita:
            try:
                saves_back(vita, about["notes"])
            except (Stop, RuntimeError) as e:
                about["notes"].append(f"Your own saves weren't put back ({e}): they are in {dest}/before/")
            vita.done()
    ran = {r["id"] for r in results}
    results += [{"id": t, "title": title, "result": NOT_RUN if t in RUN else LATER, "note": ""}
                for t, title in chosen if t not in ran]
    summary = write_report(dest, results, run.pictures if run else [], about)
    for note in about["notes"]:
        print("\n" + note)
    print(f"\n{summary}\nreport: {dest}/report.html (and report.md)")
    return 1 if about["stopped"] or any(r["result"] == FAIL for r in results) else 0


if __name__ == "__main__":
    sys.exit(main())
