#!/usr/bin/env python3
"""Runs the (auto) tests of docs/TESTING.md on the Vita, through vitactl, and
writes a report: what passed, what failed, what to look at.

  tests/vita/run-auto.py [--pick] [--quick | --only O1,S3 | --for-change [REF]]
                         [--long] [--dest DIR] [--install]
  tests/vita/run-auto.py --approve DIR [--only O1,O6]
  tests/vita/run-auto.py --list

  --quick        the quick pass only (docs/TESTING.md, "Quick pass")
  --pick         choose the tests in a list first, with the time each takes
                 (those of --quick, --only or --for-change are ticked)
  --only IDS     these tests only, comma-separated: O1, O (all of the O
                 tests) or S1-S3
  --for-change [REF]  the tests docs/TESTING.md lists for the files changed: not
                 committed yet, or else in the last commit. With a REF
                 (dev, a commit), all that changed since. The build installed
                 must hold the change: --install builds it
  --long         the timed tests at full length (P1, P2, A5, R7, U4, F2)
  --dest DIR     where the shots, the recordings and the report go
                 (default /tmp/systemshock-tests-DATE-TIME)
  --install      first build the profile build and, once you say yes, copy it
                 over the installed one
  --approve DIR  make that run's pictures the references the next runs are
                 compared with. Look at them first, in its report.html
  --list         list the tests (those chosen, with the options above), and stop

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
import math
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
from drive import HERE, ROOT, Lost, Refused, Stop, Vita     # noqa: E402

PASS, FAIL, LOOK, SKIP, LATER = "pass", "FAIL", "look", "skipped", "not automated yet"
NOT_RUN = "not run"
REFS = os.path.join(HERE, "refs")
QUICK = ("U1", "U3", "N3", "N5", "O1", "O2", "S2", "S3", "R1", "R7", "P1", "A1", "F2")
# About how long each takes, in seconds (2026-12-20), for --pick and --list
SECONDS = {"U1": 51, "U2": 72, "U3": 1, "U4": 246, "I1": 70, "I2": 42, "I4": 121,
           "N1": 29, "N2": 13, "N3": 35, "N4": 60, "N5": 20, "N6": 65, "N7": 95,
           "O1": 61, "O2": 109, "O3": 45, "O4": 52, "O5": 39, "O6": 250,
           "O7": 53, "O8": 295, "O9": 57, "O10": 66, "O11": 21, "O12": 420, "O13": 150, "O14": 330, "S1": 108,
           "S2": 79, "S3": 82, "S5": 60, "S6": 78, "A1": 161, "A3": 63, "A4": 500, "A5": 58,
           "R1": 25, "R2": 255, "R3": 104, "R4": 101, "R6": 40, "R7": 215, "P1": 101, "P2": 332, "P3": 290, "P4": 190, "P5": 330, "P6": 175, "P7": 121, "P8": 420,
           "F1": 106, "F2": 111}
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


def as_approved(ref, now, box, steady=None, ink=None):
    """steady: the part of the screen that must be the same, the rest (the
    view, which sways a little) only about the same; () for none. ink: only a
    text is compared, not what is behind it (drive.INKS)."""
    if ink:
        return drive.same_ink(ref, now, ink)
    if steady is None or ref.size != now.size:
        return drive.differs(ref, now) < SAME
    if steady:
        part = tuple(v - box[i % 2] for i, v in enumerate(steady))
        if drive.differs(ref.crop(part), now.crop(part)) >= SAME:
            return False
    return drive.differs(ref, now) < 0.05


class Run:
    """One run: the Vita, the results folder, the pictures taken."""

    def __init__(self, vita, dest, long=False):
        self.vita, self.dest, self.long = vita, dest, long
        self.commit = None          # the profile build's, when it is known
        self.tid = ""
        self.pictures = []          # {test, name, shot, box, result}

    def picture(self, name, box, shot=None, moving=False, of=None, steady=None, ink=None):
        """Takes a shot (or uses one) and compares its part in box with the
        approved one: True, False, or None without a reference. moving: never
        twice the same (the view after a walk), so always for you to judge.
        of: another test, whose approved picture this is too. steady, ink:
        see as_approved()."""
        path, im = shot or self.vita.shot(f"{self.tid.lower()}-{name}")
        same, ref = None, os.path.join(REFS, f"{of or self.tid}-{name}.png")
        if not moving and os.path.exists(ref):
            same = as_approved(drive.picture(ref), im.crop(box), box, steady, ink)
        self.pictures.append({"test": self.tid, "ref": f"{of or self.tid}-{name}.png", "name": name, "box": list(box), "same": same, "moving": moving,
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
SCREEN = (0, 114, 960, 544)         # all of it, under the overlay
BAND = (0, 370, 960, 544)           # the panels under the view, or the view's foot
LEFT_MFD, RIGHT_MFD, INVENTORY = (0, 370, 250, 544), (710, 370, 930, 544), (262, 394, 698, 530)
HINT = (84, 70, 400, 106)           # the menu's hint: the overlay's last line is over it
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


VERSION = (756, 516, 960, 544)      # the main menu's bottom right corner


@test("U2")
def u2(run):
    """The game build has no log: its main menu is waited for on the shots."""
    vita = run.vita
    if not vita.stat(f"ux0:app/{drive.APPS['game']}/eboot.bin"):
        return SKIP, "the game build isn't installed"
    at_main_menu(vita)
    ours = vita.shot("u2-profile")[1].crop(VERSION)
    vita.quit()
    vita.launch("game")
    end = time.time() + 60
    while drive.main_menu_focus(vita.shot("u2-game")[1]) is None:
        if time.time() > end:
            vita.quit()
            vita.launch()
            return FAIL, "no main menu of the game build within 60 s"
        time.sleep(2)
    shot = vita.shot("u2-version")
    vita.quit()
    vita.launch()
    theirs = shot[1].crop(VERSION)
    if sum(1 for p in theirs.getdata() if p[0] > 130 and max(p[1:]) < 60) < 150:
        return FAIL, "no red text in the main menu's corner"
    if run.commit and drive.differs(ours, theirs) == 0:
        return PASS, f"as the profile build's: v00.82 ({run.commit})"
    run.picture("version", VERSION, shot, moving=True)
    return LOOK, "is it v00.82 and the installed game build's commit? (not the same build as the profile one)"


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
            # the variants change every 20 s: 45 s hold one whole stretch
            time.sleep(65 if run.long else 45 if variants == "alternate" else 20)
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
    return run.verdict(bad, "two bubbles, checks and alternate, then timings and one for a while, "
                            "kept after a relaunch")


# ---- I: input ----

@test("I1", slots=(2,))
def i1(run):
    vita, bad = run.vita, []
    vita.load(2)                                # with two drugs
    since = vita.mark()
    vita.press("START", settle=2)
    if drive.focused_cell(vita.shot("i1-menu")[1]) is None:
        bad.append("START doesn't open the menu")
    vita.press("START", settle=1)
    vita.wait_for(lambda r: r.playing, "closed menu after START", 10, since + 2)
    vita.touch(612, 440, settle=1)              # B'SERK, in the inventory
    before = vita.shot("i1-selected")[1]
    drug = (580, 432, 692, 450)

    yellow = [p[0] > 150 and p[1] > 150 and p[2] < 120 for p in before.crop(drug).getdata()]    # the name

    def written(im):
        """Whether the name is still there: the pixels it was on are of one
        colour, whatever the drug does to the colours, and those around
        aren't of that one."""
        px = list(im.crop(drug).getdata())
        on = [p for p, y in zip(px, yellow) if y]
        off = [p for p, y in zip(px, yellow) if not y]
        most = max(set(on), key=on.count)

        def share(pixels):
            return sum(1 for p in pixels if max(abs(a - b) for a, b in zip(p, most)) <= 40) / len(pixels)
        return share(on) - share(off)

    for _ in range(2):      # after a load, the first only shows the drugs' page
        vita.press("SELECT", settle=1.5)
    after = [vita.shot("i1-used")[1]]       # its colours come and go: one picture may miss them
    for _ in range(4):
        time.sleep(0.4)
        after.append(vita.shot("i1-used")[1])
    if sum(yellow) < 60:
        bad.append("the drug wasn't selected")
    elif statistics.median(map(written, after)) > 0.45:     # 0 to 0.21 once gone, 0.68 to 0.97 still there
        bad.append("the drug is still in the inventory after SELECT")
    if all(same(before, im, INVENTORY, 0.2) for im in after):
        bad.append("no effect on the colours (B'SERK's)")
    vita.relaunch()         # the drug's colours last, and the menu can't be read in them
    return run.verdict(bad, "START opens and closes the menu, SELECT uses the drug (gone, and its colours show)")


def same(a, b, box, least=0.01):
    return drive.differs(a.crop(box), b.crop(box)) < least


@test("I2", slots=(1,))
def i2(run):
    vita, bad = run.vita, []
    vita.load(1)
    vita.free_look_off()
    vita.load(1)
    time.sleep(1)

    def after(name, *command):
        vita.ctl(*command)
        time.sleep(0.8)
        return vita.shot("i2-" + name)[1]

    start = vita.shot("i2-loaded")[1]
    for name, at, box in (("item", (290, 422), INVENTORY), ("map-button", (945, 447), RIGHT_MFD)):
        im = after(name, "touch", *at)
        if same(start, im, box, 0.001):
            bad.append(f"a touch on {name} changes nothing")
    dragged = after("drag", "swipe", 300, 150, 650, 300, 600)
    cursor = (625, 275, 690, 325)
    if same(im, dragged, cursor):
        bad.append("the drag doesn't take the cursor along")
    now = dragged
    for side, x, mine, other in (("left", 240, LEFT_MFD, RIGHT_MFD), ("right", 720, RIGHT_MFD, LEFT_MFD)):
        for way, a, b in (("up", 400, 100), ("down", 100, 400)):
            im = after(f"rear-{side}-{way}", "swipe", "--rear", x, a, x, b)
            if same(now, im, mine, 0.002):
                bad.append(f"rear {side} {way}: the {side} MFD keeps its page")
            if not same(now, im, other) or not same(now, im, INVENTORY, 0.002):
                bad.append(f"rear {side} {way}: something else changes too")
            if not same(now, im, cursor, 0.1):
                bad.append(f"rear {side} {way}: the cursor moves")
            now = im
    return run.verdict(bad, "item, MFD button, drag, and the rear pad's four swipes, each on its own MFD")


