"""Drives the game on the Vita for run-auto.py: vitactl, the profiler's log,
what a screenshot shows, the menus, starting and quitting.

The readers (Log.feed, focused_cell, selected_slot, save_name...) work on
plain text, pictures and files, so readers_test.py checks them on the PC.
"""
import datetime
import functools
import glob
import hashlib
import importlib.util
import io
import math
import os
import re
import struct
import subprocess
import sys
import time

from PIL import Image, ImageChops, ImageFilter, ImageStat

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
DATA = "ux0:data/systemshock"
LOG = DATA + "/profile.txt"
APPS = {"game": "SHOK00001", "profile": "SHOK00002"}
SAVES = os.path.join(HERE, "saves")     # the test saves, slots 1 to 7
SCRATCH_SLOT = 8        # the only slot ever saved to (docs/TESTING.md)


class Stop(Exception):
    """The run can't go on: the Vita is gone, a save changed, a freeze."""


class Lost(Exception):
    """A recording wasn't written: the tool's fault, not the game's. The test
    is played once more."""


class Refused(Exception):
    """An input wasn't sent: the screen isn't the one it is meant for."""


# ---- the profiler's log ----

FIELD = re.compile(r"(\w+)=([^\s|]+)")
MENU, INTRO = "4", "6"          # mode= (src/GameSrc/Headers/mainloop.h)
IN_GAME = ("0", "1", "3")       # paneled, full screen, cyberspace


class Row(dict):
    """A line of profile.txt. kind: t (a second), spike, late."""
    kind = raw = ""

    def num(self, field, part=0):
        """part 0: the average, 1: the most in a frame."""
        return float(self[field].split("/")[part].rstrip("%KBM"))

    @property
    def mode(self):
        return self.get("mode", "")

    @property
    def in_game(self):
        return self.mode in IN_GAME and self.get("at", "-") != "-"

    @property
    def paused(self):
        """The in-game menu is open (or a question, the save list...)."""
        return self.in_game and all(self.get(f) == "0.00/0.00" for f in ("sim", "render3d"))

    @property
    def playing(self):
        """A whole second of play: the second a menu opens or shuts in has
        some play in it, and isn't told apart here."""
        return self.in_game and not self.paused

    @property
    def place(self):
        """(level, x, y, heading), or None outside the game. The level ends
        in c in cyberspace."""
        m = re.match(r"(\d+c?):([\d.-]+),([\d.-]+),[\d.-]+@([\d.-]+)", self.get("at", ""))
        return (m[1], float(m[2]), float(m[3]), float(m[4])) if m else None

    @property
    def height(self):
        """The floor the player stands on, as at= gives it."""
        return int(re.match(r"\d+c?:[\d.-]+,[\d.-]+,(\d+)", self["at"])[1])


class Log:
    """profile.txt, from where it was when the run began."""

    def __init__(self):
        self.lines, self.rest, self.heads = [], "", []

    def feed(self, text):
        """More of the file; a last line not whole yet waits for its end."""
        parts = (self.rest + text).split("\n")
        self.rest = parts.pop()
        for raw in parts:
            kind = raw.split("=")[0] if raw.startswith("t=") else raw.split(" ")[0]
            if kind in ("t", "spike", "late", "stall"):
                row = Row(FIELD.findall(raw))
                row.kind, row.raw = kind, raw
                self.lines.append(row)
            elif kind == "fixdiv_check":        # a session begins
                self.heads.append([raw])
            elif kind == "gpu:" and self.heads:
                self.heads[-1].append(raw)

    def seconds(self, since=0):
        return [r for r in self.lines[since:] if r.kind == "t"]

    def spikes(self, since=0):
        return [r for r in self.lines[since:] if r.kind == "spike"]

    @property
    def last(self):
        return next((r for r in reversed(self.lines) if r.kind == "t"), None)


# ---- what a picture shows ----

def picture(path):
    with Image.open(path) as im:
        return im.convert("RGB")


# The in-game menu's grid: three rows of three, in the middle panel.
CELLS = [(264 + 144 * c, 396 + 44 * r, 408 + 144 * c, 440 + 44 * r)
         for r in range(3) for c in range(3)]
MAIN_LIST = ("save", "load", "audio", "input", "options", "quit", "profiler")
MAIN_MENU = ("intro", "new", "credits", "continue")


def button(im, cell):
    """"lit" for the focused button at a place of the grid, "plain" for
    another one, None where there is none: by its frame's top line, the same
    over the panel, the full screen view and cyberspace."""
    x, y = CELLS[cell][0], CELLS[cell][1] + 4
    frame = [im.getpixel((x + dx, y)) for dx in range(16, 130, 6)]
    lit = sum(1 for p in frame if p[0] > 145 and p[1] > 200 and p[2] < 130)
    plain = sum(1 for p in frame if 75 < p[0] < 135 and 145 < p[1] < 200 and p[2] < 110)
    most = 0.9 * len(frame)
    return "lit" if lit > most else "plain" if plain > most else None


def focused_cell(im):
    """The main list's focused entry, or None if this isn't the main list."""
    states = [button(im, i) for i in range(9)]
    used, empty = states[:len(MAIN_LIST)], states[len(MAIN_LIST):]
    if used.count("lit") != 1 or used.count("plain") != len(used) - 1 or any(empty):
        return None
    return MAIN_LIST[used.index("lit")]


def lit_cell(im):
    """The focused button's place in the grid (0 to 8), on any page; the first
    one for a button as wide as the row (Input's Controls)."""
    lit = [i for i in range(9) if button(im, i) == "lit"]
    return lit[0] if len(lit) == 1 or lit in ([0, 1, 2], [3, 4, 5], [6, 7, 8]) else None


