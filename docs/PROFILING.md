# Profiling the game on the Vita

How to measure what the game does on a real console: build the profile
package, take a capture, read it, and add a measurement of your own.

This is the how-to. What was measured with it, and what was done about
it, is in [PERFORMANCE.md](PERFORMANCE.md).

## The profile build

The profile build is the game with timers compiled in. It differs from
the normal build in three ways:

- it draws six lines of figures over the picture;
- it appends one line a second to a log on the memory card, and one
  for each stutter;
- its in-game menu has one more page, Profiler, whose two entries pick
  what it profiles
  (see [What it changes](#what-it-changes-in-the-game)).

`./build.sh profile` gives `build-profile/systemshock-profile.vpk`, the
app System Shock Profile (`SHOK00002`). It is an app of its own, next to
the game (`build/systemshock.vpk`, System Shock, `SHOK00001`): the two
can be installed at once (`vita/vita.cmake`).

The Profiler page is the main list's last button, alone on a third row
(the game's own buttons stay where they are), and L / R reach it from
the other pages. Its two entries:

| entry | choices | for |
|---|---|---|
| Profile | **Timings** (the default), Checks | Timings: measuring, the game with its timers and nothing else. Checks: work on the drawing code, the same with the self-checks and the frame dumps, which hitch three times a second and so are kept out of measuring (`checks=` in the log) |
| Variants | **1 only** (the default), Alternate | Alternate: two ways of doing something under test take turns, twenty seconds each (`var=`; see [Comparing two ways](#comparing-two-ways-of-doing-something)) |

Both are kept in `prefs.txt` (`profile = timings` or `checks`,
`profile-variants = one` or `alternate`), which every build writes, and
both change only between two logged seconds, so no line of the log mixes
two settings.

In the normal build every timer compiles to nothing: `VPROF_RUN(phase,
code)` is just `code`. Nothing of the profiler ships in it.

## Quick start

1. **Build.** `./build.sh profile` gives
   `build-profile/systemshock-profile.vpk`. The normal build goes to
   `build/`, so the two share nothing.
2. **Install.** The package installs as an app of its own and leaves
   the game where it is. Both read and write the same folder,
   `ux0:data/systemshock/`: the game's files, the saves and the
   settings are shared. On the Profiler page, set Profile to what you
   are after: Timings to measure, Checks for a change to the drawing.
3. **Clear the old capture.** In `ux0:data/systemshock/`, delete
   `profile.txt` and the `gpudumps` folder. The log is appended to,
   never cleared; without this the new capture follows the old one in
   the same file.
4. **Play.** Stay where you want to measure for a minute (see
   [Good practice](#good-practice)). When you move on to something else,
   note the second number of `check=` on the overlay's fourth line: it
   only goes up, and it is in every log line, so it marks the place in
   the log.
5. **Collect.** Copy from `ux0:data/systemshock/`:

   | file | what |
   |---|---|
   | `profile.txt` | the log: one line per second of play |
   | `gpu.txt` | how the GPU renderer's start-up went; rewritten at every start of a profile build. The game's own build keeps those lines in memory and writes the file only if something goes wrong (a shader that doesn't compile, a check with a wrong pixel, a scene the GPU refuses), with all that came before: a `gpu.txt` dated from a run of the game is an error's |
   | `gpudumps/` | pairs of frames the two renderers drew differently, if any |

Captures go next to the doc that uses them: `docs/profiles-cpu/`,
`docs/profiles-gpu/` and, for the steps after the GPU renderer's (S1
and on), `docs/profiles-perf/`, as `profile-step-N.txt`,
`gpudumps-step-N/` and the latest `gpu.txt`. Git ignores those three
folders: a capture is there to be read, not kept. Those of the steps
written up in [PERFORMANCE.md](PERFORMANCE.md) were kept until the
smoothness work was merged, and are in the repository's history up to
commit `1eb33db0`.

## What it changes in the game

- **It draws as the game does**: on the GPU, or on three cores when
  the GPU can't be used. With Variants on Alternate it switches between
  two ways of doing something under test, twenty seconds each: at
  present the full-screen HUD drawn after the wait for the GPU (`var=0`)
  against into its overlay during it (`var=1`, what the game does;
  PERFORMANCE.md, S14). The log says
  which was on (`var=`). That is what makes two ways comparable: same
  place, same moment, same capture.
- **It writes its log from a thread of its own**, a few times a second.
  The main thread only builds the lines (`logwrite=`); the card is the
  writer's business (`logio=`). A read of the game's that falls on a
  write can still wait for it.
- **With Profile on Checks only, it checks pictures.** One 3D view in
  63 is drawn twice, by two paths, and compared (see
  [Self-checks](#self-checks-and-frame-dumps)). Such a frame is slow,
  about 68 ms, 100 to 110 with the smooth shadows' side check (whose
  share is `cmpms=`, about 37), so it is left out of the timings
  (`skipped=`); with the
  HUD's checks that is about three a second (`cmpms=`: the longest
  comparison of the second). A frame dump, at most five a session and
  30 seconds apart, is only copied by the game, in such a frame; a
  thread of its own writes it to the card in the background
  (`dumpms=`, the last one's writing: 0.5 to 1.7 s). Until 2026-11 the
  game wrote it itself, row by row, and stopped for 4 to 8 seconds. To find the game's stutters,
  use Timings, or go by the `spike` lines and not by the feel (see
  [Stutters](#stutters)).
- **It costs a little.** A timer is two clock reads; the overlay is
  six lines of text. The checks' buffers, some 1.4 MB, are there even
  with Timings, and each view and kept HUD picture asks whether the
  checks are on.

## The overlay

```
fps=62.8 frame=15.92/16.74ms music=14%
input=0.2 sim=0.5 render3d=8.1 ui2d=0.0 present=6.9
traverse=5.1 raster=2.4ms record=0.44ms cmds=131 batches=0 wait=0.0ms
mode=1 var=1 checks=1 check=0/123 leaks=0 gpuwait=0.4ms gpucpu=0 gpudiff=59.9/1000
workers job=2/2% spin=98/98% sleep=0/0% lists=1.0 shared, 0.0 solo (0 calls)
spikes=3 last=212.4ms t=412 (sndload 205.1)
```

The figures of the first three lines, and line 4's `gpuwait` and
`gpucpu`, are those of the last whole second, the same as the log's
last `t=` line (before 2026-12-06 they were those of the second under
way, and read `fps=0.0` or a wild `music=` just after it started
again); they read 0 only in the session's first second. Line 1 is
the frame: rate, average and longest time, and the share of one core
the music takes. Lines 2
and 3 are the phases of a frame, in ms. Line 4 says which screen is up
(`mode`), which path is on (`var`), whether the self-checks run
(`checks`), and how they are going, as they are now.
The fields are the log's; only `gpudiff` is given per thousand pixels
here.

Line 5 is the two worker threads in the last whole second: the share
of it each spent in jobs, awake without one, and asleep, and how many
of the GPU's lists per frame went to all the threads or stayed with the
main one (see [The recorder and the threads](#the-recorder-and-the-threads)).
Line 6 counts the session's stutters and gives the last one: how long
the frame was, when, and where most of it went (see
[Stutters](#stutters)).

## The log

`profile.txt` starts each session with three lines: two from the
start-up checks (`fixdiv_check ...` and `gpu: ready ...`), which also
tell sessions apart in a file that holds several, and `sym
vprof_frame_end=` (see [the stutters' notes](#stutters)). The second ends with the
translucent shaders' check: `tluc=on:way/tried` (the GPU draws
translucent polygons, with which of its two ways of writing the
shader, 0 being the one that is right on the console, and how many
compiled and were tried) or
`tluc=off (CPU):-1/tried` (none drew right: the CPU draws them), then
`tluc_check under= twice= kept= mixed=`, the wrong columns of 256 in
each of the check's four bands for the last way tried, -1 if it wasn't
drawn; and with `64KB tluc_fill us: in_place= copied=`, what the CPU
takes to pass 64 KB of GPU memory through a translucency table, pixel
by pixel in place and the 2D library's way since S11c. Last,
`tlucbm=on` or `off (CPU)`: whether the GPU draws translucent bitmaps
(step S13), with `tlucbm_check opaque= trans= table= twice=`, the wrong
columns of each band of its check. `gpu.txt` has
the compiler's words and the first wrong columns of each way. Then one
line a second:

```
t=412 mode=1 var=1 fps=62.1 frame_avg=16.11 frame_max=17.98 input=0.17/0.24 sim=0.53/0.71 ...
```

How a line is made:

- It covers about one second: all the frames that ended in it.
- A time is in **ms per frame**. Where a field has two numbers,
  `a/b`, the first is the average over the second's frames and the
  second the most in one frame.
- A count is **per frame** too, so it is rarely a whole number.
- A few fields run on from the start of the session instead: they are
  marked "total" below.
- A second in which the screen changed (`mode`) is not logged.
- Frames left out of the timings (self-checks) are in none of the
  figures, except `skipped`, which counts them, and the workers' shares
  (`wjob`, `wspin`, `wsleep`), which are of the whole second.

### The frame

| field | what |
|---|---|
| `t` | seconds since the game started |
| `mode` | the screen: 0 game with panels, 1 game in full screen (cyberspace too), 4 menus, 6 cutscene, 8 map (`_current_loop`, `src/GameSrc/Headers/mainloop.h`) |
| `var` | the code path on in this second (`vprof_variant`) |
| `fps` | 1000 / `frame_avg` |
| `frame_avg`, `frame_max` | a whole turn of the main loop, average and longest |
| `input` | reading the controls (`input_chk`, `pump_events`) |
| `sim` | the game's rules: AI, physics, animations, sound and palette upkeep |
| `render3d` | the 3D view and what is drawn into it (`render_run`) |
| `ui2d` | the panels around the view, when there are any |
| `present` | putting the frame on screen (`SDLDraw`), its wait for the screen included |
| `swapwait` | of `present`: waiting to hand the frame to the screen. Time that isn't work |
| `music`, `acpu`, `mcpu` | music synthesis as a share of one core, and the core the audio and the main thread were last seen on |

`frame_avg` minus `swapwait` is what the frame costs. When that is under
16.67 ms the game is at the screen's 60 fps and `swapwait` is the time
to spare.

### The 3D view

These are inside `render3d`.

| field | what |
|---|---|
| `views` | 3D views drawn: the main one, the help's scan, each camera screen |
| `traverse` | from the start of a view to its last drawn call, `raster` included |
| `raster` | filling pixels: the CPU's replay, or all of the GPU's part |
| `calls_per_frame`, `raster_call_avg` | how many times `raster` ran, and its average length |
| `sendview` | after the drawing: `stars`, `hud`, `viewout` |
| `stars` | the stars seen through windows |
| `hud` | what is drawn over the view (see `hudparts`) |
| `viewout` | the cursor, and the view's way to the screen |
| `helpscan` | the on-screen help's search for the object in front of you |
| `helprend` | of `helpscan`: its small render |

### The recorder and the threads

The 3D library's calls are recorded, then drawn all at once
(`src/Libraries/3D/Source/rastq.c`).

| field | what |
|---|---|
| `record` | recording the calls |
| `cmds` | calls recorded |
| `copied` | texture pixels copied with them, KB |
| `flushes` | times the list was drawn; more than `views` means something interrupted it |
| `batches` | runs of calls handed to all the threads |
| `solo=a/b` | calls the main thread drew alone: `a` recorded, `b` not recordable |
| `wait` | the main thread waiting for the workers |
| `busy=a/b/c` | each thread drawing (main, worker 1, worker 2) |
| `late` | the longest a worker took to start in this second, in µs |
| `split=a/b/c` | the rows where the main view's three bands end |
| `wcpu=a/b/c` | the core each thread last drew on |
| `wjob=a/b%` | the share of the second each worker (1, 2) spent in jobs, the self-checks' drawing included |
| `wspin=a/b%` | awake without a job, watching for the next: the core is as busy as in a job |
| `wsleep=a/b%` | asleep |
| `wjobs=a/b` | jobs each worker took part in |
| `wsleeps=a/b` | times each went to sleep in this second (not per frame) |

A worker's core shows as busy for `wjob` + `wspin`. After a job a
worker watches for the next one before it sleeps (25 ms after a job the
main thread didn't wait for, 100 ms after one it did: `rastqthr.c`), so
one short job a frame keeps it awake all the time.

### The GPU renderer

All zero in the seconds the CPU draws.

| field | what |
|---|---|
| `gpuscenes` | GPU passes; 1 is the aim, more means the frame was interrupted |
| `gpupolys` | calls the GPU drew |
| `gpukinds=` | of those: `flat`, `plain` texture, through a colour table (`clut`), `lit`, `shaded` between colours, `line`, `point`, `tluc`, a translucent polygon (a force bridge), and `tlucbm`, a translucent bitmap's texture map |
| `gpupieces` | pieces the lit calls were cut into |
| `gpuculled` | calls dropped for facing away |
| `gpucpu=a/b` | calls of a GPU view the CPU drew, and the time it took |
| `gpuwhy=` | why: `tlucbm` translucent bitmap, `spoly` brightness-shaded polygon, `tlucpoly` translucent polygon, `poly` another kind of polygon, `fill` a fill type it doesn't do, `verts` too many vertices, `light` a light level outside the table, `clip` a clip rectangle, `size` a bitmap size, `other` |
| `gpuprepare` | deciding what each call is, and for a long list cutting it, on all the threads |
| `gpucut=a/b/c` | calls each thread decided and cut, when the list was shared |
| `cutlists=shared:a,solo:b,solocalls:c,rested:d` | lists decided and cut by all the threads (a job for the workers) / by the main thread alone, the calls in the latter, and how many of the latter had 64 calls or more: long enough to share, but frames had time to spare (`rastq_gpu_frame`) |
| `gpusubmit` | handing the pieces to the GPU |
| `gpuupload`, `gputex` | of `gpusubmit`: copying bitmaps into GPU memory, and how many KB |
| `gpuwait` | the main thread blocked until the GPU has drawn |
| `gpudraw`, `gpudraws` | of `gpuwait`: issuing the draws, and how many |
| `gpuoverlap` | time the main thread used for something else while the GPU drew |
| `gpufallbacks` | total: lists the GPU refused, drawn by the CPU instead |
| `side=a/b` | the smooth shadows (docs/SHADOWS.md): scenes drawn the smooth way, into a canvas's 32-bit side buffer, and the time to send their extracts into the canvas, which isn't in `gpudraw`. As many as `gpuscenes` in the station; 0 in cyberspace and with `shadows = original`. Last in the line, with `sidecheck=` |
| `shown=`, `lut=a/b/c` | the smooth shadows on the screen: views drawn with them by the screen's shader (`vgpu_draw_view`), a frame (1 in the station, 0 in cyberspace, when paused and with `shadows = original`); the table of colours made again, a frame, the time it took, in ms, and the texels made again, a frame (256 for a whole table: at the start, a gamma change, a fade, infrared; a few where the palette cycles). At the end of the line |
| `shownover=` | views shown with smooth shadows over the screen buffer (`vgpu_draw_copied_view`), a frame: about 1 while the game is paused (the options panel) or the zoom rectangle flies, 0 in play. At the end of the line |
| `hudover=`, `hudzero=a/b` | full-screen HUDs drawn into their overlay while the GPU drew the view, a frame (PERFORMANCE.md, S14: 1 in full screen, 0 paneled, paused, with a screen effect or the rear view, and in variant 0); total, with Profile on Checks: pixels found where the HUD drew index 0, which the overlay shows as see-through, over the overlays checked (one in 64). `a` must be 0. At the end of the line |

### The HUD and loading

| field | what |
|---|---|
| `hudparts=` | of `hud`: weapon `hand`, help `label`, `text` (compass, messages), and in full screen `buttons`, `mfd` side panels, `inv`entory, `vitals`, `icons` |
| `hudkept=text:a/b,scaled:c/d` | texts and stretched bitmaps copied from a kept picture / drawn again (`src/GameSrc/hudkeep.c`). For a text, drawn again is a picture made of it, or the nine draws where it can't be kept |
| `outlined=a/b` | all the outlined text of a frame: copied from its picture, made into one, or drawn nine times (`draw_shadowed_string`). The HUD's messages and, in full screen, the side panels' text. At the end of the line |
| `sndload` | decoding a sound effect on the main thread: one played before the background thread got to it, or waited for while the thread was on it |
| `resload` | reading a resource: from the card, or from its file's copy in memory once that is there |
| `resimg=a/b` | total: art files read whole into memory, of those wanted (`src/GameSrc/resimage.c`). At the end of the line |
| `resimgmb`, `resimgms` | total: what those copies take up, in MB, and how long their thread has taken to read them, in ms |
| `readers=img:a-b,snd:a-b,xmi:a-b` | when each thread that reads ahead at start-up began and was through, in seconds since the game started (`t=`'s clock, `0.00`: not yet): the art files (`res_images`), the sound effects (`sfx_preload`), the scores (`xmi_ahead`). About 0.8-6.4, 6.6-17.2 and 6.6-7.5 on 2026-12-22 |
| `firstframe` | when the first frame began, in the same seconds: before the profile build's start-up checks (`vprof_startup_checks`). The profile build's main menu shows about 3 s later than the game's (22.0 against 18.7 s after Start on 2026-12-22) |
| `applog=lines:ms` | the game's own log (`log_log`, warnings and errors): lines written in this second, by any thread, and what they took together. A line goes out to the console's debug output and holds its thread up meanwhile |
| `applogmax=address:ms` | the longest of them and the function it was written from. In a stutter's line the same is a note, `log@address` |
| `at=level:x,y,z@heading` | where the player is when the line is written: the level's number (a `c` after it in cyberspace), the map square across and along with how far into it (`23.50` is the middle of square 23), the height and the heading in degrees, both as the game counts them. `-` outside the game. At the end of the line; a stutter's line has the same, for where the player was at the end of that frame |
| `amap=avg/max` | the level's map drawn (`amap_draw`, `src/GameSrc/amap.c`), per frame: in a side panel it is part of `ui2d` (inside the panel's redraw), on the map's own screen part of `ui2d` as well (inside `fsmap_draw_map`). After `at=`, at the end of the line |
| `lateswap=`, `light=` | frames of this second whose work was short (under 14 ms, `light`) and whose hand-over's refresh was seen, and those of them that lasted over 23 ms all the same (`lateswap`; `late=` in S12's capture, where it is the second `late=` of the line): the main thread woke late from the hand-over. With the next six, at the end of the line (step S12) |
| `onmcb=a/b` | of the `light` frames, those with the music's synthesis at work on the refresh their hand-over was for (b), and the late ones among them (a). `nearmcb=` the same with the music at work in the 4 ms before that refresh, `prevmcb=` on the refresh before the hand-over was asked for |
| `mcb0` | the music's stretches of this second that ran on the core the main thread was last seen on. 0 since S12b, which keeps the audio thread on cores 1 and 2 |
| `cutwait=avg/max` | what the main thread waited, a frame, for the worker threads' share of the GPU's list once its own was done (`gpu_cut_list`), and the longest wait of the second. A stutter's line has its frame's, after `gpucpu=`. Last in the line (step S13b) |
| `mcbmax` | the longest stretch of the music's synthesis in this second, in ms: one call of the audio thread, 2048 samples |
| `vbllag` | the most that the profiler's own thread, which sleeps on the screen's refresh at the highest priority, woke after one, in ms |
| `aprio`, `amask`, `mprio`, `mmask` | the priority and the cores (a mask) of the audio thread and of the main thread; -1 until known |
| `amaps`, `amapmax` | how many times the map was drawn in this second, and the longest single drawing in ms. A map in each side panel counts twice a redraw |
| `resmax=from#id:ms` | the slowest resource read of this second: from the card (`res`) or from memory (`resm`), its id (hex) and its time. `res#0:0.00` when nothing was read. At the end of the line |
| `alogload` | what `audiolog_play` does on the main thread to start an audio log: finding it, and starting the thread that reads it |
| `alogcpu` | the share of one core the audio thread spends on a log while it plays: converting it, a slice at each of its calls |
| `alogcbmax` | the longest of those calls in this second, in ms. A call has 43 ms before the sound runs dry |
| `alogdry` | calls of the audio thread in this second that gave silence because the log wasn't read from the card yet (not per frame). Expected at a log's start only |

### The battery

| field | what |
|---|---|
| `batt` | the battery's remaining capacity, mAh. There is no reading of the current: the drain is the slope of this over minutes. The gauge moves 3 to 5 mAh every 35 s, so two drains can only be told apart over stretches of 10 minutes or so (`VPROF_WINDOWS_PER_VARIANT`), unplugged for a few minutes beforehand |
| `battmv`, `batttemp` | its voltage in mV and its temperature in °C |
| `charging` | 1 while it is charging: such seconds say nothing about the drain |
| `sndready=a/b` | total: sound effects decoded, of those to decode ahead (`snd_preload` in `src/MacSrc/SDLSound.c`) |
| `snddecode` | total: what the background thread has spent reading and decoding them, in ms |
| `sndmem` | total: what its decoded effects take up, in MB |

A second with a large `frame_max` and a large `sndload`, `resload` or
`alogload` maximum is a stall from loading, not from drawing.

### Stutters

| field | what |
|---|---|
| `slow=20:a,34:b,50:c,100:d` | frames of this second longer than 20, 34, 50 and 100 ms: one, two, three and six screen refreshes (not per frame) |
| `skipped=a/b` | frames left out of the timings in this second, and the longest in ms. A self-check draws its frame twice: a hitch you can see, but the profiler's own |
| `logwrite` | how long the main thread took to build the previous second's lines and queue them, in ms. Between two frames, so in no frame's time, but the screen waits for it |
| `logio` | the longest write of the log's own thread since the line before, in ms. Nothing waits for it, unless a read or a write of the game's falls on it. About 25 to 80 ms as a rule; over 1 s now and then is the card's own. Before 2026-12-22 a figure of tens of seconds came in heavy views: the writer, below the workers, got no core (PERFORMANCE.md, "The log's writer kept off the cores"), and others that used the card waited with it. Such a figure now is a bug |
| `logdrop` | total: times the lines found the queue full and were dropped. Must be 0 |

A frame is a stutter when it takes at least 25 ms and half again as
long as the average frame of the second before, so that a place that
runs steadily at 40 fps isn't one long stutter. The four worst since
the log was last written each get a line of their own, after that
second's line:

```
spike t=412.38 mode=1 frame=212.40 input=0.20 sim=0.61 render3d=209.10 ui2d=0.00 present=2.10 other=0.39 | traverse=3.10 sendview=205.80 raster=0.00 record=0.40 helpscan=1.20 hud=0.90 viewout=0.20 sndload=205.10 resload=0.00 alogload=0.00 outlined=0.30 reswrite=0.00 respack=0.00 reslzw=0.00 resio=0.00 | gpuwait=0.40 gpusubmit=0.30 gpuupload=0.20 gputex=12.0KB swapwait=0.00 cmds=140 views=1 at=1:23.50,41.25,96@180
```

`t` is when the frame ended, in seconds. The times are that one
frame's, in ms, under the names of the second's line; `other` is what
the five parts of a frame leave. `cmds` and `views` are the frame's
counts. `grep '^spike' profile.txt` lists a capture's stutters.

The line ends with `notes=`: the frame's ten longest pieces of 1 ms and
more, longest first, as `ms:name`, with `@address` and `#number/number`
where the piece has them:

```
notes=98.41:input_chk();97.02:uiPoll;96.80:ui@810a1234#4;61.04:res#4d2/52311;9.66:render_run()
```

| name | what |
|---|---|
| a statement, such as `ai_run()` or `inventory_draw()` | what a timer wraps: `VPROF_RUN` gives its statement's own text as the name, spaces taken out |
| `ui@address#type` | a handler of the interface library called for an input event of that type (hex): the function at that address |
| `pad@address#action` | the function of a button's action, and the action's number (hex; `VitaPadAction`, `vitapad.h`) |
| `res#id/bytes` | a resource read from the card: its id (hex) and its size |
| `resm#id/bytes` | the same read from its file's copy in memory |
| `view@address` | a 3D view drawn (`fr_rend`), and where it was asked for from |
| `inv_select@address#row`, `inv_use@…`, `inv_drop@…` | a click in the inventory handed to the page's own function at that address, for that row (hex) |
| `mfd_handler@address#function/panel`, `mfd_simp@…` | a click on a side panel handed to the panel function's handler at that address |
| `copy_file#0/bytes` | a whole file copied: a save to its slot (with its sync and two renames), a slot back for a load, the archive for a new game |
| `save_head`, `write_level_to_disk#level`, `level_save_open`, `level_save_pieces#count`, `level_save_close` | what a save is made of: the player and the schedules written, then the level, piece by piece |
| `empty_slate`, `closedown_game`, `load_head`, `load_level_from_file#level`, `free_dynamic_memory`, `level_load_open`, `level_load_pieces`, `level_load_close`, `load_dynamic_memory`, `load_level_data`, `obj_load_art` | what a load, a new game or a change of level is made of |
| `wait_cursor@address` | the frame `begin_wait()` presents to show the wait cursor, and who asked for it. A present waits for the screen: up to 16.7 ms |
| `audiolog_bark_play@address#bark` | a bark set off, and from where |
| `EDMS_soliton_vector`, `edms_delete_go`, `obj_move_to#object`, `compare_locs` | what `physics_run()` is made of |
| `fade_into_location#x/y`, `check_entrance_triggers#x/y`, `check_hazard_regions` | what `compare_locs` does when the player steps onto a new map square: the music's change, the square's triggers |
| `xmi_file#bytes`, `xmi_ahead#bytes`, `xmi_parse#tracks`, `xmi_setup_mode#mode` | inside `ReadXMI`: the score's file read from the card (`xmi_file`) or taken from those read ahead (`xmi_ahead`), and taken apart, the first time it is wanted (after that it is kept); and the music device set up for it, at every change |
| `trap#kind/object` | a trap run (`grind_trap`): its kind (hex) and the object that set it off. Inside `check_entrance_triggers` it is what stepping on a square did |
| `musicai_shutdown#score`, `MacTuneLoadTheme#score`, `StopTheMusic`, `FreeXMI`, `ReadXMI`, `theme_tables`, `MacTuneStartCurrentTheme` | what the music's change of zone is made of: its threads stopped, the old score let go, the new one and its tables read from the card, the track started. The number is the score's (hex) |
| `audiolog_stop`, `MacTuneUpdateVolume`, `snd_stop_music`, `Mix_HookMusic` | what `audiolog_play` does around reading and starting its log |
| `read_email`, `audiolog_play`, `inventory_draw_new_page`, `email_skip_lines`, `email_draw_text`, `make_email_cursor`, `inventory_clear`, `mfd_notify_func`, `play_vmail` and the like | what opening a mail or turning its page is made of (`src/GameSrc/email.c`) |
| `amap_draw#zoom` | the level's map drawn, and its zoom. Inside `mfd@…` when the map is in a side panel, inside `fsmap_draw_map()` on the map's own screen |
| `fsmap_interface_draw()`, `fsmap_draw_map()`, `fsmap_button_redraw()`, `fsmap_message_redraw()`, `fsmap_draw_screen(cf)` | the full-screen map's loop (`src/GameSrc/amaploop.c`, mode 8): the frame around the map, the map, its buttons, its message line, and the copy to the screen. All counted in `ui2d` |
| `resimage_poll`, `loopmode_switch`, `MousePollProc`, `status_bio_update`, `ZoomDrawProc#0` and `#1`, `message_clear_check`, `olh_scan_render_begin`, `olh_scan_render_end`, `AnimRecur`, `olh_overlay` | the parts of the main loop and of the game's loop that belong to no phase, each by its function's name: what a frame's `other=` is made of, if it is the game's code at all (step S13b) |
| `mfd@address#function/panel` | a side panel redrawn (`mfd_update_current_slot`): the panel function at that address, its number (hex, the `MFD_*_FUNC` of `mfdext.h`) and which panel, 0 left, 1 right |
| `uiPoll`, `poll_mouse` | the two parts of `input_chk()` |

In a stutter's line, `reswrite=` is the frame's time in `ResWrite`,
resources written to a file (a level saved), `reslzw=` the part of it
spent compressing them and `resio=` the part spent in the file's seeks
and writes. `respack=` is the time spent packing a file
whose resources were replaced: at its next opening for writing, not
when they are written (`src/Libraries/RES/Source/resbuild.c`).

The pieces sit inside one another: a handler that has a resource read
shows both, and that is how to read them. An address is looked up in
the build that made the capture:

```
arm-vita-eabi-nm -n build-profile/systemshock | awk '$1 <= "810a1234"' | tail -1
```

(in the build's Docker image; the last symbol at or under the address
is the function). The session's first lines have
`sym vprof_frame_end=`, that function's address on the console: if it
isn't the one `nm` gives, the game was loaded elsewhere and every
address is off by the difference. It is not the same from one capture
to the next (0, 0x3a000 and 0x79000 so far): take it from each
session's own line, and look the addresses up in the file of the
build that session ran. A
stutter in a second that isn't logged (the screen changed) still gets
its line, with the next second's.

A stutter's line has, after `at=`, `gpucpu=calls/ms`: the calls of
that frame's GPU views that the CPU drew, and their time (step S13; a
second's `gpucpu=` is the average of its frames). It also carries the
frame's hand-over to the screen (step S12): `vbl=` the refreshes the frame spanned,
`swapat=` how many ms after a refresh the hand-over was asked for,
`vbllag=` how late the refresh's thread woke for the refresh the
hand-over was for, and `mcb=` the music's stretches of synthesis about
that refresh, each as `start+length@core` in ms counted from it
(negative: before it; `+going`: not finished at the frame's end; `-`:
none; `?`: the hand-over didn't wait, its refresh was still to come).
Then `mcbf=`, the music's stretches during the frame whatever the
frame did, the same way but counted from the frame's start.

A frame shown a refresh late for all its short work has a line of its
own, whether or not it is long enough for a stutter's, up to 8 a
second:

```
late t=341.30 frame=25.23 work=8.75 swapwait=16.48 vbl=2 swapat=8.41 vbllag=0.05 mcb=-3.10+8.42@1
```

A stall has a line of its own: the log's writer in one call to the card
for over a second, or the main thread with no frame begun or ended for
as long. A thread of the profiler's (`vprof_watch`, priority 64, any
core) looks every 100 ms. While the stall lasts it samples the game's
busy threads with `sceKernelGetThreadInfo`: the log's writer (`wr`), the
main thread, the two raster workers (`w1`, `w2`) and the audio thread.
The line comes at the first second's line after the stall, up to 8 at a
time. A save to slot 8 (2026-12-23):

```
stall t=121.87 wrms=0 mainms=1107 phase=- n=2 wr=run:0,ready:0,wait:2,other:0 wron=0/0/0/0 wrwt=80000001/ffffffff wrcpu=2 main=run:1,ready:0,wait:1,other:0 mainon=1/0/0/0 mainwt=10/10659 maincpu=0 w1=run:0,ready:0,wait:2,other:0 w1on=0/0/0/0 w1wt=20/40010109 w1cpu=1 w2=... audio=...
```

| field | what |
|---|---|
| `t` | when the first of the two held began, in seconds |
| `wrms`, `mainms` | how long each was held, the longest seen, in ms (0: not held) |
| `phase` | the writer's calls seen held: `open`, `write`, `close` (`-`: the writer wasn't held) |
| `n` | samples, one every 100 ms |
| `wr=`, `main=`, `w1=`, `w2=`, `audio=` | in how many samples the thread was running, ready (wanting a core), waiting (in the kernel: the card, a lock, a nap) or something else (`other`: not there yet, as the writer before the first line) |
| `…on=a/b/c/d` | of the samples it was running, how many on cores 0, 1, 2 and 3 (`/?n`: a core outside those) |
| `…wt=type/id` | the kernel's wait type and wait ID, in hex, the last seen while waiting. Seen: `20` a semaphore (the workers', on their `rastq_wake`), `80000001` a nap (`SDL_Delay`) |
| `…cpu` | the core the thread last ran on |
| `lost` | stalls not kept since the last line: more than 8 waited to be logged |

`sceKernelGetThreadRunStatus`, which would say what each core runs,
crashed the thread that called it (C2-12828-1): it isn't used. Which
core is free is read from the threads above: a core none of them runs
on runs something else or nothing.

Reading it: the writer `ready` for many samples while a core is free of
the threads above means the scheduler; the writer `wait` (not on its
nap) means the card or the file system. A load (0.6 to 0.9 s, under the
second as a rule) and a save (about 1 to 1.1 s) are the main thread's
own: `mainms` alone, the main thread running or waiting on the card.
With the game in the background (PS, LiveArea) every thread of it is
stopped: back in the game, a stall of the main thread as long as that
comes, which isn't the game's.

### The self-checks' results

| field | what |
|---|---|
| `check=a/b` | total: rows that differed / CPU views checked. `a` must be 0 |
| `leaks` | total: rows a thread wrote outside its band. Must be 0 |
| `gpudiff=a/b` | total: pixels the GPU drew differently from the CPU / pixels compared. A few percent is normal: edges and light bands fall a pixel apart |
| `hudcheck=a/b` | total: kept HUD pictures that differed from a fresh drawing / compared. `a` must be 0 |
| `sidecheck=a/b/c` | total, over the GPU pictures compared: pixels marked lit in the side buffer / of those, the ones whose index there isn't the picture's / pixels with a side buffer. `b` must be 0; `a` is most of `c` in the station |
| `cmpms` | the second's longest comparison of a GPU picture with the CPU's, on the game's thread, in ms: the side buffer's check, and a frame dump's copy |
| `dumpms` | how long the last frame dump took its writer thread to put on the card, in ms (0 before the first) |

### Traps

- **`fps` above 60.** It is 1000 / `frame_avg`, over the frames that
  count. With Checks it reads 61 to 63 at the screen's 60: a check's
  long frame is left out of the average, and the short frames that
  catch up after it are not. With Timings it reads 60.0. The same happens for a second after a switch to a faster path.
- **Fields that contain others.** `render3d` contains `traverse` and
  `sendview`; `traverse` contains `raster`; with the GPU renderer
  `render3d` and `sendview` also contain `helpscan`, which runs while
  the GPU draws. Don't add up a field and its parts.
- **Stalls.** One frame of 150 ms pulls a second's average far down.
  Look at `frame_max` and set such seconds aside; the stall itself has
  a `spike` line (see [Stutters](#stutters)).
- **The log keeps growing.** Delete it before a capture.

## Analysing a capture

Three rules have held up:

1. **Compare inside one capture.** Two captures taken at different
   spots, or at the same spot on different days, don't compare. With
   Variants on Alternate, the alternating `var=` gives both paths in
   the same place.
2. **Take medians of the seconds**, not the mean: a stall or a check
   frame's neighbour doesn't move a median.
3. **Cut the capture** by the `check` numbers noted while playing and
   by `mode`, and look at each part and each `var` on its own. Keep
   the seconds with `checks=1` out of any timing.

A starting point, in Python. It reads a capture and prints medians for
the parts you name:

```python
import re, statistics, sys

rows = [dict(re.findall(r'(\w+)=([^\s|]+)', line))
        for line in open(sys.argv[1]) if line.startswith('t=')]

def num(row, field, part=0):          # part 0: average, 1: most in a frame
    return float(row[field].split('/')[part].rstrip('%KB'))

def checks(row):                      # the number noted from the overlay
    return int(row['check'].split('/')[1])

parts = [(0, 100, 'standing still'), (100, 200, 'walking')]   # by check number
fields = ['fps', 'frame_avg', 'swapwait', 'render3d', 'present']

for first, last, name in parts:
    for var in sorted({r['var'] for r in rows}):
        part = [r for r in rows
                if first <= checks(r) < last and r['var'] == var
                and r['mode'] in '01'             # in the game
                and r.get('checks', '0') == '0'   # no self-check
                and num(r, 'frame_max') < 60]     # no stall in it
        if part:
            print(name, 'var', var, len(part), 'seconds:',
                  ' '.join('%s=%.2f' % (f, statistics.median(num(r, f) for r in part))
                           for f in fields))
```

## Self-checks and frame dumps

The first two run in every profile build. The others only while the
Profiler page's Profile is on Checks (`checks=1`): until then `check=`,
`leaks=`, `gpudiff=`, `hudcheck=` and `sidecheck=` stay at zero and no
dump is written. Turned back to Timings, their totals stay where they
were.

| check | when | what it compares | where the result is |
|---|---|---|---|
| division | at start-up | the fast fixed-point division against the exact one, a million cases | first line of the session in `profile.txt` |
| GPU shaders | at start-up, in every build | known patterns drawn by each pair of shaders against what they must give | `gpu.txt` (in the game's own build only when one fails), and the session's second line |
| CPU replay | one view in 63, when the CPU draws | the recorded calls replayed against the same calls drawn directly; and each thread kept to its rows | `check=`, `leaks=` |
| GPU picture | one view in 63, when the GPU draws | the GPU's picture against the CPU's; and, with smooth shadows, against its side buffer | `gpudiff=`, `sidecheck=`, and the dumps |
| kept HUD pictures | one text in 64, one bitmap in 2,039 | the copy against a fresh drawing | `hudcheck=` |

A **frame dump** is written for the third GPU comparison of a session,
and then for each one that differs more than any before and by more
than 5% of its pixels. Each is four files in `gpudumps/`, six with smooth
shadows:

| file | what |
|---|---|
| `NN-gpu.raw`, `NN-cpu.raw` | the two pictures: one byte a pixel (a palette number), row after row, no header |
| `NN-palette.raw` | 256 colours, four bytes each: red, green, blue, alpha |
| `NN-side.raw` | the GPU picture's side buffer: four bytes a pixel, the palette number, the texel, the light level in sixteenths of a row, and 0x5A for a lit texture (docs/SHADOWS.md) |
| `NN-ltab.raw` | the light table it was drawn with: 16 rows of 256 palette numbers |
| `NN-info.txt` | `width`, `height`, which comparison it was, how many pixels differed; `side` 1 if there is a side buffer, its `lit` pixels and their `mismatch`es |

`docs/shadows_preview.py NN` makes pictures of the smooth shadows from
the last three.

To look at a pair on a PC, this writes `NN-gpu.ppm` and `NN-cpu.ppm`,
which any image viewer opens:

```python
import re, sys

stem = sys.argv[1]                     # e.g. docs/profiles-gpu/gpudumps-step-12/02
info = dict(re.findall(r'(\w+)=(\d+)', open(stem + '-info.txt').read()))
width, height = int(info['width']), int(info['height'])
palette = open(stem + '-palette.raw', 'rb').read()

for side in ('gpu', 'cpu'):
    pixels = open('%s-%s.raw' % (stem, side), 'rb').read()
    with open('%s-%s.ppm' % (stem, side), 'wb') as out:
        out.write(b'P6 %d %d 255\n' % (width, height))
        out.write(b''.join(palette[4 * p:4 * p + 3] for p in pixels))
```

## Adding a measurement

### A timer

1. Add a name to `vprof_phase_t` in `src/Libraries/H/vprof.h`, before
   `VPROF_PHASE_COUNT`. The header is in the libraries' include folder
   so that library code can use it too.
2. Wrap the code:

   ```c
   VPROF_RUN(VPROF_MYPHASE, my_function(a, b));
   ```

   or, around more than one statement:

   ```c
   VPROF_MARK_BEGIN(VPROF_MYPHASE);
   ...
   VPROF_MARK_END(VPROF_MYPHASE);
   ```

3. Print it in `vprof_window_flush` in `src/GameSrc/vprof.c`: a
   `name=%.2f/%.2f` at the **end** of the format string, and
   `frame_avg_ms(VPROF_MYPHASE, g_frame_samples),
   frame_max_ms(VPROF_MYPHASE)` at the end of the arguments. New fields
   go last so that scripts written for older captures still read the
   line.

A piece that should only be named when a frame stutters needs no
phase: `VPROF_NOTE("name", address_or_NULL, number, number, statement);`
puts it among the frame's notes (see [Stutters](#stutters)).
`VPROF_RUN_AS(phase, "name", number, number, statement)` is a phase's
timer under a name and numbers of its choosing.

Things to know:

- A phase run several times in a frame is summed over the frame.
- Phases may sit inside one another; nothing is subtracted, so the
  outer one contains the inner one.
- `VPROF_MARK_BEGIN`/`END` keep one start time per phase: don't use
  them where the same phase can begin again before it has ended.
  `VPROF_RUN` has no such limit.
- **Main thread only.** The timers aren't protected against two
  threads. The audio thread hands its one figure over with
  `vprof_audio_add`, which is atomic: do the same for another thread.

### A counter

Count into a global (the recorder's are in `rastq_stats`, the GPU
code's in `vgpu_counters`), set it back to zero in `vprof_window_reset`,
and print it divided by `g_frame_samples` in `vprof_window_flush`. A
counter that must survive frames left out of the timings, like a
check's result, also has to be carried over in `vprof_frame_end`, where
a discarded frame's counts are rolled back.

### Comparing two ways of doing something

With the Profiler page's Variants on Alternate (`profile-variants =
alternate` in `prefs.txt`), `vprof_variant` goes round
`VPROF_VARIANT_COUNT` values, one every `VPROF_WINDOWS_PER_VARIANT`
logged seconds, and only changes between two seconds. Read it where
the two ways part:

```c
#ifdef VITA_PROFILE
    use_new_way = vprof_variant != 0;
#endif
```

(in a file the PC tests also compile, such as `rastq.c`, test
`defined(__vita__) && defined(VITA_PROFILE)` instead)

and every log line says which was on. At present it is read in
`hud_overlay_wanted` in `src/GameSrc/frsetup.c`: 0 draws the full-screen
HUD into the view after the wait for the GPU, 1 into its overlay during it
(PERFORMANCE.md, S14). Until S14 it was the 8-bit way (0) against the
smooth shadows' (1). Each piece of work redefines what the values mean; raise
`VPROF_VARIANT_COUNT` to compare three. On 1 only, the build stays on
1, so 1 should be what the game does.

### Leaving a frame out

A frame that does extra work for the profiler's own sake, a comparison
for instance, calls `vprof_frame_discard()`. Its times and counts are
dropped as if it hadn't happened.

## Good practice

- **Fix the conditions and write them down**: resolution (960x544),
  detail (Max), stock clocks, and the Midi Player on DOSBox OPL3. The
  music's synthesis takes a share of a core and the other players take
  more.
- **Stand still for a first figure.** Start a new game and don't touch
  the controls for a minute: the same view every time, in every
  capture. Then go and measure the places that matter.
- **A minute a place**, or, when two ways alternate, long enough for
  each to have had its stretches there (`VPROF_WINDOWS_PER_VARIANT`
  seconds each).
- **Note what you did, with the `check` number**, as you go. A capture
  without notes is hard to cut up afterwards.
- **Say what was not measured.** A capture only shows where you went.
- **The PC test is not a profiler.** `tests/rastq/run.sh` checks that
  the drawing paths give the same pictures, on the PC, in a few
  minutes. It says nothing about time on the Vita. Run it before you
  build for the console; it is what catches a wrong picture early.