@test("I4", slots=(1,))
def i4(run):
    vita, bad = run.vita, []
    vita.load(1)
    vita.free_look_off()
    vita.load(1)
    time.sleep(1)
    before, place = vita.shot("i4-before")[1], vita.wait_for(lambda r: r.playing, "play").place

    def main_list(what, want="save"):
        at = drive.focused_cell(vita.shot("i4-" + what)[1])
        if at != want:
            bad.append(f"{what}: the focus is on {at}, not on {want}")

    vita.open_menu()
    for button, want in (("DOWN", "input"), ("RIGHT", "options"), ("UP", "load"), ("LEFT", "save")):
        vita.press(button)
        main_list(button.lower(), want)
    for x, y in ((128, 255), (255, 128), (128, 0), (0, 128)):
        vita.ctl("stick", "L", x, y, 200)
        time.sleep(0.3)
    if drive.focused_cell(vita.shot("i4-stick")[1]) is None:
        bad.append("the left stick leaves the main list")
    for button in ("SQUARE", "SELECT"):         # twice: the music, the descriptions
        vita.open_menu()
        vita.press(button, settle=0.8)
        vita.press(button, settle=0.8)
        main_list(button.lower())
    vita.press("CROSS", settle=0.8)
    if drive.list_page(vita.shot("i4-cross")[1]) != "save":
        bad.append("x on Save Game doesn't show its slots")
    vita.press("CIRCLE", settle=0.8)
    main_list("circle")
    vita.press("TRIANGLE", settle=1)
    if not drive.help_screen(vita.shot("i4-triangle")[1]):
        bad.append("triangle doesn't show the help")
    vita.press("TRIANGLE", settle=1)
    for button in ("L", "R"):
        vita.open_menu()
        vita.press(button, settle=0.8)
        vita.shot("i4-" + button)
    vita.close_menu()
    time.sleep(1.5)
    after, now = vita.shot("i4-after")[1], vita.wait_for(lambda r: r.playing, "play").place
    if now[0] != place[0] or max(abs(a - b) for a, b in zip(now[1:], place[1:])) > 0.1:
        bad.append(f"the player went from {place} to {now}")
    # the view sways by up to 5 % on its own, standing
    for what, box, least in (("the weapon's MFD", LEFT_MFD, 0.01), ("the inventory", INVENTORY, 0.01),
                             ("the view", VIEW, 0.12)):
        if not same(before, after, box, least):
            bad.append(f"{what} isn't as before the menu")
    vita.ctl("stick", "L", 128, 0, 300)
    time.sleep(1)
    moved = vita.wait_for(lambda r: r.playing, "play").place
    if abs(moved[1] - now[1]) + abs(moved[2] - now[2]) < 0.1:
        bad.append("the left stick doesn't move the player once the menu is closed")
    still = vita.shot("i4-upright")[1]
    vita.press("LEFT", settle=0.8)
    if same(still, vita.shot("i4-lean")[1], VIEW):
        bad.append("the D-pad doesn't lean")

    new_game(run)
    vita.clear_field()
    vita.type("tester")
    name = confirm_name(run, "i4-name")[0][1]
    field = (140, 124, 840, 176)
    for x, y in ((30, 128), (220, 128)):
        vita.ctl("stick", "L", x, y, 400)
        time.sleep(0.3)
    vita.press("LEFT")
    vita.press("RIGHT")
    if not same(name, vita.shot("i4-name-after")[1], field, 0.001):
        bad.append("the stick or the D-pad changes the name")
    vita.press("CIRCLE", settle=1)
    return run.verdict(bad, "every button in the menu, then the game as before it; the name keeps still")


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


def start_easy(run):
    """A new game with combat 0 and mission 0: nothing attacks first, and no
    door on the way to the lift is locked."""
    vita = run.vita
    new_game(run)
    vita.clear_field()
    vita.type("tester")
    confirm_name(run, "name")
    for which in ("combat", "mission"):
        vita.press("DOWN")
        for _ in range(4):
            im = vita.shot("difficulty")[1]
            if drive.new_game_focus(im) != which:
                raise Refused(f"the focus isn't on {which}")
            if drive.difficulty(im, which) == 0:
                break
            vita.press("LEFT")
        else:
            raise RuntimeError(f"{which} doesn't get to 0")
    return start_game(run)


def start_game(run):
    """START on the New Game screen, and past the help screen it opens on; the
    first second played."""
    vita = run.vita
    since = vita.mark()
    vita.press("START")
    end = time.time() + 40
    while not drive.help_screen(vita.shot("started")[1]):
        if time.time() > end:
            raise RuntimeError("no help screen of a new game 40 s after START")
        time.sleep(1)
    vita.press("CROSS", settle=1)
    return vita.wait_for(lambda r: r.playing, "new game", 20, since)


def at_main_menu(vita):
    if vita.wait_for(lambda r: True, "line in the log").in_game:
        vita.to_main_menu()


@test("N1")
def n1(run):
    vita, bad = run.vita, []
    at_main_menu(vita)
    names = list(drive.MAIN_MENU)

    def focus(what):
        return drive.main_menu_focus(vita.shot("n1-" + what)[1])

    vita.main_to("intro")
    for button, want in (("DOWN", names[1:] + names[:1]), ("UP", names[::-1])):
        seen = []
        for _ in names:
            vita.press(button)
            seen.append(focus(button.lower()))
        if seen != want:
            bad.append(f"{button.lower()}: {' '.join(map(str, seen))}")
    vita.main_to("continue")
    for button in ("SQUARE", "TRIANGLE"):
        vita.press(button, settle=1)
        if focus(button.lower()) != "continue":
            bad.append(f"{button.lower()} does something")
    vita.press("CROSS", settle=1)
    if drive.continue_slot(vita.shot("n1-cross")[1]) is None:
        bad.append("x doesn't open Continue")
    vita.press("CIRCLE", settle=1)
    if focus("circle") is None:
        bad.append("circle doesn't go back")
    return run.verdict(bad, "down and up wrap, x opens, circle goes back, square and triangle do nothing "
                            "(not checked: Continue skipped on a card without saves)")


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


@test("N4")
def n4(run):
    vita, bad = run.vita, []
    new_game(run)
    vita.clear_field()
    vita.type("a" * 10)
    time.sleep(1)
    ten = vita.shot("n4-ten")[1]
    vita.type("a" * 5)
    time.sleep(1)
    if drive.differs(ten.crop(NAME_FIELD), vita.shot("n4-fifteen")[1].crop(NAME_FIELD)) > 0.003:
        bad.append("the keyboard takes more than 10 characters")
    after, wrong = confirm_name(run, "n4-confirmed")
    bad += wrong
    run.picture("ten-a", (40, 120, 960, 180), after)
    vita.press("CROSS", settle=1.5)
    if not drive.keyboard_open(vita.keyboard_shot("n4-on-name")[1]):
        raise RuntimeError("x on Name doesn't open the keyboard")
    vita.type("\b" * 11)
    time.sleep(1)
    vita.type("\n")
    time.sleep(1.5)
    if not drive.keyboard_open(vita.keyboard_shot("n4-empty")[1]):
        bad.append("an empty name doesn't open the keyboard again")
    vita.type("tester")
    bad += confirm_name(run, "n4-tester")[1]
    vita.press("CIRCLE", settle=1)
    return run.verdict(bad, "10 characters at most, an empty name isn't taken")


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
    row = start_game(run)
    level, x, y, _ = row.place
    ok = level == "1" and abs(x - 30.5) < 1 and abs(y - 22.6) < 1
    return (PASS if ok else FAIL), f"in the game at {row['at']}, after its help screen"


@test("N6", slots=(1,))
def n6(run):
    vita = run.vita
    vita.load(1)
    vita.save_keyboard()
    confirm_save(run, "bob")
    if (slot8(vita)[1] or "").lower() != "bob":
        return FAIL, "slot 8 isn't named bob"
    new_game(run)
    vita.clear_field()
    vita.type("alice")
    after, bad = confirm_name(run, "n6-alice")
    run.picture("alice", (140, 124, 840, 176), after)
    vita.press("CIRCLE", settle=1)
    return run.verdict(bad, "a game saved as bob, then a new one for alice")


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
    vita.open_menu()                # the first close since the launch writes them, changed or not
    vita.close_menu()
    time.sleep(2)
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
    for key in ("gamma", "music-level"):
        if now[key] != before[key]:
            bad.append(f"{key} went from {before[key]} to {now[key]}")
    return run.verdict(bad, f"touch opens the pages; gamma {now['gamma']}, music-level {now['music-level']}, not moved")


def cursor(vita, name):
    """Whether the right stick moves something on the main list: the share of
    the picture that changes. A touch on no button first, as it shows then."""
    vita.open_menu()
    vita.touch(624, 506)
    still = vita.shot(name)[1].crop(PANEL)
    vita.ctl("stick", "R", 40, 60, 250)
    time.sleep(0.5)
    return drive.differs(still, vita.shot(name + "-moved")[1].crop(PANEL))


BELOW_TEXT = (0, 130, 960, 544)     # the main menu, under the profiler's text


def launch_cursor(vita, name):
    """cursor() on the main menu just after a launch, with no touch first: the
    pointer once sat at 0,0, its cursor off the corner and out of the stick's
    reach up and left."""
    still = vita.shot(name)[1].crop(BELOW_TEXT)
    vita.ctl("stick", "R", 40, 60, 250)
    time.sleep(0.5)
    return drive.differs(still, vita.shot(name + "-moved")[1].crop(BELOW_TEXT))


DESCRIPTION = (84, 104, 886, 168)   # SELECT's box, at the top of the view


def described(im):
    """SELECT's box is there: its frame's bottom line, across the view."""
    return any(sum(1 for x in range(120, 860, 10) if 60 < (p := im.getpixel((x, y)))[0] < 170
                   and p[1] > 120 and p[2] < 110) > 65 for y in range(150, 172))


@test("O4", slots=(1,))
def o4(run):
    vita, bad, last = run.vita, [], None
    vita.load(1)
    vita.menu_page("options")
    vita.press("SELECT")
    for i, button in enumerate((None, "RIGHT", "RIGHT", "DOWN", "LEFT", "LEFT", "DOWN")):
        if button:
            vita.press(button)
        shot = vita.shot("o4-description")
        cell = drive.lit_cell(shot[1])
        if not described(shot[1]):
            bad.append(f"no description, {i + 1} presses into the page")
        elif last and same(last, shot[1], DESCRIPTION, 0.001):
            bad.append("the description doesn't follow the focus")
        run.picture(f"description-{i + 1}" if cell is None else f"description-of-{cell + 1}", DESCRIPTION, shot,
                    ink="hint")
        last = shot[1]
    vita.press("CIRCLE", settle=0.8)
    if described(vita.shot("o4-main-list")[1]):
        bad.append("it shows on the main list")
    for page in ("save", "load"):
        if described(vita.menu_page(page)[1]):
            bad.append(f"it shows on the {page} page")
    if described(vita.menu_page("options")[1]):
        bad.append("it is still on after the menu was closed")
    vita.close_menu()
    return run.verdict(bad, "seven descriptions, hidden on the main list, Save and Load, off when the menu opens again")