def question_focus(im):
    """"no" or "yes" on a question (No above Yes, in the middle column)."""
    states = [button(im, i) for i in range(9)]
    if any(s for i, s in enumerate(states) if i not in (1, 4)):
        return None
    return {("lit", "plain"): "no", ("plain", "lit"): "yes"}.get((states[1], states[4]))


def white(im, box, least=180):
    """The white pixels in box: (how many, the last one's x)."""
    part = im.crop(box)
    count, last = 0, None
    for i, p in enumerate(part.getdata()):
        if min(p) > least:
            count += 1
            x = box[0] + i % part.width
            last = x if last is None else max(last, x)
    return count, last


def selected_slot(im):
    """The save list's focused slot (1 to 8): its name is the only white one."""
    lit = []
    for i in range(8):
        y = round(400 + i * 114 / 7)
        if white(im, (264, y, 690, y + 12))[0] > 100:
            lit.append(i + 1)
    return lit[0] if len(lit) == 1 else None


PROMPT = (264, 379, 690, 394)   # the message line over the slots


def list_page(im):
    """"save" or "load": which list of slots, by its English title ("Select
    which slot to save game into." is longer than "Select game to load.")."""
    count, last = white(im, PROMPT)
    if count < 400 or selected_slot(im) is None:
        return None
    return "save" if last > 600 else "load" if last < 520 else None


def main_menu_focus(im):
    """The main menu's focused entry, drawn lighter red, or None. The three
    others keep their red mark, which tells the menu from a red "PAUSED"."""
    lit, plain = [], 0
    for name, y in zip(MAIN_MENU, (176, 262, 348, 434)):
        reds = sum(1 for p in im.crop((240, y, 740, y + 66)).getdata() if p[0] > 200 and p[2] < 140)
        if reds > 3000:
            lit.append(name)
        elif 200 < reds < 1500:
            plain += 1
    return lit[0] if len(lit) == 1 and plain == 3 else None


def continue_slot(im):
    """The focused slot (1 to 8) of the main menu's Continue list."""
    lit = []
    for i in range(8):
        y = 168 + 46 * i
        if sum(1 for p in im.crop((290, y, 640, y + 36)).getdata() if p[0] > 200 and p[1] > 60) > 300:
            lit.append(i + 1)
    return lit[0] if len(lit) == 1 and main_menu_focus(im) is None else None


# The New Game screen's titles; the focused one is lighter.
NEW_GAME = {"name": (140, 124, 560, 176), "combat": (40, 188, 340, 228), "mission": (510, 188, 800, 228),
            "puzzle": (40, 334, 340, 374), "cyber": (510, 334, 800, 374), "start": (350, 488, 620, 532)}


def new_game_focus(im):
    lit = [name for name, box in NEW_GAME.items()
           if sum(1 for p in im.crop(box).getdata() if p[0] > 200 and p[1] > 60 and p[2] < 140) > 400]
    return lit[0] if len(lit) == 1 else None


def difficulty(im, which):
    """The lit digit of the New Game screen's combat or mission, or None."""
    left = 76 if which == "combat" else 541
    lit = [n for n in range(4)
           if sum(1 for p in im.crop((left + 96 * n, 262, left + 96 * n + 72, 324)).getdata()
                  if p[0] > 200 and p[1] > 60) > 300]
    return lit[0] if len(lit) == 1 else None


def exit_star(im):
    """The middle of the cyberspace exit's five pyramids, and how many of
    their pixels show (a quarter of them counted), or None. Their brown-orange
    isn't the brighter orange of the health node's plates (r 200, g 100), but
    the plates' dark rims and its yellow cube's shaded sides are: a node in
    sight shows its cube's yellow (r 140, g 115), and none of the exit's
    sightings did, so brown with more of that yellow is the node's."""
    px, xs, ys, n, node = im.convert("RGB").load(), 0, 0, 0, 0
    for y in range(90, 544, 2):          # under the overlay
        for x in range(0, 960, 2):
            r, g, b = px[x, y]
            if 95 < r < 175 and 28 < g < 80 and b < 25 and r > 1.8 * g:
                xs, ys, n = xs + x, ys + y, n + 1
            elif 110 < r < 170 and 90 < g < 135 and b < 30:
                node += 1
    if n < 8 or node > max(300, n):
        return None
    return (xs / n, ys / n, n)


def keyboard_open(im):
    """The system's on-screen keyboard: white above its field, where a key's
    pop-up doesn't reach, and down to the field's left."""
    return all(min(im.getpixel(xy)) > 240 for xy in ((480, 60), (20, 130), (940, 130), (6, 200)))


def in_shell(im):
    """The Vita's home screen, the open apps or an app's LiveArea page: the
    white bar at the top."""
    return all(min(im.getpixel((x, y))) > 235 for x in (100, 300, 600, 700) for y in (4, 24))


UNDER_BAR = (0, 40, 960, 544)


def page_corner(im):
    """The turned corner, top right, of the lock screen and of an app's page:
    a light blue triangle with a dark one behind."""
    light, dark = im.getpixel((860, 140)), im.getpixel((900, 85))
    return in_shell(im) and light[1] > 150 and light[2] > 200 and max(dark[:2]) < 70 and 90 < dark[2] < 190


def open_apps(im):
    """The open apps' view: its white house ("Home"), on blue, at the left."""
    return (in_shell(im) and all(min(im.getpixel(xy)) > 225 for xy in ((60, 96), (48, 122), (72, 122)))
            and all(p[2] > 120 and p[0] < 60 for p in (im.getpixel(xy) for xy in ((15, 60), (15, 120), (60, 142)))))


def profile_shown(im):
    """The profile build is in front: its overlay's white figures."""
    return not in_shell(im) and 5000 < white(im, (0, 0, 440, 100), 225)[0] < 12000


def help_screen(im):
    """The help screen, by the frame of its middle box. It covers the game,
    whose log stands still until it is closed."""
    return any(all(p[0] > 200 and max(p[1:]) < 80 for p in (im.getpixel((x, y)) for x in range(300, 640, 20)))
               for y in range(208, 216))


def in_editor(im):
    """The controls editor: its dark green along the picture's left side."""
    return all(p[0] < 40 < p[1] < 80 and p[2] < 40 for p in (im.getpixel((12, y)) for y in range(120, 530, 10)))


def differs(a, b):
    """The share of the pixels that differ between two pictures (0 to 1)."""
    if a.size != b.size:
        return 1.0
    d = ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 24 else 0)
    return ImageStat.Stat(d).mean[0] / 255


def editor_ink(p):
    """The controls editor's text 1; its headings, the current choice and the
    focus 2."""
    if p[1] > 120:
        return 2 if p[0] > 140 else 1
    return 2 if p[1] > 85 else 0        # the focus's bar


# A text, by itself or over the view: what a pixel is by its colour (0: none of the
# text's), and the share of the text that may differ. The same words give 0 to 0.002,
# whatever moves behind them; another word in the hint 0.06, in the help 0.006.
INKS = {
    "hint": (lambda p: p[1] > 140 and p[1] > p[0] + 30 and p[1] > p[2] + 60, 0.02),
    "help": (lambda p: p[0] > 190 and p[0] > p[1] + 40 and p[0] > p[2] + 40, 0.004),
    "target": (lambda p: p[1] > 140 and p[0] > 100 and p[2] < 110, 0.02),
    "editor": (editor_ink, 0.004),
}


def ink_differs(a, b, ink):
    """The share of a text's pixels (INKS) that aren't the same in the other
    picture. The hint is under the overlay's last line: the pixels under its white
    text in one of the two, and those next to it, don't count."""
    if a.size != b.size:
        return 1.0

    def overlay(im):
        least = functools.reduce(ImageChops.darker, im.split())
        return least.point(lambda v: 255 if v > 110 else 0).filter(ImageFilter.MaxFilter(5))

    of = INKS[ink][0]
    hidden = ImageChops.lighter(overlay(a), overlay(b)) if ink == "hint" else Image.new("L", a.size)
    text = other = 0
    for p, q, h in zip(a.getdata(), b.getdata(), hidden.getdata()):
        if not h:
            p, q = of(p), of(q)
            text += bool(p or q)
            other += p != q
    return other / text if text else 1.0


def same_ink(a, b, ink):
    return ink_differs(a, b, ink) < INKS[ink][1]


def find_bubble(im, app="profile"):
    """Where the app's bubble is on the home screen, or None. Both apps have
    the same icon: the profile build's name takes two lines, the game's one."""
    step = 4
    small = im.resize((im.width // step, im.height // step), Image.BOX)
    with Image.open(os.path.join(ROOT, "vita", "sce_sys", "icon0.png")) as icon:
        t = icon.convert("RGB").resize((31, 31), Image.BOX).crop((6, 6, 25, 25))
    hits = []
    for y in range(10, small.height - 19):
        for x in range(small.width - 19):
            s = sum(ImageStat.Stat(ImageChops.difference(t, small.crop((x, y, x + 19, y + 19)))).mean) / 3
            if s < 52:          # the bubbles turn a little: 26 to 50 seen
                hits.append((s, round((x + 9.5) * step), round((y + 9.5) * step)))
    for s, x, y in sorted(hits):
        two_lines = white(im, (max(x - 70, 0), y + 50, x + 70, y + 68), 225)[0] > 150
        one_line = white(im, (max(x - 70, 0), y + 72, x + 70, y + 90), 225)[0] > 100
        if two_lines if app == "profile" else (one_line and not two_lines):
            return x, y
    return None


VIEW_ICON = (38, 145)   # paneled view to full screen and back
def white_box(im):
    """The zoom box over the view (an object opened in an MFD): a rectangle of
    white lines. Its (left, top, right, bottom), or None."""
    w, h = im.size
    px = im.load()

    def run(points):
        """The longest stretch of white ones, as (start, end)."""
        best, start = (0, 0), None
        for i, xy in enumerate(points + [None]):
            if xy and min(px[xy]) > 200:
                start = i if start is None else start
            elif start is not None:
                if i - start > best[1] - best[0]:
                    best = (start, i)
                start = None
        return best
    rows = [(y, *run([(x, y) for x in range(w)])) for y in range(OVERLAY_H, h)]
    rows = [r for r in rows if r[2] - r[1] > 12]
    for y, a, b in rows:
        for y2, a2, b2 in reversed(rows):
            if y2 - y > 6 and abs(a - a2) < 4 and abs(b - b2) < 4:
                sides = [run([(x, t) for t in range(y, y2 + 1)]) for x in (a, b - 1)]
                if all(e - s > 0.9 * (y2 - y) for s, e in sides):
                    return a, y, b, y2
    return None


OVERLAY_H = 114         # the profile build's lines of figures, at the top


def brightness(path, fps=10):
    """A recording's mean brightness under the overlay, fps times a second."""
    w, h = 96, 43
    raw = subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-i", path, "-vf",
                          f"fps={fps},crop=iw:ih-{OVERLAY_H}:0:{OVERLAY_H},scale={w}:{h}", "-f", "rawvideo",
                          "-pix_fmt", "gray", "-"], capture_output=True, timeout=120).stdout
    return [sum(raw[i:i + w * h]) / (w * h) for i in range(0, len(raw) - w * h + 1, w * h)]