@test("O5", slots=(1,))
def o5(run):
    vita, bad = run.vita, []
    vita.load(1)
    vita.setting("music", "yes")
    vita.open_menu()
    before = vita.shot("o5-hint")
    run.picture("hint", HINT, before, ink="hint")
    for button in ("CROSS", "CIRCLE", "TRIANGLE"):
        vita.press("TRIANGLE", settle=1)
        shot = vita.shot("o5-help")
        if not drive.help_screen(shot[1]):
            return FAIL, "triangle doesn't show the help"
        vita.press(button, settle=1)
        closed = vita.shot("o5-closed")[1]
        if drive.focused_cell(closed) is None:
            bad.append(f"{button.lower()} doesn't close the help, back on the menu")
            vita.open_menu()
        elif not same(before[1], closed, BAND, SAME):
            bad.append(f"the panels aren't as before the help, closed with {button.lower()}")
    run.picture("help", SCREEN, shot, ink="help")
    figures = []
    for _ in range(2):
        vita.press("SQUARE", settle=3)
        figures.append(vita.wait_for(lambda r: True, "line in the log").num("music"))
    if figures[0] > 3 or figures[1] < 3:
        bad.append(f"square, then square again: music={figures[0]}%, then {figures[1]}%")
    vita.close_menu()
    return run.verdict(bad, "x, circle and triangle close the help; square stops the music and brings it back")


@test("O6", slots=(1,))
def o6(run):
    vita, bad = run.vita, []
    vita.load(1)
    was = vita.prefs()["language"]
    try:
        for value, name in (("1", "french"), ("2", "german")):
            vita.setting("language", value)
            for page, shot in pages(run).items():
                run.picture(f"{name}-{page.replace(' ', '-')}", PANEL, shot)
            vita.menu_page("options")
            vita.press("SELECT")
            for _ in range(2):
                vita.press("DOWN")
            shot = vita.shot("o6-description")
            run.picture(name + "-save-template", DESCRIPTION, shot, ink="hint")
            vita.open_menu()
            shot = vita.shot("o6-hint")
            run.picture(name + "-hint", HINT, shot, ink="hint")
            vita.press("TRIANGLE", settle=1)
            run.picture(name + "-help", SCREEN, vita.shot("o6-help"), ink="help")
            vita.press("CROSS", settle=1)
            vita.menu_to("quit")
            vita.press("CROSS", settle=0.8)
            shot = vita.shot("o6-quit")
            run.picture(name + "-quit", PANEL, shot)
            if drive.question_focus(shot[1]) != "no":
                raise Refused("Quit doesn't ask its question")
            vita.press("CROSS", settle=0.8)     # No
            if drive.focused_cell(vita.shot("o6-no")[1]) is None:
                bad.append(f"{name}: No doesn't go back to the main list")
            bad += editor_pages(run, name + "-controls")
    finally:
        vita.setting("language", was)
    return run.verdict(bad, "French and German, then the language as before")


@test("O7", slots=(1,))
def o7(run):
    """Nothing gone is back when the pages are those approved for O1."""
    run.vita.load(1)
    for page, shot in pages(run).items():
        run.picture(page.replace(" ", "-"), PANEL, shot, of="O1")
    return run.verdict([], "the five pages, at 960x544")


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
        moved = launch_cursor(vita, "o8-launch")
        if (moved > 0.002) != (want["vita-cursor"] == "yes"):
            bad.append(f"{when}: menu cursor {want['vita-cursor']}, but {moved:.1%} of the main menu "
                       "moves with the stick after the launch")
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
    vita, bad = run.vita, []

    def date():
        time.sleep(3)               # the card keeps dates to two seconds
        return vita.listing()["prefs.txt"][1]

    vita.load(1)
    vita.open_menu()                # the first close since the launch writes them, changed or not
    vita.close_menu()
    was = vita.prefs()["popup-cursors"]
    dates = [date()]
    vita.menu_page("options")
    vita.close_menu()
    dates.append(date())
    if dates[1] != dates[0]:
        bad.append("written with nothing changed")
    try:
        vita.setting("popup-cursors", "no" if was == "yes" else "yes")
        dates.append(date())
        if dates[2] == dates[1]:
            bad.append("the date doesn't change with a setting")
    finally:
        vita.setting("popup-cursors", was)
    return run.verdict(bad, f"dated {dates[0]}; menu opened and closed: {dates[1]}; a setting changed: {dates[2]}")


@test("O11", slots=(1,))
def o11(run):
    vita = run.vita
    vita.load(1)
    time.sleep(1)
    shot = vita.shot("o11-view")
    run.picture("panels", BAND, shot)
    run.picture("target", (600, 300, 900, 360), shot, ink="target")
    vita.open_menu()
    run.picture("main-list", PANEL, vita.shot("o11-menu"), of="O1")
    return run.judge_pictures()


VOLUMES = {"music-level": "96", "sfx-volume": "80", "alog-volume": "90"}    # each one a bar gives


def push_prefs(vita, text, name):
    """prefs.txt replaced, with the game closed, and the game launched again."""
    path = os.path.join(vita.dest, name)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)
    vita.quit()
    vita.ctl("push", "--yes", path, f"{drive.DATA}/prefs.txt")
    vita.launch()


def with_prefs(text, values, drop=()):
    """prefs.txt's text with these keys set (added if missing) and those dropped."""
    lines = [ln for ln in text.splitlines() if ln.split("=")[0].strip() not in (*values, *drop)]
    return "\n".join(lines + [f"{k} = {v}" for k, v in values.items()]) + "\n"


@test("O12", slots=(1, 2, 3, 4, 5, 6, 7))
def o12(run):
    vita, bad = run.vita, []
    with open(vita.pull(f"{drive.DATA}/prefs.txt", "prefs-o12-before.txt"), encoding="utf-8") as f:
        mine = f.read()

    def look(when):
        """The menu opened and closed, then the volumes in prefs.txt and the Audio
        page's bars."""
        vita.open_menu()
        vita.close_menu()
        time.sleep(2)
        now = vita.prefs("prefs-o12.txt")
        bad.extend(f"{when}: {k} is {now.get(k)}, not {v}" for k, v in VOLUMES.items() if now.get(k) != v)
        bars = vita.menu_page("audio")[1].crop(BARS)
        vita.close_menu()
        return bars

    try:
        # a file from before the stretched bar: 72 is the loudness the bar's 96 gives
        push_prefs(vita, with_prefs(mine, {"music-volume": "72"}, drop=("music-level",)), "prefs-o12-old.txt")
        vita.load(1)
        vita.open_menu()
        vita.close_menu()
        time.sleep(2)
        now = vita.prefs("prefs-o12-converted.txt")
        if now.get("music-level") != "96" or "music-volume" in now:
            bad.append(f"music-volume = 72 read as music-level {now.get('music-level')}"
                       + (", music-volume still written" if "music-volume" in now else ""))

        push_prefs(vita, with_prefs(mine, VOLUMES, drop=("music-volume",)), "prefs-o12-volumes.txt")
        first = None
        for slot in range(1, 8):
            vita.load(slot)
            bars = look(f"slot {slot}")
            if first is None:
                first = bars
            if drive.differs(first, bars) > 0.001:
                bad.append(f"slot {slot}: the Audio page's bars aren't where slot 1 put them")
        result, note = n5(run)
        if result != PASS:
            return result, note
        if drive.differs(first, look("New Game")) > 0.001:
            bad.append("New Game: the Audio page's bars aren't where slot 1 put them")

        # the menu closed while a log plays, the music lowered under it
        was = vita.setting("autoplay-logs", "yes")
        try:
            vita.load(7)
            since = vita.mark()
            vita.ctl("stick", "L", 128, 0, 2000)
            vita.wait_for(lambda r: r.num("alogcpu") > 0, "a log playing", 20, since)
            look("a log playing")
            vita.wait_for(lambda r: r.num("alogcpu") == 0 and r.num("music") > 0, "end of the log", 180)
        finally:
            vita.setting("autoplay-logs", was)
    finally:
        push_prefs(vita, mine, "prefs-o12-back.txt")
    return run.verdict(bad, "music-volume 72 read as music-level 96; music 96, effects 80, logs 90 kept "
                            "through slots 1 to 7, a New Game and a log playing")


# The bars' defaults, as in ResetDefaults (Prefs.c); a volume's is its end
BAR_DEFAULTS = {"double-click": "21845", "gamma": "29", "vita-gyro-speed": "5",
                "vita-controller-speed": "10", "music-level": "100"}


@test("O13", slots=(1,))
def o13(run):
    vita, bad, seen = run.vita, [], []
    vita.load(1)
    vita.open_menu()                # the first close since the launch writes them, changed or not
    vita.close_menu()
    time.sleep(2)
    now = vita.prefs("prefs-o13-before.txt")
    off = [f"{k} = {now.get(k)}" for k, v in BAR_DEFAULTS.items() if now.get(k) != v]
    if off:
        return SKIP, "not at the defaults: " + ", ".join(off)

    def bar(page, moves, *presses):
        """Grabs a bar (the focus moved there from the page's first button),
        presses, lets go, closes the menu; prefs.txt after it."""
        vita.menu_page(page)
        for button in moves:
            vita.press(button)
        vita.press("CROSS")
        for button in presses:
            vita.press(button)
        vita.press("CROSS")
        vita.close_menu()
        time.sleep(2)
        return vita.prefs(f"prefs-o13-{len(seen)}.txt")

    def want(key, value, after, page, moves, *presses):
        got = bar(page, moves, *presses)[key]
        seen.append(f"{key} {got}")
        if got != value:
            bad.append(f"{key} is {got} after {after}, not {value}")

    try:
        # the look speeds: one value a press, stopping at 0
        want("vita-gyro-speed", "6", "one press right", "input", ["DOWN"], "RIGHT")
        want("vita-gyro-speed", "5", "one press left", "input", ["DOWN"], "LEFT")
        want("vita-gyro-speed", "0", "six presses left", "input", ["DOWN"], *["LEFT"] * 6)
        want("vita-gyro-speed", "5", "five presses right", "input", ["DOWN"], *["RIGHT"] * 5)
        want("vita-controller-speed", "11", "one press right", "input", ["DOWN", "RIGHT"], "RIGHT")
        want("vita-controller-speed", "10", "one press left", "input", ["DOWN", "RIGHT"], "LEFT")
        # Double-click: away, then back onto the mark, which gives the default itself
        got = bar("input", ["DOWN", "RIGHT", "RIGHT"], *["RIGHT"] * 3)["double-click"]
        seen.append(f"double-click {got}")
        if got == BAR_DEFAULTS["double-click"]:
            bad.append("three presses right don't move Double-click")
        want("double-click", "21845", "three presses left", "input", ["DOWN", "RIGHT", "RIGHT"], *["LEFT"] * 3)
        run.picture("input-defaults", PANEL, vita.menu_page("input"))
        vita.close_menu()
        want("gamma", "29", "two presses right and two left", "options", ["DOWN", "RIGHT"],
             "RIGHT", "RIGHT", "LEFT", "LEFT")
        want("music-level", "100", "two presses left and two right", "audio", [],
             "LEFT", "LEFT", "RIGHT", "RIGHT")
    finally:
        vita.recover()
        now = vita.prefs("prefs-o13-after.txt")
        off = [f"{k} = {now.get(k)}" for k, v in BAR_DEFAULTS.items() if now.get(k) != v]
        if off:
            bad.append("left off its default: " + ", ".join(off))
    return run.verdict(bad, "; ".join(seen))


# ---- S: saving and loading ----

SLOT8 = "savgam07.dat"


CONTROLS = f"{drive.DATA}/controls.txt"
LAYOUT = os.path.join(HERE, "controls.txt")     # the one the tests' presses are for
EDITOR = (0, 104, 960, 544)         # the controls editor, under the overlay


def editor(vita):
    """Opens the controls editor: its shot."""
    vita.page_cell("input", 6)
    vita.press("CROSS", settle=1)
    shot = vita.shot("editor")
    if not drive.in_editor(shot[1]):
        raise Refused("the controls editor didn't open")
    return shot


def editor_pages(run, name):
    """The table and the lists of the actions, on foot and in cyberspace. What is
    wrong after it, the game standing still behind: a list, empty if all is well."""
    vita = run.vita
    vita.page_cell("input", 6)
    before = vita.shot("editor-before")[1]
    run.picture(name, EDITOR, editor(vita), ink="editor")
    vita.press("CROSS")
    run.picture(name + "-list", EDITOR, vita.shot("editor-list"), ink="editor")
    vita.press("CIRCLE")
    vita.press("R")
    run.picture(name + "-cyber", EDITOR, vita.shot("editor-cyber"), ink="editor")
    vita.press("CROSS")
    run.picture(name + "-cyber-list", EDITOR, vita.shot("editor-cyber-list"), ink="editor")
    vita.press("CIRCLE")
    vita.press("CIRCLE", settle=0.8)
    after = vita.shot("editor-closed")[1]
    if drive.lit_cell(after) != 6:
        raise Refused("circle doesn't go back from the editor to the Input page")
    # the panels as they were; the view too, but for what blinks in it
    if as_approved(before.crop(SCREEN), after.crop(SCREEN), SCREEN, BAND):
        return []
    return [f"{name}: the picture isn't as before the editor"]


@test("O14", slots=(1, 5))
def o14(run):
    try:
        return controls_editor(run)
    finally:            # whatever happened, the next test's presses are for LAYOUT
        with open(LAYOUT, "rb") as f:
            layout = f.read()
        if run.vita.content(CONTROLS) != layout:
            run.vita.quit()
            run.vita.ctl("push", "--yes", LAYOUT, CONTROLS)
            run.vita.launch()


def controls_editor(run):
    vita, bad = run.vita, []

    def visit(what, presses, want):
        """The editor opened, these presses, START, which leaves the menu. want: what
        controls.txt then has that it hadn't (None: no such line)."""
        before = vita.controls()
        editor(vita)
        for button in presses:
            vita.press(button)
        vita.shot("o14-" + what.replace(" ", "-"))
        since = vita.mark()
        vita.press("START", settle=1.5)
        vita.wait_for(lambda r: r.playing, "closed menu after START", 10, since + 1)
        now = vita.controls()
        got = {k: now.get(k) for k in before.keys() | now.keys() if before.get(k) != now.get(k)}
        if got != want:
            bad.append(f"{what}: controls.txt has {got}, not {want}")

    def in_play(when):
        """What the changed buttons do, once those of the first three visits are in use."""
        def view(name):
            return vita.shot(name)[1].crop(VIEW)
        standing = view("o14-standing")
        vita.press("TRIANGLE", settle=1.5)
        if same(standing, view("o14-triangle"), (0, 0, *standing.size), 0.12):     # 0.04 for the pipe, 0.28 crouched
            bad.append(f"{when}: triangle doesn't change the stance")
        for _ in range(2):                          # prone, and standing again
            vita.press("TRIANGLE", settle=1.5)
        since = vita.mark()
        vita.press("UP", "SQUARE")                  # both together: the modifier, then the button
        try:
            vita.wait_for(lambda r: r.mode == "1", "full screen", 8, since)
        except RuntimeError:
            bad.append(f"{when}: D-pad up + square doesn't show the full screen view")
        vita.full_screen(False)
        at = vita.stands()
        vita.ctl("stick", "R", 128, 0, 500)         # further, the ceiling is too low (docs/TODO.md)
        now = vita.stands()
        if math.hypot(now[1] - at[1], now[2] - at[2]) < 0.3:
            bad.append(f"{when}: the right stick doesn't walk, the sticks swapped")

    vita.load(1)
    date = vita.stat(CONTROLS)["mtime"]
    bad += editor_pages(run, "controls")
    vita.close_menu()
    if vita.stat(CONTROLS)["mtime"] != date:
        bad.append("controls.txt written with nothing changed")

    # Triangle takes circle's action, from the list's third column to its first; circle in
    # the list changes nothing
    visit("circle in the list", ["DOWN"] * 3 + ["CROSS", "DOWN", "CIRCLE"], {})
    visit("swap", ["DOWN"] * 3 + ["CROSS", "LEFT", "LEFT"] + ["DOWN"] * 8 + ["CROSS"],
          {"foot triangle": "stance_cycle", "foot circle": "next_weapon"})
    visit("second actions", ["DOWN", "DOWN", "RIGHT", "CROSS"] + ["DOWN"] * 9 + ["CROSS"] + ["DOWN"] * 8 + ["SQUARE"],
          {"foot modifier+square": "full_view", "foot modifier+right": "none"})
    visit("sticks and modifier", ["DOWN"] * 12 + ["CROSS", "DOWN", "CROSS"],
          {"foot left_stick": "look", "foot right_stick": "move", "modifier": "up",
           "foot modifier+up": None, "foot modifier+select": "lantern",
           "cyber modifier+up": None, "cyber modifier+select": "none"})
    in_play("at once")
    vita.relaunch()
    vita.load(1)
    in_play("after a launch")
    visit("no button for the menu", ["DOWN"] * 6 + ["SQUARE"], {})

    def reset():
        editor(vita)
        for button in ["DOWN"] * 13 + ["RIGHT", "CROSS", "CROSS"]:
            vita.press(button)
        vita.press("START", settle=1.5)
        return vita.controls()

    # From two layouts, reset gives the same one. Between them, two taps: triangle's
    # action in the table, then Stand in the list
    defaults = reset()
    editor(vita)
    vita.touch(330, 168, settle=0.8)
    vita.touch(120, 265, settle=0.8)
    vita.shot("o14-tapped")
    vita.press("START", settle=1.5)
    tapped = vita.controls().get("foot triangle")
    if tapped != "stand":
        bad.append(f"taps on triangle's action, then on Stand: triangle does {tapped}")
    if reset() != defaults or defaults.get("foot triangle") in ("stance_cycle", "stand") or defaults.get("modifier") == "up":
        bad.append("reset doesn't give the defaults")

    vita.full_screen(True)
    run.picture("controls", EDITOR, editor(vita), ink="editor")
    vita.press("START", settle=1.5)
    if vita.wait_for(lambda r: r.playing, "play after the editor").mode != "1":
        bad.append("the full screen view isn't back after the editor")
    vita.full_screen(False)

    vita.load(5)
    since = vita.mark()
    vita.double_tap(476, 320)                       # the terminal
    vita.wait_for(lambda r: r.in_game and r.place[0].endswith("c"), "cyberspace after the double tap", 20, since)
    time.sleep(1.5)
    run.picture("controls-cyber", EDITOR, editor(vita), ink="editor")
    vita.press("START", settle=1.5)
    vita.wait_for(lambda r: r.playing, "cyberspace after the editor", 10)
    return run.verdict(bad, "swap, second action, clear, sticks and modifier: in the file, at once and after a launch; "
                            "the menu's button kept; reset; taps; full screen and cyberspace")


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
    prompt = vita.save_list.crop(drive.PROMPT)
    vita.press("CIRCLE", settle=1)
    # the line over the slots is "Select which slot...", not "Type name..."
    if drive.differs(prompt, vita.shot("s2-circle")[1].crop(drive.PROMPT)) >= SAME:
        bad.append("the line after circle isn't the slot prompt")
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
    return run.verdict(bad, "circle saves nothing and brings the slot prompt back; nothing and spaces "
                            "save nothing; a name saves")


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
                # to its end: the music comes back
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


def to_keypad_door(vita):
    """From the start room's door (inside, level 1) to the keypad's green door,
    and through it."""
    vita.walk_to(26.7, 23)
    vita.through(0, lambda at: at[2] > 24.3)
    to_keypad_door_from_start_door(vita)


def to_keypad_door_from_start_door(vita):
    """The same from just past the start room's door."""
    for place in ((26, 25.5), (20.5, 25.5), (20.5, 22.6), (21, 21.1)):
        vita.walk_to(*place)
    vita.walk_to(20.34, 20.45, 0.12)
    vita.turn_to(211)                           # the keypad
    look_down_by(vita, 520)
    vita.press("SQUARE", settle=1)
    vita.through(282, lambda at: at[1] < 19.7)


def to_hallway(vita):
    """From there, through the medical room's bulkhead and up the hallway."""
    vita.walk_to(18.3, 20.9)
    vita.walk_to(17.8, 21.7)
    vita.through(0, lambda at: at[2] > 23.2)
    vita.walk_to(17.4, 26)
    vita.walk_to(17.4, 30)


def to_lift(vita):
    """From there, through the second bulkhead (locked at mission 1) and into
    the lift."""
    vita.walk_to(16.5, 33.4)
    vita.walk_to(16.3, 34.65)
    vita.through(0, lambda at: at[2] > 36)
    vita.walk_to(15.55, 36.2)
    vita.through(0, lambda at: at[2] > 37.2)