def bright_parts(levels, fps=10, dark=1.0):
    """The stretches between black ones: [(start, end)] in seconds."""
    parts, start = [], None
    for i, v in enumerate(levels + [0]):
        if v > dark and start is None:
            start = i
        elif v <= dark and start is not None:
            parts.append((start / fps, i / fps))
            start = None
    return parts


# ---- the game's files ----

def save_name(path):
    """The name a save holds (resource 4000: src/GameSrc/gamewrap.c), or None
    if the file isn't a whole save, or keeps it compressed."""
    with open(path, "rb") as f:
        data = f.read()
    if not data.startswith(b"LG Res File v2"):
        return None
    try:
        at, = struct.unpack_from("<i", data, 124)
        count, off = struct.unpack_from("<Hi", data, at)
        for i in range(count):
            rid, size, csize = struct.unpack_from("<HII", data, at + 6 + 10 * i)
            size, flags, csize = size & 0xFFFFFF, size >> 24, csize & 0xFFFFFF
            if rid == 4000:
                if flags & 1:       # RDF_LZW: only for a name that repeats itself
                    return None
                return data[off:off + csize].split(b"\0")[0].decode("latin-1")
            off = (off + csize + 3) & ~3
    except struct.error:
        pass
    return None


def read_prefs(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return dict(m.groups() for m in re.finditer(r"^([\w-]+) *= *(.*?)\s*$", f.read(), re.M))


def sha256(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


# ---- vitactl ----

def vitactl_path():
    path = os.environ.get("VITACTL")
    if not path:
        try:
            with open(os.path.join(ROOT, ".claude", "vita-testing.md")) as f:
                m = re.search(r"^VITACTL=(\S+)", f.read(), re.M)
            path = m and m[1]
        except OSError:
            pass
    if not path or not os.path.exists(path):
        raise Stop("vitactl.py not found: give its path in the VITACTL environment variable")
    return path


class Quiet:
    """VitaFiles wants something to show progress on."""

    def start(self, total, done=0):
        pass

    def add(self, n):
        pass


def file_date(*utc):
    """A file's date, to the second (vitactl's own stops at the minute)."""
    try:
        return f"{datetime.datetime(*utc, tzinfo=datetime.timezone.utc).astimezone():%Y-%m-%d %H:%M:%S}"
    except ValueError:              # unset, or a date the Vita got wrong
        return str(utc)


class Vita:
    """The Vita, the game on it, and the run's results folder."""

    # The keyboard's letters as it opens (French layout)
    KEYS = {c: (56 + 94 * i, y) for y, row in ((332, "azertyuiop"), (390, "qsdfghjklm"))
            for i, c in enumerate(row)}
    KEYS.update({c: (244 + 94 * i, 448) for i, c in enumerate("wxcvbn")})
    KEYS.update({" ": (480, 506), "\b": (878, 448), "\n": (878, 506)})

    def __init__(self, dest):
        self.dest = dest
        self.tool = vitactl_path()
        spec = importlib.util.spec_from_file_location("vitactl", self.tool)
        self.lib = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(self.lib)
        self.lib.vita_time = file_date
        self.log, self.log_at = Log(), 0
        self.shots = 0
        self.started_watch = False
        self.no_slots = []          # the slots without their test save
        self.placed = []            # the test saves copied to the Vita by this run

    # -- commands --

    def ctl(self, *args, timeout=90):
        r = subprocess.run([sys.executable, self.tool, *map(str, args)], capture_output=True,
                           text=True, timeout=timeout, stdin=subprocess.DEVNULL)
        out = (r.stdout + r.stderr).strip()
        if r.returncode:
            self.check_alive()
            raise RuntimeError(f"vitactl {' '.join(map(str, args))}: "
                               f"{out.splitlines()[-1] if out else r.returncode}")
        return out

    def press(self, *buttons, settle=0.4):
        self.ctl("press", *buttons)
        time.sleep(settle)

    def touch(self, x, y, settle=0.4):
        self.ctl("touch", x, y)
        time.sleep(settle)

    def inputs(self, *lines):
        """Inputs close together, which one vitactl after the other isn't: in
        one `vitactl run` file ("wait ms" between them)."""
        path = os.path.join(self.dest, "inputs.txt")
        with open(path, "w") as f:
            f.write("\n".join(lines) + "\n")
        self.ctl("run", path)

    def double_tap(self, x, y):
        self.inputs(f"touch {x} {y} 80", "wait 100", f"touch {x} {y} 80")

    def check_alive(self):
        for d in glob.glob("/sys/bus/usb/devices/*"):
            try:
                with open(d + "/idVendor") as v, open(d + "/idProduct") as p:
                    if (v.read().strip(), p.read().strip()) == ("054c", "1337"):
                        return
            except OSError:
                pass
        raise Stop("the Vita isn't on USB (no 054c:1337): cable, plugin, VitaShell's USB mode?")

    def ensure_watch(self, audio=False):
        """The video on (with sound if asked); on already, it is left as is."""
        state = self.ctl("watch", "status")
        if state.startswith("running") and (not audio or "with sound" in state):
            return
        if state.startswith("running"):
            self.ctl("watch", "stop")
        self.ctl("watch", "start", *(["--audio"] if audio else []))
        self.started_watch = True
        end = time.time() + 20
        while time.time() < end:
            state = self.ctl("watch", "status")
            if state.startswith("running") and "no recent frame" not in state:
                time.sleep(0.5)
                return
            time.sleep(0.5)
        raise Stop("no picture from the Vita within 20 s of watch start")

    def without_video(self, do):
        """do() with the video off, then on again as it was: it costs 2 fps
        at TEST hallway in full screen."""
        was, ours = self.ctl("watch", "status"), self.started_watch
        if was.startswith("running"):
            self.ctl("watch", "stop")
            time.sleep(1)
        try:
            return do()
        finally:
            self.ensure_watch("with sound" in was)
            self.started_watch = ours

    def shot(self, name):
        """A numbered screenshot in the results folder; (its path, the picture)."""
        self.shots += 1
        path = os.path.join(self.dest, f"{self.shots:03d}-{name}.png")
        self.ctl("shot", path)
        return path, picture(path)

    def recording(self, name, seconds):
        """Starts a recording; call what it returns to wait for the file."""
        path = os.path.join(self.dest, name + ".mkv")
        rec = subprocess.Popen([sys.executable, self.tool, "record", str(seconds), path],
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                               stdin=subprocess.DEVNULL)
        time.sleep(0.3)

        def wait():
            said = rec.communicate(timeout=seconds + 60)[0].strip()
            if rec.returncode or not os.path.exists(path):
                self.check_alive()
                raise Lost(f"{name}.mkv wasn't recorded: {said.splitlines()[-1] if said else rec.returncode}")
            return path
        return wait

    def analyze(self, path):
        return self.ctl("analyze", path, timeout=300)

    def frame(self, path, at, name):
        """One picture of a recording, saved as a shot."""
        self.shots += 1
        out = os.path.join(self.dest, f"{self.shots:03d}-{name}.png")
        subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-y", "-ss", f"{at:.2f}", "-i", path,
                        "-frames:v", "1", out], check=True, timeout=60)
        return out, picture(out)

    # -- files --

    def files(self, do):
        """do(a VitaFiles), again after a timeout: where the game keeps the
        three cores busy (TEST hallway in full screen), the plugin's files
        wait for seconds."""
        end = time.time() + 120
        while True:
            try:
                with self.lib.VitaFiles() as v:
                    return do(v)
            except self.lib.VitaError as e:
                self.check_alive()
                if "timed out" not in str(e):
                    raise RuntimeError(str(e))
                if time.time() > end:
                    raise Stop(f"the Vita's files don't answer for two minutes ({e})")
                time.sleep(2)

    def stat(self, path):
        return self.files(lambda v: v.stat(path))

    def listing(self):
        """The game's folder: {name in small letters: (size, date)}."""
        return {e["name"].lower(): (e["size"], e["mtime"])
                for e in self.files(lambda v: v.list(DATA)[0]) if not e["is_dir"]}

    def content(self, remote, offset=0):
        def get(v):
            buf = io.BytesIO()
            v.get(remote, buf, Quiet(), offset)
            return buf.getvalue()
        return self.files(get)

    def pull(self, remote, name):
        path = os.path.join(self.dest, name)
        data = self.content(remote)
        with open(path, "wb") as out:
            out.write(data)
        return path

    def prefs(self, name="prefs-now.txt"):
        return read_prefs(self.pull(DATA + "/prefs.txt", name))

    def controls(self):
        """controls.txt: {"modifier": "select", "foot cross": "jump"...}."""
        text = self.content(DATA + "/controls.txt").decode("utf-8", "replace")
        return dict(m.groups() for m in re.finditer(r"^([\w+ ]+?) *= *(\w+)\s*$", text, re.M))

    # -- the log --

    def log_skip(self):
        """From here on, only what the game adds. Nothing is deleted."""
        st = self.stat(LOG)
        self.log, self.log_at = Log(), st["size"] if st else 0

    def log_read(self):
        st = self.stat(LOG)
        size = st["size"] if st else 0
        if size < self.log_at:          # started over since
            self.log_at = 0
        if size > self.log_at:
            data = self.content(LOG, self.log_at)
            self.log_at += len(data)
            self.log.feed(data.decode("utf-8", "replace"))
        return self.log

    def mark(self):
        """A place in the log, for seconds(since) and spikes(since)."""
        return len(self.log_read().lines)

    def wait_for(self, test, what, timeout=20, since=None):
        """The first second of the log, from now or since a mark, that passes
        test."""
        if since is None:
            since = self.mark()
        end = time.time() + timeout
        while True:
            for row in self.log_read().seconds(since):
                if test(row):
                    return row
            if time.time() > end:
                self.check_alive()
                if len(self.log.lines) == since:
                    raise Stop(f"the log has stood still for {timeout} s (waiting for {what}): "
                               "the game is closed or frozen")
                raise RuntimeError(f"no {what} within {timeout} s")
            time.sleep(0.5)

    # -- starting and quitting --

    def home(self, app):
        """The bubble's place, or None: looked for on the home screen's pages
        (a swipe up shows the next). PS leads from an app's page or the home
        screen to the open apps' view, and the house there to the home screen."""
        for attempt in range(4):
            if attempt:
                before = self.shot("home")[1]
                self.press("PS", settle=2)
                # The lock screen, after the Vita slept: the only one that PS
                # doesn't change. Its corner is peeled off.
                if page_corner(before) and differs(before.crop(UNDER_BAR), self.shot("home")[1].crop(UNDER_BAR)) < 0.03:
                    self.ctl("swipe", 885, 60, 300, 450, 600)
                    time.sleep(2)
            if open_apps(self.shot("home")[1]):
                self.touch(60, 112, settle=2)
            for page in range(3):
                if page:
                    self.ctl("swipe", 480, 450, 480, 100)
                    time.sleep(1.5)
                at = find_bubble(self.shot("home")[1], app)
                if at:
                    return at
        return None

    def launch(self, app="profile", record=None):
        """Starts the app and waits for its main menu; (the seconds it took,
        the recording from the touch on Start, if a name is given for it).
        Only the profile build has a log: for the game, the caller waits."""
        im = self.shot("before-launch")[1]
        if profile_shown(im):
            self.quit()
        elif not in_shell(im):
            raise Stop("another app is open on the Vita: quit it first")
        since = self.mark()
        at = self.home(app)
        if at:
            self.touch(*at, settle=2)
        elif sys.stdin.isatty():
            input(f"The {APPS[app]} bubble isn't on the screen: start the app by hand, then Enter ")
        else:
            raise Stop(f"the {APPS[app]} bubble isn't on the home screen's first three pages "
                       "(or the Vita is locked by a passcode)")
        rec = self.recording(record, 28) if record else None
        began = time.time()
        if at:
            self.touch(480, 316)        # Start, on the LiveArea page
        if app == "profile":
            time.sleep(5)
            if profile_shown(self.shot("launching")[1]):    # it was open, behind
                if rec:
                    rec()
                self.quit()
                return self.launch(app, record)
            self.wait_for(lambda r: r.mode == MENU, "main menu", 90, since)
        took = time.time() - began
        return took, rec and rec()

    def quit(self, app="profile"):
        self.ctl("kill")
        time.sleep(2)
        if not self.home(app):
            raise Stop("the home screen didn't come back after quitting the game")

    # -- the main menu --

    def main_to(self, entry):
        """Moves the main menu's focus to an entry, read back each time."""
        for _ in range(6):
            _, im = self.shot("main-menu")
            at = main_menu_focus(im)
            if at is None:
                raise Refused("this isn't the main menu")
            if at == entry:
                return im
            self.press("DOWN")
        raise Refused(f"the focus doesn't reach {entry}")

    def continue_from(self, slot):
        """Loads a save from the main menu; the first second played."""
        self.main_to("continue")
        self.press("CROSS", settle=1)
        for _ in range(10):
            at = continue_slot(self.shot("continue")[1])
            if at is None:
                raise Refused("this isn't the Continue list")
            if at == slot:
                since = self.mark()
                self.press("CROSS")
                return self.wait_for(lambda r: r.playing, "play after the load", 30, since)
            self.press("DOWN" if at < slot else "UP")
        raise Refused(f"the focus doesn't reach slot {slot}")

    def load(self, slot):
        """Loads a save from wherever the game is."""
        row = self.wait_for(lambda r: True, "line in the log")
        if row.in_game and row.place[0].endswith("c"):
            # in cyberspace, the list is drawn without the panel it is read on
            self.relaunch()
        elif row.in_game:
            self.close_menu()
            self.full_screen(False)         # the slots are read over the panel
            return self.load_slot(slot)
        return self.continue_from(slot)

    def focus_to(self, entry):
        """Moves the focus of the menu's main list, open already, from where
        it is to an entry: rows first, then columns."""
        at = focused_cell(self.shot("menu-now")[1])
        if at is None:
            raise Refused("this isn't the menu's main list")
        a, b = MAIN_LIST.index(at), MAIN_LIST.index(entry)
        rows, cols = b // 3 - a // 3, b % 3 - a % 3
        for button in ["DOWN" if rows > 0 else "UP"] * abs(rows) + ["RIGHT" if cols > 0 else "LEFT"] * abs(cols):
            self.press(button)
        if focused_cell(self.shot("menu-" + entry)[1]) != entry:
            raise Refused(f"the focus isn't on {entry}")

    def to_main_menu(self, opened=False):
        """From the game: the menu, Quit, Yes. opened: the menu is open on its
        main list already, and isn't closed first (closing it writes the
        settings)."""
        if opened:
            self.focus_to("quit")
        else:
            self.menu_to("quit")
        since = self.mark()
        self.press("CROSS", settle=0.8)
        if question_focus(self.shot("quit-question")[1]) != "no":
            raise Refused("Quit doesn't ask its question")
        self.press("DOWN")
        if question_focus(self.shot("quit-yes")[1]) != "yes":
            raise Refused("the focus isn't on Yes")
        self.press("CROSS")
        self.wait_for(lambda r: r.mode == MENU, "main menu", 20, since)

    def recover(self):
        """Back to the game, its menu closed, or to the main menu, whatever
        the last test left: a keyboard, a list, the intro."""
        for _ in range(8):
            since = self.mark()
            im = self.shot("where")[1]
            if keyboard_open(im) or help_screen(im):
                self.press("CIRCLE", settle=1)
                continue
            end = time.time() + 5
            while not self.log_read().seconds(since) and time.time() < end:
                time.sleep(0.5)
            rows = self.log.seconds(since)
            if not rows:                        # the credits stop the log
                self.press("START", settle=1.5)
                continue
            row = rows[-1]
            if row.in_game:
                return self.close_menu()
            if row.mode == MENU and main_menu_focus(im):
                return None
            self.press("CROSS" if row.mode == INTRO else "CIRCLE", settle=1.5)
        raise Stop("neither the game nor its main menu comes back")

    # -- the in-game menu --

    def close_menu(self):
        row = self.wait_for(lambda r: True, "line in the log")
        if not row.in_game:
            raise Refused("not in the game")
        for _ in range(3):
            if not row.paused:
                return
            since = self.mark()
            self.press("START")
            time.sleep(1)
            row = self.wait_for(lambda r: True, "line in the log", since=since + 1)
        raise RuntimeError("START doesn't close the menu")

    def open_menu(self):
        """The main list, focus on Save Game, whatever was open before."""
        self.close_menu()
        self.press("START", settle=1)
        _, im = self.shot("menu")
        if focused_cell(im) != "save":
            raise Refused("the menu didn't open on Save Game")
        return im

    def menu_to(self, entry):
        """Opens the menu and moves the focus to one entry of the main list."""
        self.open_menu()
        i = MAIN_LIST.index(entry)
        for button in ["DOWN"] * (i // 3) + ["RIGHT"] * (i % 3):
            self.press(button)
        _, im = self.shot("menu-" + entry)
        if focused_cell(im) != entry:
            raise Refused(f"the focus isn't on {entry}")

    def menu_page(self, entry):
        self.menu_to(entry)
        self.press("CROSS", settle=0.8)
        return self.shot("page-" + entry)

    def page_cell(self, page, cell):
        """Opens a page and moves the focus to one button of its grid."""
        self.menu_page(page)
        for button in ["DOWN"] * (cell // 3) + ["RIGHT"] * (cell % 3):
            self.press(button)
        if lit_cell(self.shot(f"{page}-{cell}")[1]) != cell:
            raise Refused(f"the focus isn't on button {cell} of the {page} page")

    # Where the settings with a few values are: the page, the button's place
    SETTINGS = {"vita-cursor": ("input", 1), "popup-cursors": ("input", 2),
                "autoplay-logs": ("options", 5), "save-template": ("options", 6),
                "profile": ("profiler", 0), "profile-variants": ("profiler", 1),
                "language": ("options", 2), "onscreen-help": ("options", 3)}

    def setting(self, key, value):
        """A setting with a few values, changed through the menu if need be;
        what it was."""
        was = now = self.prefs()[key]
        for _ in range(3):
            if now == value:
                break
            if key == "music":
                self.open_menu()
                self.press("SQUARE")
            else:
                self.page_cell(*self.SETTINGS[key])
                self.press("CROSS")
            self.close_menu()
            time.sleep(2)               # prefs.txt is written a little later
            now = self.prefs()[key]
        if now != value:
            raise RuntimeError(f"{key} is {now}, not {value}")
        return was

    def relaunch(self):
        self.quit()
        return self.launch()

    def full_screen(self, on):
        """The full screen view, or the paneled one (the icon at the top left)."""
        mode = "1" if on else "0"
        if self.wait_for(lambda r: True, "line in the log").mode != mode:
            since = self.mark()
            self.touch(*VIEW_ICON)
            self.wait_for(lambda r: r.mode == mode, "other view", 10, since)

    def free_look_off(self):
        """Free look off, whatever it was: a load keeps it, and nothing shows
        it, but only in free look does the right stick turn the view. To call
        before a load, as it may turn the player a little."""
        before = self.wait_for(lambda r: r.playing, "play").place[3]
        self.ctl("stick", "R", 255, 128, 300)
        time.sleep(1)
        after = self.wait_for(lambda r: r.playing, "play").place[3]
        if abs((after - before + 180) % 360 - 180) > 3:
            self.press("DOWN")

    # -- walking (in free look) --

    def stands(self):
        """(level, x, y, heading), standing still: the last place written, a
        second at least after the last move."""
        time.sleep(1.1)
        return self.wait_for(lambda r: r.playing, "play", 120).place

    def turn_to(self, heading, near=2):
        """Faces a heading (0 = +y, 90 = +x): the stick turns by a degree in
        10 ms. If it doesn't turn, free look was off. Where the player then
        stands."""
        was = None
        for _ in range(8):
            at = self.stands()
            by = (heading - at[3] + 180) % 360 - 180
            if abs(by) <= near:
                return at
            if was == at[3]:
                self.press("DOWN")
            was = at[3]
            self.ctl("stick", "R", 255 if by > 0 else 0, 128, max(30, round(abs(by) * 10)))
        raise RuntimeError(f"doesn't turn to {heading} (at {at})")

    def walk_to(self, x, y, near=0.25):
        """Walks straight to a place of the same level (1.7 squares a second),
        looking where it stands on the way. Something in the way (a creature):
        it waits a little and steps aside, further each time. Where it then
        stands."""
        left, aside, went = None, 0, []
        for _ in range(20):
            at = self.stands()
            went.append(f"{at[1]:.2f},{at[2]:.2f}")
            dx, dy = x - at[1], y - at[2]
            far = math.hypot(dx, dy)
            if far <= near:
                return at
            if left is not None and far > left - 0.05:
                if aside == 6:
                    break
                time.sleep(2)           # a creature in the way may move on
                self.ctl("stick", "L", 0 if aside % 2 else 255, 128, 350 + 150 * aside)
                aside, left = aside + 1, None
                continue
            left = far
            self.turn_to(math.degrees(math.atan2(dx, dy)) % 360, max(2, min(8, math.degrees(near / far) / 2)))
            self.ctl("stick", "L", 128, 0, max(60, round((far - 0.06) / 0.00168)))
        raise RuntimeError(f"doesn't get to {x},{y} (by {' '.join(went)})")

    def through(self, heading, beyond, ms=1400):
        """Through a door that opens with square (free look on, so it is used
        under the crosshair) and shuts again by itself: at once, and again if
        it shut first. beyond: True for a place past it."""
        for _ in range(4):
            self.turn_to(heading)
            self.inputs("press square", "wait 700", f"stick L 128 0 {ms}")
            at = self.stands()
            if beyond(at):
                return at
        raise RuntimeError(f"not through the door (at {at})")

    def slot_to(self, page, slot):
        """The save or load list, the focus on a slot: read back from the
        picture after each move."""
        _, im = self.menu_page(page)
        for _ in range(10):
            if list_page(im) != page:
                raise Refused(f"this isn't the {page} list")
            at = selected_slot(im)
            if at == slot:
                return im
            self.press("DOWN" if at < slot else "UP")
            _, im = self.shot(f"{page}-slot")
        raise Refused(f"the focus doesn't reach slot {slot}")

    def load_slot(self, slot):
        """Loads a save from the in-game menu; the first second played."""
        self.slot_to("load", slot)
        self.press("CROSS", settle=0.8)
        if question_focus(self.shot("load-question")[1]) != "no":
            raise Refused("no question before loading (an empty slot?)")
        self.press("DOWN")
        if question_focus(self.shot("load-yes")[1]) != "yes":
            raise Refused("the focus isn't on Yes")
        since = self.mark()
        self.press("CROSS")
        return self.wait_for(lambda r: r.playing, "play after the load", 20, since + 1)

    def save_keyboard(self):
        """Opens the keyboard on slot 8, the only slot this ever presses × on
        in the save list: the last look at the picture is just before it, kept
        in save_list."""
        self.slot_to("save", SCRATCH_SLOT)
        _, im = self.shot("save-slot")
        self.save_list = im
        if list_page(im) != "save" or selected_slot(im) != SCRATCH_SLOT:
            raise Refused("the save list's focus isn't on slot 8: × not pressed")
        self.press("CROSS", settle=1.5)
        path, im = self.keyboard_shot("save-keyboard")
        if not keyboard_open(im):
            raise RuntimeError("the keyboard didn't open")
        return path

    def keyboard_shot(self, name, timeout=5):
        """A shot once the keyboard is there (it fades in), or after timeout
        without it."""
        end = time.time() + timeout
        while True:
            shot = self.shot(name)
            if keyboard_open(shot[1]) or time.time() > end:
                return shot
            time.sleep(0.4)

    def clear_field(self):
        """The cross at the end of the keyboard's text field."""
        self.touch(914, 184)

    def type(self, text):
        """Types on the system keyboard: small letters, spaces, "\\b" and
        "\\n" (Enter)."""
        for c in text:
            if not keyboard_open(self.shot("key")[1]):
                raise Refused("the keyboard isn't open")
            self.touch(*self.KEYS[c], settle=0.25)

    # -- what is kept safe --

    def backup(self):
        """prefs.txt, controls.txt and every save, copied before anything is pressed."""
        folder = os.path.join(self.dest, "before")
        os.makedirs(folder, exist_ok=True)
        names = [n for n in self.listing() if n in ("prefs.txt", "controls.txt") or re.fullmatch(r"savgam\d\d\.dat", n)]
        for n in names:
            self.pull(f"{DATA}/{n}", os.path.join("before", n))
        self.kept = self.kept_saves()
        return names

    def other_saves(self):
        """The test saves that aren't in their slot on the Vita, as backup()
        copied it: {file: True if another save is there, False if none}."""
        other = {}
        for path in sorted(glob.glob(os.path.join(SAVES, "savgam0[0-6].dat"))):
            name = os.path.basename(path)
            there = os.path.join(self.dest, "before", name)
            if not os.path.exists(there) or sha256(there) != sha256(path):
                other[name] = os.path.exists(there)
        return other

    def place_saves(self, names):
        """Copies test saves to their slots, over what is there: only once the
        user said yes. Read back, to be sure."""
        for n in names:
            path = os.path.join(SAVES, n)
            self.ctl("push", "--yes", path, f"{DATA}/{n}")
            self.placed.append(n)
            if sha256(self.pull(f"{DATA}/{n}", "read-back.dat")) != sha256(path):
                raise Stop(f"{n} on the Vita isn't the test save just copied")
            os.remove(os.path.join(self.dest, "read-back.dat"))
        self.kept = self.kept_saves()

    def kept_saves(self):
        """Slots 1 to 7, as listed."""
        return {n: v for n, v in self.listing().items() if re.fullmatch(r"savgam0[0-6]\.dat", n)}

    def check_saves(self):
        now = self.kept_saves()
        bad = sorted(n for n in self.kept.keys() | now.keys() if self.kept.get(n) != now.get(n))
        if bad:
            fix = "\n".join(f"  {self.tool} push {SAVES if n in self.placed else self.dest + '/before'}/{n} "
                            f"{DATA}/{n}" for n in bad if n in self.kept)
            raise Stop(f"{', '.join(bad)} changed: only slot 8 may. To put back:\n{fix}")

    def installed_commit(self):
        """The installed profile build's commit, or None when it isn't the
        one in build-profile/ (the build's file doesn't say it itself)."""
        mine = os.path.join(ROOT, "build-profile", "systemshock.self")
        head = os.path.join(ROOT, "build-profile", "src", "GameSrc", "Headers", "shockolate_version.h")
        try:
            with open(head) as f:
                m = re.search(r'SHOCKOLATE_VERSION "[\d.]+ \((.+?)\)"', f.read())
            if not m or os.path.getmtime(mine) < os.path.getmtime(head):
                return None
            theirs = self.pull(f"ux0:app/{APPS['profile']}/eboot.bin", "eboot.bin")
            same = sha256(mine) == sha256(theirs)
            os.remove(theirs)
        except OSError:
            return None
        return m[1] if same else None

    def done(self):
        if self.started_watch:
            try:
                self.ctl("watch", "stop")
            except (Stop, RuntimeError, subprocess.TimeoutExpired):
                pass