def ride(vita, level):
    """The lift's panel, already in front, then a floor in the left MFD."""
    vita.press("SQUARE", settle=1.2)
    vita.shot(f"lift-to-{level}")
    since = vita.mark()
    vita.touch(73, {1: 443, 2: 469}[level])
    vita.wait_for(lambda r: r.playing and r.place[0] == str(level), f"level {level}", 20, since)
    time.sleep(1.5)
    frames = [s.num("frame") for s in vita.log_read().spikes(since) if "mfd_handler" in s.raw]
    return max(frames, default=0)


def look_down_by(vita, ms):
    """The view tilted down to its limit, then up ms: the same tilt whatever
    it was (it is kept by a load and by walking)."""
    vita.ctl("stick", "R", 128, 255, 2000)
    vita.ctl("stick", "R", 128, 0, ms)
    time.sleep(0.3)


PANEL_AT = 253                      # heading, from the middle of the lift


@test("A4")
def a4(run):
    vita = run.vita
    was = vita.prefs()["onscreen-help"]
    try:
        return route_a4(run)
    finally:
        # A trigger soon after a New Game turns on-line help off (trigger.c).
        vita.recover()
        vita.setting("onscreen-help", was)


def route_a4(run):
    vita, bad = run.vita, []
    start_easy(run)
    since = vita.mark()
    to_keypad_door(vita)
    to_hallway(vita)
    to_lift(vita)
    crossings, zone, rides = 0, [], []

    def cross(door):
        """Out of the lift and in again: the music's zone changes at its door."""
        for _ in range(3):
            vita.through(180, lambda at: at[2] < door, 950)
            vita.through(0, lambda at: at[2] > door, 950)
        return 6

    crossings += cross(37)
    vita.turn_to(PANEL_AT)
    look_down_by(vita, 580)                     # the panel
    rides.append(ride(vita, 2))
    crossings += cross(40)
    vita.turn_to(PANEL_AT)
    rides.append(ride(vita, 1))
    crossings += cross(37)
    log = vita.log_read()
    rows, spikes = log.seconds(since), log.spikes(since)
    for s in spikes:
        m = re.search(r"([\d.]+):fade_into_location", s.raw)
        # in a ride, it is part of the lift's own freeze
        if m and "mfd_handler" not in s.raw:
            zone.append((float(m[1]), s["at"]))
    slow = [f"the music's change of zone took {ms:.0f} ms at {at} (about 15 expected)" for ms, at in zone if ms > 16]
    if any(r["mcb0"] != "0" or r["amask"] != "60000" for r in rows):
        bad.append("the audio thread isn't kept off core 0 (mcb0, amask)")
    cut = max(r.num("cutwait") for r in rows)
    if cut >= 1:
        bad.append(f"cutwait up to {cut:.2f} ms")
    others = sorted((s.num("frame") for s in spikes if "mfd_handler" not in s.raw), reverse=True)[:3]
    note = (f"{crossings} crossings of a zone's edge, {len(zone)} of them in a spike line"
            + (f" (the music at most {max(zone)[0]:.0f} ms, at {max(zone)[1]})" if zone else "")
            + f"; the lift {rides[0]:.0f} and {rides[1]:.0f} ms; cutwait at most {cut:.2f} ms; "
            f"longest other spikes: {', '.join(f'{f:.0f} ms' for f in others) or 'none'}")
    if slow and not bad:
        return LOOK, "; ".join(slow) + f", compare with the last build. {note}"
    return run.verdict(bad, note)


@test("A5", slots=(1,))
def a5(run):
    vita = run.vita
    vita.load(1)
    was = vita.setting("music", "yes")
    try:
        time.sleep(3)
        since = vita.mark()
        seconds = 60 if run.long else 20
        time.sleep(seconds)
        music = statistics.median(r.num("music") for r in vita.log_read().seconds(since))
        vita.ensure_watch(audio=True)
        film = vita.recording("a5-music", 15)()
    finally:
        vita.setting("music", was)
    note = f"music={music:.1f}% of a core over {seconds} s (about 12 expected)"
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
    faces = vita.stands()[3]
    for name, by in (("right", 90), ("behind", 180), ("left", 270)):
        vita.turn_to((faces + by) % 360)            # free look on from here
        run.picture(name, VIEW, moving=True)
    vita.press("DOWN")
    return run.judge_pictures()


def bridge_on(vita):
    """TEST bridge's force bridge, turned on: at its lever, the crosshair on
    it (free look on), as square uses what is under it."""
    vita.load(4)
    _, x, y, _ = vita.walk_to(23.4, 30.15, 0.15)
    vita.turn_to(math.degrees(math.atan2(23.65 - x, 31 - y)) % 360)
    vita.press("SQUARE", settle=1)


def on_bridge(vita):
    """On its middle, looking along it."""
    vita.walk_to(23.5, 29.5, 0.15)
    vita.walk_to(24.5, 29.5, 0.15)
    vita.turn_to(91)
    standing(vita, 141, "on the bridge")


def under_bridge(vita):
    """Off its south side, round the trench and under it."""
    vita.turn_to(180)
    vita.ctl("stick", "L", 128, 0, 1100)
    vita.walk_to(25.7, 27.3)
    vita.walk_to(25.7, 29.65, 0.15)
    vita.turn_to(255)
    standing(vita, 79, "under the bridge")


def standing(vita, height, where):
    vita.stands()
    if abs(vita.log.last.height - height) > 2:
        raise RuntimeError(f"not {where} (at={vita.log.last['at']})")


@test("R4", slots=(4,))
def r4(run):
    vita, bad, notes = run.vita, [], []

    def look(name):
        """A shot, and the translucent polygons of the view."""
        shot = vita.shot("r4-" + name.replace(" ", "-"))
        vita.stands()
        kinds = dict(k.split(":") for k in vita.log.last["gpukinds"].split(","))
        notes.append(f"{name} {float(kinds['tluc']):.0f}")
        if float(kinds["tluc"]) == 0:
            bad.append(f"no translucent polygon {name}")
        run.picture(name.replace(" ", "-"), VIEW, shot, moving=True)

    bridge_on(vita)
    on_bridge(vita)
    vita.ctl("stick", "R", 128, 255, 400)
    look("on it")
    vita.ctl("stick", "R", 128, 0, 400)
    under_bridge(vita)
    vita.ctl("stick", "R", 128, 0, 300)
    look("under it")
    return run.verdict(bad, "walked on it and under it; translucent polygons: " + ", ".join(notes)
                       + ". Is it coloured once, with what is behind showing through?")


LABEL = (580, 341, 890, 358)        # the name under the cursor, the view's lower right


def yellow(im, box):
    """The pixels of the cursor's yellow text in a box."""
    return sum(1 for p in im.crop(box).getdata() if p[0] > 150 and p[1] > 150 and p[2] < 120)


@test("R6", slots=(6,))
def r6(run):
    vita = run.vita
    vita.load(6)
    # the mutant's name under the cursor is on-line help's: off (a New Game's
    # trigger turns it off, see A4), there's nothing to read
    was = vita.setting("onscreen-help", "yes")
    try:
        if was != "yes":
            vita.load(6)            # the mutant back where the save has it
        return translucent(run)
    finally:
        vita.recover()
        vita.setting("onscreen-help", was)


def translucent(run):
    vita, bad = run.vita, []
    # loaded: the invisible mutant ahead, the cursor on it
    time.sleep(1)
    shot = vita.shot("r6-mutant")
    vita.stands()
    seen = float(dict(k.split(":") for k in vita.log.last["gpukinds"].split(","))["tlucbm"])
    if seen == 0:
        bad.append("no translucent creature drawn (tlucbm=0)")
    if yellow(shot[1], LABEL) < 500:
        bad.append("no name under the cursor")
    run.picture("label", LABEL, shot)
    run.picture("view", VIEW, shot, moving=True)
    return run.verdict(bad, f"tlucbm={seen:.0f}, its name under the cursor. Is nothing solid or doubled "
                            "drawn where it stands?")


def zoom_box(run, name, at):
    """Opens the briefcase by a double tap, on video: the frames that show the
    white box, kept in a folder."""
    vita = run.vita
    wait = vita.recording(name, 4)
    time.sleep(1)
    vita.double_tap(*at)
    film = wait()
    folder = os.path.join(run.dest, name + "-frames")
    os.makedirs(folder, exist_ok=True)
    subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-y", "-ss", "1", "-t", "2", "-i", film, "-vf", "fps=30",
                    os.path.join(folder, "%03d.png")], check=True, timeout=60)
    frames = sorted(os.path.join(folder, f) for f in os.listdir(folder))
    boxed = [f for f in frames if drive.white_box(drive.picture(f))]
    for f in set(frames) - set(boxed):
        os.remove(f)
    return boxed


@test("R2", slots=(1, 3))
def r2(run):
    vita, bad, notes = run.vita, [], []
    vita.load(1)
    vita.free_look_off()
    gamma = vita.prefs()["gamma"]
    for full, case, edge in ((False, (515, 266), (480, 356)), (True, (515, 332), (480, 356))):
        view = "full" if full else "paneled"
        steady = () if full else BAND     # in full screen it all sways
        vita.load(1)
        vita.full_screen(full)
        vita.touch(480, 200)                    # the cursor, away from the icon
        time.sleep(4)                           # "Fullscreen Mode Engaged." goes
        before = vita.shot(f"r2-{view}")[1]
        vita.touch(*edge)
        run.picture(f"{view}-cursor-on-the-edge", SCREEN, vita.shot("r2-cursor"), steady=steady)
        vita.touch(480, 200)
        time.sleep(4)                           # what was touched is named a while
        # in full screen there is no panel under the view, which sways
        if not full and not same(before, vita.shot("r2-cursor-back")[1], BAND, 0.003):
            bad.append(f"{view}: the cursor leaves something on the view's edge")

        vita.menu_page("options")
        vita.press("DOWN")
        vita.press("RIGHT")
        if drive.lit_cell(vita.shot("r2-gamma-bar")[1]) is not None:
            raise Refused("the focus isn't on the Gamma bar")   # the page's only one
        vita.press("CROSS")
        for button in ["RIGHT"] * 3:
            vita.press(button)
        run.picture(f"{view}-gamma", SCREEN, vita.shot("r2-gamma"), steady=steady)
        for button in ["LEFT"] * 3:
            vita.press(button)
        vita.press("CROSS")
        vita.open_menu()
        vita.press("TRIANGLE", settle=1)
        run.picture(f"{view}-help", SCREEN, vita.shot("r2-help"), steady=steady)
        vita.press("CROSS", settle=1)
        vita.close_menu()

        vita.load(1)
        vita.full_screen(full)
        time.sleep(4)
        boxed = zoom_box(run, f"r2-zoom-{view}", case)
        notes.append(f"{view}: zoom box on {len(boxed)} pictures of 30 a second")
        if not boxed:
            bad.append(f"{view}: no zoom box seen")
        time.sleep(4)
        run.picture(f"{view}-after-the-box", SCREEN, vita.shot("r2-after-box"), steady=steady)

        vita.load(3)                            # the map is in its MFD
        vita.full_screen(full)
        vita.touch(890, 525, settle=1.5)
        run.picture(f"{view}-map", SCREEN, vita.shot("r2-map"))
        since = vita.mark()
        vita.touch(895, 498, settle=1)
        vita.wait_for(lambda r: r.playing, "game after the map's DONE", 10, since)
    vita.full_screen(False)
    if vita.prefs()["gamma"] != gamma:
        bad.append(f"the gamma bar didn't come back: {gamma} to {vita.prefs()['gamma']}")
    return run.verdict(bad, "; ".join(notes) + " (no video mail played)")


@test("R3", slots=(1, 3))
def r3(run):
    vita, bad = run.vita, []
    vita.load(1)
    vita.free_look_off()
    vita.load(1)
    time.sleep(1)
    layouts = {False: vita.shot("r3-paneled")[1]}
    vita.full_screen(True)
    time.sleep(4)                               # "Fullscreen Mode Engaged." goes
    full_shot = vita.shot("r3-full")
    layouts[True] = full_shot[1]
    if same(layouts[False], layouts[True], BAND, 0.2):
        return FAIL, "the icon doesn't switch the view"

    def layout(im):
        """Which one the band shows: the full view sways by a few percent."""
        return next((full for full, want in layouts.items() if same(im, want, BAND, 0.08)), None)

    for i in range(6):
        full = i % 2 == 1
        vita.touch(*drive.VIEW_ICON, settle=0)
        if layout(vita.shot("r3-at-once")[1]) is None:      # the old one for a frame is fine
            bad.append(f"switch {i + 1}: a mix of the two layouts")
        time.sleep(0.8)
        settled = vita.shot("r3-settled")
        if layout(settled[1]) != full:
            bad.append(f"switch {i + 1}: not the {'full screen' if full else 'paneled'} layout")
        if i == 0:
            run.picture("paneled", BAND, settled)
    run.picture("full", (0, 170, 960, 544), full_shot, moving=True)
    vita.full_screen(False)

    vita.load(3)
    vita.touch(370, 537)                        # the hardware's page
    vita.double_tap(310, 421)                   # the navigation unit: the compass
    vita.press("DOWN")                          # free look
    headings = []
    for full in (False, True):
        vita.full_screen(full)
        for i in range(4):
            vita.ctl("stick", "R", 230, 128, 500)
            time.sleep(1.2)
            heading = vita.wait_for(lambda r: r.playing, "play").place[3]
            headings.append(f"{heading:.0f}")
            run.picture(f"compass-{'full' if full else 'paneled'}-{heading:.0f}", (0, 60, 960, 360), moving=True)
    vita.press("DOWN")
    vita.full_screen(False)
    return run.verdict(bad, f"six switches; compass at headings {' '.join(headings)} (0 north, 90 east)")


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
            seconds = seconds if run.long else seconds / 2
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


def walking(vita, seconds, full):
    """Medians of the log walking TEST level3's corridor back and forth (free
    look on, turning round at each end), and its slowest second."""
    vita.walk_to(36.2, 27.8, 0.2)
    vita.turn_to(270)
    if full:
        vita.full_screen(True)
    legs = []
    for leg in range(max(2, round(seconds / 6.8))):
        legs += ["stick L 128 0 4800", "wait 200", f"stick R {255 if leg % 2 else 0} 128 1800", "wait 200"]
    since = vita.mark()
    vita.inputs(*legs)
    time.sleep(1.5)
    rows = [r for r in vita.log_read().seconds(since)
            if r.playing and r["checks"] == "0" and r.mode == ("1" if full else "0")][1:-1]
    vita.full_screen(False)
    if len(rows) < seconds / 2:
        raise RuntimeError(f"only {len(rows)} seconds of play in the log, walking")
    m = {f: statistics.median(r.num(f) for r in rows)
         for f in ("fps", "frame_avg", "swapwait", "render3d", "gpuwait", "gpuscenes")}
    m["slowest"] = min(r.num("fps") for r in rows)
    return m


def speed(run, slot, least, spots=(("", None),), how=None, floor=0):
    """Standing where a save loads or at places reached from there (what goes
    to each), paneled then full screen. how: what measures instead of
    standing; floor: the slowest second wanted, if how gives it. On-line help off: it costs 3 to 5 fps
    in the heavy places, and TESTING.md's figures are without it."""
    vita, notes, slow, seconds = run.vita, [], False, 60 if run.long else 20
    vita.load(slot)
    was = {k: vita.setting(k, v) for k, v in (("profile", "timings"), ("profile-variants", "one"),
                                              ("onscreen-help", "no"))}
    vita.load(slot)
    try:
        for where, go in spots:
            if go:
                go(vita)
            for full in (False, True):
                m = vita.without_video(lambda: (how or measure)(vita, seconds, full))
                slow |= m["fps"] < least or m.get("slowest", least) < floor
                notes.append(where + ("full screen: " if full else "paneled: ")
                             + " ".join(f"{k}={v:.2f}" for k, v in m.items()))
    finally:
        vita.full_screen(False)
        for k, v in was.items():
            vita.setting(k, v)
    note = "; ".join(notes)
    if slow:
        under = f"under {least} fps" + (f", or a second under {floor}" if floor else "")
        return LOOK, f"{under}, compare with the last build at the same spot. {note}"
    return PASS, note


@test("P1", slots=(1,))
def p1(run):
    return speed(run, 1, 59.5)


@test("P2", slots=(2,))
def p2(run):
    def door(vita):
        vita.load(2)        # standing, it slides a little, then the frame is in the way
        vita.walk_to(17.8, 21.87, 0.1)
        vita.turn_to(0)

    def behind(vita):
        vita.walk_to(18.7, 23.36, 0.1)
        vita.turn_to(0)
    return speed(run, 2, 57, (("where it loads, ", None), ("at the door, ", door), ("behind it, ", behind)))


@test("P3", slots=(4,))
def p3(run):
    def on(vita):
        bridge_on(vita)
        on_bridge(vita)

    def under(vita):
        under_bridge(vita)
        vita.ctl("stick", "R", 128, 0, 600)
    return speed(run, 4, 59.5, (("on the bridge, ", on), ("under it, ", under)))


@test("P4", slots=(6,))
def p4(run):
    return speed(run, 6, 59, how=walking, floor=50)


def named(spike):
    """What a spike line's notes name first, e.g. "fade_into_location"."""
    m = re.search(r"notes=[\d.]+:([^;( ]+)", spike.raw)
    return m[1] if m else "?"


@test("P5", slots=(1, 7))
def p5(run):
    vita, bad = run.vita, []
    vita.load(1)
    vita.free_look_off()
    vita.load(1)
    time.sleep(1)
    since, began = vita.mark(), time.time()
    vita.double_tap(515, 266)                       # the briefcase
    time.sleep(1.5)
    vita.ctl("run", WALK)                           # through the start room's door
    to_keypad_door_from_start_door(vita)
    to_hallway(vita)
    log = vita.log_read()
    played = [(log.seconds(since), log.spikes(since))]
    # The mail: TEST log's, as A1. It needs the data reader, on the floor in TEST start.
    vita.load(7)
    since = vita.mark()
    vita.ctl("stick", "L", 128, 0, 2000)
    vita.wait_for(lambda r: r.num("alogcpu") > 0, "the mail playing", 20, since)
    # To its end: the menu shut during a log saves the music's lowered volume.
    vita.wait_for(lambda r: r.num("alogcpu") == 0 and r.num("music") > 0, "end of the mail", 180, since)
    log = vita.log_read()
    played.append((log.seconds(since), log.spikes(since)))
    seconds = sum(len([r for r in rows if r.playing]) for rows, _ in played)
    spikes = [s for _, ss in played for s in ss]
    loaded = [s for s in spikes if s.num("resload") > 0 or s.num("sndload") > 0]
    if loaded:
        bad.append(f"art or sound loaded in a stutter: {named(loaded[0])} ({loaded[0]['frame']} ms)")
    rate = len(spikes) / (seconds / 60)
    longest = sorted(spikes, key=lambda s: -s.num("frame"))[:3]
    note = (f"{len(spikes)} spike lines in {seconds} s of play, {rate:.1f} a minute; longest: "
            + (", ".join(f"{s.num('frame'):.0f} ms ({named(s)})" for s in longest) or "none")
            + f"; {time.time() - began:.0f} s in all")
    if bad or rate > 1.5:
        return LOOK, "; ".join(bad + [note])
    return PASS, note


CROSSHAIR = (480, 271)              # in full screen, as cyberspace is
# The right stick turns and pitches at once in cyberspace, faster the further
# it is pushed: steer at half (200 or 56 of 0-255), about as fast as the old
# free look at full. How fast the exit's middle moves on the picture, in pixels
# a millisecond, each way (pushes of 100 to 300 ms at the Input page's default
# look speed, measured on the Vita on 2026-12-23): the turn right is faster
# than the left, the pitch with the stick up faster than down.
STEER_RIGHT, STEER_LEFT = 200, 56
TURN_SPEED = {STEER_RIGHT: 0.84, STEER_LEFT: 0.65}
PITCH_SPEED = {STEER_RIGHT: 0.65, STEER_LEFT: 0.77}
# Where to look for the exit, a move at a time when it isn't in sight: it is
# behind the arrival point and above it (R5). Turn round, pitch up, then a
# wider search: full turns at other pitches. The turn round and the pitch are
# those that brought it near the middle in the runs of 2026-12-23 (seen at the
# top left edge after eight 390 ms turns and four 190 ms pitches: 600 ms of
# turn less, one pitch more).
SEARCH = ([("R", STEER_RIGHT, 128, 390)] * 6 + [("R", STEER_RIGHT, 128, 190)]
          + [("R", 128, STEER_LEFT, 190)] * 5
          + ([("R", STEER_RIGHT, 128, 580)] * 11 + [("R", 128, STEER_RIGHT, 380)]) * 3)


def leave_cyberspace(vita):
    """Out by the exit, steering on the picture: its pyramids' middle brought
    to the crosshair, then forward. The first line back in the station, or
    None if it isn't found."""
    vita.ctl("stick", "L", 128, 0, 300)             # forward, away from it
    search = iter(SEARCH)
    for step in range(len(SEARCH) + 40):
        row = vita.wait_for(lambda r: True, "line in the log")
        if not row.place[0].endswith("c"):
            return row
        star = drive.exit_star(vita.shot("p6-cyber")[1])
        if star:
            dx, dy = star[0] - CROSSHAIR[0], star[1] - CROSSHAIR[1]
            turn = STEER_RIGHT if dx > 0 else STEER_LEFT
            pitch = STEER_RIGHT if dy > 0 else STEER_LEFT
            moves = ([("R", turn, 128, int(min(390, abs(dx) / TURN_SPEED[turn])))] if abs(dx) > 30 else []) \
                + ([("R", 128, pitch, int(min(380, abs(dy) / PITCH_SPEED[pitch])))] if abs(dy) > 30 else [])
            moves = moves or [("L", 128, 0, 300)]  # pushed up: forward
        else:
            move = next(search, None)
            if move is None:
                return None
            moves = [move]
        for move in moves:
            vita.ctl("stick", *move)
        time.sleep(0.6)
    return None


@test("P6", slots=(5,))
def p6(run):
    vita = run.vita
    was = vita.prefs()["onscreen-help"]
    try:
        return loading(run)
    finally:
        vita.recover()                  # a trigger after a New Game (A4)
        vita.setting("onscreen-help", was)


def loading(run):
    vita, bad, times, slow = run.vita, [], [], []

    def took(what, since, about, over, more=""):
        # The help screen of a new game waits for x in olh_overlay: not a freeze.
        ms = longest(s for s in vita.log_read().spikes(since) if named(s) != "olh_overlay")
        times.append(f"{what} {ms:.0f} ms{more}")
        if ms == 0 or ms > 3000:
            bad.append(f"{what}: " + ("no spike line" if ms == 0 else "a freeze of seconds"))
        elif ms > over:
            slow.append(f"{what} {ms:.0f} ms (about {about})")
        return ms

    new_game(run)
    vita.clear_field()
    vita.type("tester")
    confirm_name(run, "p6-name")
    since = vita.mark()
    start_game(run)
    time.sleep(1.5)
    took("New Game", since, 850, 1100)
    vita.save_keyboard()
    since = confirm_save(run, "autotest")
    took("save", since, 900, 1600, " (880 to 1540 seen in S3)")
    since = vita.mark()
    vita.load(drive.SCRATCH_SLOT)
    time.sleep(1.5)
    took("load", since, 700, 1100)
    vita.load(5)
    vita.free_look_off()
    vita.load(5)
    time.sleep(1)
    since = vita.mark()
    vita.double_tap(476, 320)                       # the terminal
    vita.wait_for(lambda r: r.in_game and r.place[0].endswith("c"), "cyberspace after the double tap", 20, since)
    time.sleep(1.5)
    took("into cyberspace", since, 800, 1000)
    since, began = vita.mark(), time.time()
    back = leave_cyberspace(vita)
    if back is None:
        vita.shot("p6-lost")
        times.append("out: the exit not found, take it by hand (R5)")
        slow.append("the exit not found")
    else:
        time.sleep(1.5)
        took("out", since, 500, 700, f" (after {time.time() - began:.0f} s of flying)")
    note = "; ".join(times) + "; the lift: A4 measures it"
    if slow and not bad:
        return LOOK, "; ".join(slow) + f": compare with the last build. {note}"
    return run.verdict(bad, note)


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


@test("P8", slots=(2,))
def p8(run):
    """Quits to the main menu from TEST hallway's door after standing there,
    paneled and full screen in turn, with a setting changed in the same
    opening of the menu: the quit writes prefs.txt, as in S7c's freeze. The
    view is put back to paneled just before the menu, whose shots are read
    over the panel."""
    vita, bad, look = run.vita, [], []
    rounds, stand = (10, 60) if run.long else (6, 30)
    flip = {"yes": "no", "no": "yes"}
    vita.load(2)
    was = {k: vita.setting(k, v) for k, v in (("profile", "timings"), ("profile-variants", "one"),
                                              ("onscreen-help", "no"))}
    popup = now = vita.prefs()["popup-cursors"]
    first = vita.mark()
    quits = []
    try:
        for i in range(rounds):
            full = i % 2 == 1
            vita.load(2)
            vita.walk_to(17.8, 21.87, 0.1)
            vita.turn_to(0)
            if full:
                vita.full_screen(True)
            time.sleep(stand)
            if full:
                vita.full_screen(False)
            vita.page_cell(*vita.SETTINGS["popup-cursors"])
            vita.press("CROSS")
            vita.press("CIRCLE", settle=0.8)
            since = vita.mark()
            began = time.time()
            vita.to_main_menu(opened=True)
            took = time.time() - began
            now = flip[now]
            frame = longest(vita.log_read().spikes(since))
            quits.append((full, took, frame))
            if vita.prefs()["popup-cursors"] != now:
                bad.append(f"round {i + 1}: prefs.txt doesn't have the change: the quit didn't write it")
            if frame > 3000 or took > 10:
                bad.append(f"round {i + 1}: the quit froze ({frame:.0f} ms frame, {took:.1f} s to the main menu)")
            elif frame > 1500:
                look.append(f"round {i + 1}: a {frame:.0f} ms frame at the quit (0.47 s as a rule)")
    finally:
        vita.recover()
        vita.load(2)
        if now != popup:
            vita.setting("popup-cursors", popup)
        for k, v in was.items():
            vita.setting(k, v)
    log = vita.log_read()
    rows = log.seconds(first)
    stalls = [r for r in log.lines[first:] if r.kind == "stall"]
    io = max(r.num("logio") for r in rows)
    drops = rows[-1].num("logdrop") - rows[0].num("logdrop")
    if drops:
        bad.append(f"{drops:.0f} lines of the log dropped")
    if io > 3000:
        bad.append(f"a write of the log took {io:.0f} ms")
    elif io > 2000:
        look.append(f"a write of the log took {io:.0f} ms")
    for s in stalls:
        held = max(s.num("wrms"), s.num("mainms"))
        # the main thread's own long frames (a save, a load over a second) aren't the card's
        if s.num("wrms") == 0 and held <= 1500:
            continue
        line = s.raw[:400]
        if held > 3000:
            bad.append(f"a stall of {held:.0f} ms: {line}")
        else:
            look.append(f"a stall of {held:.0f} ms: {line}")
    ms = [f for _, _, f in quits]
    secs = [t for _, t, _ in quits]
    note = (f"{len(quits)} quits ({sum(f for f, _, _ in quits)} from full screen), longest frame "
            f"{max(ms):.0f} ms (median {statistics.median(ms):.0f}), {max(secs):.1f} s to the main menu "
            f"at most (polled); logio {io:.0f} ms at most, {len(stalls)} stall lines "
            f"({sum(1 for s in stalls if s.num('wrms') > 0)} of the writer)")
    if bad:
        return run.verdict(bad, note)
    if look:
        return LOOK, "; ".join(look) + f" ({note})"
    return run.verdict(bad, note)


# ---- F: fixed bugs ----

@test("F1", slots=(3,))
def f1(run):
    vita, bad = run.vita, []
    vita.load(3)
    vita.free_look_off()
    vita.load(3)
    time.sleep(1)
    panel = (480, 260)
    result = (722, 396, 930, 530)               # the MFD at the right
    vita.double_tap(*panel)
    time.sleep(1.5)
    opened = vita.shot("f1-opened")[1]
    vita.touch(440, 537, settle=1)              # the general items' page
    vita.double_tap(330, 421)                   # the logic probe, on the cursor
    time.sleep(2)
    vita.double_tap(*panel)
    time.sleep(2)
    solved = vita.shot("f1-solved")
    run.picture("solved", result, solved)
    if same(opened, solved[1], result, 0.005):
        return FAIL, "the probe doesn't solve the panel"
    vita.wait_for(lambda r: r.playing, "game after the probe")
    vita.save_keyboard()
    confirm_save(run, "autotest")
    vita.load(drive.SCRATCH_SLOT)
    time.sleep(1)
    vita.double_tap(*panel)
    time.sleep(1.5)
    if not same(solved[1], vita.shot("f1-loaded")[1], result, 0.005):
        bad.append("the panel isn't solved any more after the load")
    return run.verdict(bad, "solved by the probe, and still after a save and a load")


@test("F2", slots=(1,))
def f2(run):
    vita, rounds, back = run.vita, 10 if run.long else 3, []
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
        rows = [f"| {t} | {when[:10]} | {commit} | profile |" for t in passed]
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
        name = p["ref"]
        drive.picture(os.path.join(dest, p["shot"])).crop(p["box"]).save(os.path.join(REFS, name))
        print(("replaced " if p["same"] is False else "approved ") + name)
        done += 1
    print(f"{done} pictures in {os.path.relpath(REFS)}")
    return 0 if done else 1


# ---- choosing the tests ----

def minutes(ids):
    """"about 12 min" for these tests, starting and quitting the game included."""
    total = sum(SECONDS.get(t, 60) for t in ids) + 60
    return f"about {total // 3600} h {total % 3600 // 60:02d} min" if total >= 3600 else f"about {total / 60:.0f} min"


def parse_only(text, tests):
    """--only's IDs: (those of tests, the words that aren't any)."""
    ids, unknown = set(), []
    for word in filter(None, (w.strip().upper() for w in text.split(","))):
        m = re.fullmatch(r"([A-Z])(?:(\d+)(?:-\1?(\d+))?)?", word)
        first, last = (int(m[2] or 0), int(m[3] or m[2] or 999)) if m else (0, 0)
        found = {t for t, _ in tests if m and t[0] == m[1] and first <= int(t[1:]) <= last}
        ids |= found
        if not found:
            unknown.append(word)
    return ids, unknown


# The files behind each row of docs/TESTING.md's "Which tests for which change":
# the row's first words, and what their paths match. Any other file of the
# game, its build's too, calls for the quick pass.
FILES = (
    ("`src/MacSrc/VitaGpu.c`", r"MacSrc/VitaGpu|Libraries/(3D|2D)/|GameSrc/(Headers/)?(fr[a-z0-9]+|render|rendtool|gamerend|"
                               r"star|view360|textmaps|citmat)\.[ch]$|GameSrc/(Headers/)?FrUtils"),
    ("The smooth shadows", r"ShadeLut|GameSrc/(Headers/)?(frsetup|frterr)\."),
    ("The HUD", r"GameSrc/(Headers/)?(hud|hudobj|hudkeep|gr2ss|fullscrn|invent|status|vitals|sideicon|leanmetr|"
                r"[a-z]*mfd[a-z]*|target|viewhelp)\.|Libraries/2D/Source/string/"),
    ("`src/GameSrc/wrapper.c`", r"GameSrc/(Headers/)?wrapper\."),
    ("`src/GameSrc/setup.c`", r"GameSrc/(Headers/)?(setup|cutsloop)\."),
    ("`src/Libraries/INPUT", r"Libraries/(INPUT|UI)/|GameSrc/(Headers/)?(input|mouselook|hkeyfunc|vitapad(_edit)?|"
                             r"mainloop)\."),
    ("Saving", r"GameSrc/(Headers/)?(filecopy|gamewrap|saveload|archiveformat|resimage|objload)\.|Libraries/(RES|LZW)/"),
    ("`src/MacSrc/Prefs.c`", r"MacSrc/Prefs\."),
    ("Sound, music", r"GameSrc/(Headers/)?(audiolog|musicai|mlimbs|digifx|sndcall|bark|email|vmail)\.|"
                     r"MacSrc/(MacTune|SDLSound|Xmi)|MusicSrc/|Libraries/(adlmidi|SND|AFILE)/"),
    ("Start-up", r"MacSrc/(Shock|InitMac|Modding)\.|GameSrc/(Headers/)?init\."),
    ("The profile build", r"vprof\."),
    ("The help screen", r"GameSrc/(Headers/)?olh"),
    ("Any language string", r"GameSrc/(Headers/)?(gamestrn|wrapper|vitapad_edit)\."),
)
GAME_FILES = r"^(src/|vita/|CMakeLists\.txt$|build\.sh$)"


def for_change(ref, tests):
    """The tests for the files changed, as docs/TESTING.md lists them, and
    prints why: their IDs, or None when there is nothing to run."""
    def git(*args):
        r = subprocess.run(["git", "-C", ROOT, *args], capture_output=True, text=True)
        if r.returncode:
            raise ValueError(r.stderr.strip().splitlines()[0])
        return r.stdout.splitlines()

    new = git("ls-files", "--others", "--exclude-standard")
    if ref:
        base = git("merge-base", ref, "HEAD")[0]        # what a branch got since doesn't count
        files, what = git("diff", "--name-only", base, "--") + new, f"since {ref}"
    else:
        files, what = git("diff", "--name-only", "HEAD", "--") + new, "not committed yet"
        if not any(re.search(GAME_FILES, f) for f in files):
            files, what = git("diff", "--name-only", "HEAD~1", "HEAD", "--"), "in the last commit"
    files = sorted({f for f in files if re.search(GAME_FILES, f)})
    if not files:
        print(f"no file of the game changed {what}: nothing to test. For a longer way back, "
              "--for-change REF (a commit, a branch)")
        return None

    with open(os.path.join(ROOT, "docs", "TESTING.md"), encoding="utf-8") as f:
        table = f.read().split("## Which tests for which change", 2)[-1].split("\n## ")[0]
    rows = re.findall(r"^\| (.+?) \| (.+?) \|$", table, re.M)
    ids = set()
    print(f"changed {what}:")
    for path in files:
        mine = [row for row, pattern in FILES if re.search(pattern, path)]
        for row in mine:
            found = [text for start, text in rows if start.startswith(row)]
            if len(found) != 1:
                raise ValueError(f"no row \"{row}...\" in docs/TESTING.md's table")
            for group, first, last in re.findall(r"\b([A-Z])(\d+)(?: to [A-Z](\d+))?", found[0]):
                ids |= {f"{group}{n}" for n in range(int(first), int(last or first) + 1)}
        if not mine:
            ids |= set(QUICK)
        print(f"  {path}: " + (", ".join(row.strip("`") for row in mine) or "the quick pass"))
    known = {t for t, _ in tests}
    other = sorted((t for t in ids if t not in RUN), key=lambda t: (t[0], int(t[1:])))
    if other:
        print("also for this change, but not by this script: " + ", ".join(other))
    return ids & known & set(RUN)


def pick(tests, ticked):
    """A list to tick tests in: the IDs chosen, or None if it was left."""
    import curses

    def show(window):
        curses.curs_set(0)
        on, at, top = set(ticked), 0, 0
        while True:
            height, width = window.getmaxyx()
            rows = max(height - 4, 1)
            top = min(max(top, at - rows + 1), at)
            window.erase()

            def line(y, text, how=curses.A_NORMAL):
                if 0 <= y < height:
                    window.addnstr(y, 0, text, width - 1, how)

            chosen = [t for t, _ in tests if t in on]
            line(0, f"{len(chosen)} of {len(tests)} tests" + (f", {minutes(chosen)}" if chosen else ""), curses.A_BOLD)
            for y, (tid, title) in enumerate(tests[top:top + rows]):
                line(y + 2, f" [{'x' if tid in on else ' '}] {tid:4} {title[:46]:46} {SECONDS.get(tid, 60) / 60:4.1f} min"
                     + ("  quick pass" if tid in QUICK else ""),
                     curses.A_REVERSE if top + y == at else curses.A_NORMAL)
            line(height - 1, "space: tick   g: its group   a: all   n: none   k: quick pass   Enter: run   q: leave")
            window.refresh()

            key = window.getch()
            tid = tests[at][0]
            if key in (curses.KEY_UP, curses.KEY_DOWN, curses.KEY_PPAGE, curses.KEY_NPAGE, curses.KEY_HOME, curses.KEY_END):
                at += {curses.KEY_UP: -1, curses.KEY_DOWN: 1, curses.KEY_PPAGE: -rows, curses.KEY_NPAGE: rows,
                       curses.KEY_HOME: -len(tests), curses.KEY_END: len(tests)}[key]
                at = min(max(at, 0), len(tests) - 1)
            elif key == ord(" "):
                on ^= {tid}
                at = min(at + 1, len(tests) - 1)
            elif key == ord("g"):
                group = {t for t, _ in tests if t[0] == tid[0]}
                on = on - group if group <= on else on | group
            elif key == ord("a"):
                on = {t for t, _ in tests}
            elif key == ord("n"):
                on = set()
            elif key == ord("k"):
                on = {t for t, _ in tests if t in QUICK}
            elif key in (10, 13, curses.KEY_ENTER) and chosen:
                return set(chosen)
            elif key in (ord("q"), 27):
                return None

    os.environ.setdefault("ESCDELAY", "25")
    return curses.wrapper(show)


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


def test_controls(vita):
    """The buttons as the tests press them, over the user's own layout if they say
    so: the game's own editor may have changed any of them."""
    mine = os.path.join(vita.dest, "before", "controls.txt")
    if os.path.exists(mine):
        if drive.sha256(mine) == drive.sha256(LAYOUT):
            return
        print(f"{CONTROLS} isn't the tests' layout, {os.path.relpath(LAYOUT, ROOT)}; yours is copied to {mine}")
        if not ask("Use the tests' layout for this run? Yours is put back at the end."):
            raise Stop("the tests press the buttons of their own layout. Answer yes in a terminal, or, with the "
                       f"game closed:\n  {vita.tool} push {LAYOUT} {CONTROLS}\nand after the run:\n"
                       f"  {vita.tool} push {mine} {CONTROLS}")
    vita.ctl("push", "--yes", LAYOUT, CONTROLS)


def controls_back(vita, notes):
    """The user's own layout again, as said when the run began."""
    mine = os.path.join(vita.dest, "before", "controls.txt")
    if not os.path.exists(mine):
        return
    try:
        with open(mine, "rb") as f:
            text = f.read()
        if vita.content(CONTROLS) == text:
            return
        vita.ctl("push", "--yes", mine, CONTROLS)
        if vita.content(CONTROLS) != text:
            raise RuntimeError("not the same read back")
        print("your controls.txt is back (the game reads it when it starts)")
    except (Stop, RuntimeError, OSError) as e:
        notes.append(f"Your controls.txt wasn't put back ({e}). With the game closed:\n  {vita.tool} push {mine} {CONTROLS}")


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
                try:
                    entry["result"], entry["note"] = RUN[tid](run)
                except Lost as e:
                    print(f"(again: {e})", end=" ", flush=True)
                    run.pictures = [p for p in run.pictures if p["test"] != tid]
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
                try:
                    path, _ = run.vita.shot(tid.lower() + "-error")
                    entry["note"] += f" (as it stopped: {os.path.basename(path)})"
                except Exception:       # noqa: BLE001
                    pass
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
    p.add_argument("--for-change", nargs="?", const="", metavar="REF")
    p.add_argument("--pick", action="store_true")
    p.add_argument("--long", action="store_true")
    p.add_argument("--dest")
    p.add_argument("--install", action="store_true")
    p.add_argument("--approve", metavar="DIR")
    p.add_argument("--list", action="store_true")
    args = p.parse_args()
    if args.help:
        print(__doc__.strip())
        return 0

    tests = catalogue()
    only, unknown = parse_only(args.only, tests)
    if unknown:
        print(f"not (auto) tests of docs/TESTING.md: {', '.join(unknown)}", file=sys.stderr)
        return 2
    if args.approve:
        return approve(args.approve, only)
    if args.for_change is not None:
        try:
            only = for_change(args.for_change, tests)
        except ValueError as e:
            print(f"--for-change: {e}", file=sys.stderr)
            return 2
        if not only:
            return 0
    if args.pick:
        if not sys.stdin.isatty() or not sys.stdout.isatty():
            print("--pick needs a terminal: use --only", file=sys.stderr)
            return 2
        only = pick([t for t in tests if t[0] in RUN], only or (set(QUICK) if args.quick else set()))
        if only is None:
            return 0
        if only == set(QUICK):
            only, args.quick = set(), True      # the quick pass itself, in its own order
    if only:
        chosen = [t for t in tests if t[0] in only]
    elif args.quick:
        chosen = sorted((t for t in tests if t[0] in QUICK), key=lambda t: QUICK.index(t[0]))
    else:
        chosen = tests
    if args.list:
        for tid, title in chosen:
            print(f"{tid:4} {title}" + (" [quick pass]" if tid in QUICK else "")
                  + (f" ({SECONDS.get(tid, 60) / 60:.1f} min)" if tid in RUN else f" ({LATER})"))
        mine = [t for t, _ in chosen if t in RUN]
        print(f"{len(mine)} tests to run, {minutes(mine)}" if mine else "none of them is automated yet")
        return 0

    now = datetime.datetime.now()
    dest = os.path.abspath(args.dest or f"/tmp/systemshock-tests-{now:%Y%m%d-%H%M}")
    os.makedirs(dest, exist_ok=True)
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(1))
    results, about = [], {"when": f"{now:%Y-%m-%d %H:%M}", "commit": None, "stopped": None, "notes": [],
                          "quick": args.quick and not only}
    vita = run = None
    try:
        vita = Vita(dest)
        run = Run(vita, dest, args.long)
        vita.check_alive()
        if args.install:
            install(vita)
        about["commit"] = run.commit = vita.installed_commit()
        print(f"installed profile build: {about['commit'] or 'commit unknown'}; results in {dest}")
        vita.backup()
        test_controls(vita)
        missing = vita.no_slots = test_saves(vita)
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
            controls_back(vita, about["notes"])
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
