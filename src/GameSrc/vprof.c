// On-device profiler for the VITA_PROFILE build: see docs/PERFORMANCE.md,
// "How to measure", for the spec this implements.

#ifdef VITA_PROFILE

#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <SDL.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <vita2d.h>

#include "Prefs.h"
#include "Shock.h"
#include "fix.h"
#include "mainloop.h"
#include "rastq.h"
#include "rastqthr.h"
#include "vprof.h"
#include "VitaGpu.h"
#include "hudkeep.h"
#include "resimage.h"
#include "map.h"
#include "objects.h"
#include "player.h"

#define VPROF_FIXDIV_CHECK_CASES 1000000
// A stutter: a frame of at least this long that is also half again as long
// as the average frame of the window before. The worst few are logged, each
// on a line of its own.
#define VPROF_SPIKE_MIN_US 25000
#define VPROF_SPIKES_KEPT 4
#define VPROF_WORKERS (RASTQ_THREADS - 1)
// A frame's longest pieces, of those it was told about (vprof_note), from
// this long up
#define VPROF_NOTES_KEPT 10
#define VPROF_NOTE_MIN_US 1000

// Per-call stats (one sample per VPROF_RUN/VPROF_MARK_END invocation).
// Phases other than VPROF_RASTER fire exactly once per mainloop iteration,
// so these already happen to equal "per frame" for them; VPROF_TRAVERSE,
// VPROF_SENDVIEW and VPROF_RASTER can fire more than once per frame (once
// per fr_rend() view: the main view, plus one per visible hacked security
// camera), so they need the separate per-frame accumulation below instead.
typedef struct {
    SceInt64 total_us;
    SceInt64 max_us;
    int samples;
    int calls; // only meaningful for VPROF_RASTER
} vprof_call_accum_t;

// Per-frame totals: every call to a phase within one game frame (one
// mainloop() iteration, possibly spanning several fr_rend() views) is
// summed here first, then folded into the window once per frame. This is
// what nests correctly against frame_avg/render3d (traverse <= render3d
// <= frame_avg always holds).
typedef struct {
    SceInt64 total_us;
    SceInt64 max_us;
} vprof_frame_accum_t;

static vprof_call_accum_t g_call_accum[VPROF_PHASE_COUNT];
static SceInt64 g_mark_t0[VPROF_PHASE_COUNT];

// A discarded frame leaves no trace: its per-call stats are rolled back to
// this copy, taken when the frame began.
static vprof_call_accum_t g_call_accum_at_frame_begin[VPROF_PHASE_COUNT];
static rastq_stats_t g_rastq_at_frame_begin;
static vgpu_counters_t g_vgpu_at_frame_begin;
static int g_frame_discard = 0;

// 3D views drawn in the window's frames
static unsigned g_views;

static SceInt64 g_frame_phase_total_us[VPROF_PHASE_COUNT];
static vprof_frame_accum_t g_frame_accum[VPROF_PHASE_COUNT];

static SceInt64 g_frame_t0;
static SceInt64 g_frame_total_us;
static SceInt64 g_frame_max_us;
static int g_frame_samples;

static SceInt64 g_window_start_us;
static short g_window_loop_mode = -1;
static int g_window_open = 0;

int vprof_variant = 1;
int vprof_checks = 0;
static int g_windows_in_variant = 0;

// What the Profiler page asks for, taken between two windows so that none
// mixes two settings.
static void vprof_apply_settings(void) {
    vprof_checks = gShockPrefs.profChecks;
    // An odd interval, so that with two views a frame the check takes them
    // in turn; 0 checks none.
    rastq_set_check_interval(vprof_checks ? 63 : 0);
    if (!gShockPrefs.profAlternate) {
        vprof_variant = 1;
        g_windows_in_variant = 0;
    }
}

// What the workers had done when the window began, and their share of the
// last whole window: in jobs, awake without one, asleep.
typedef struct {
    double job, spin, sleep; // percent of the window
    unsigned jobs, sleeps;
} vprof_worker_share_t;
static rastq_worker_times g_workers_at_window[VPROF_WORKERS];
// The window that just ended left its last reading there: the next one
// starts from it, so that no time falls between the two (writing the log
// takes tens of milliseconds).
static int g_workers_read;
static vprof_worker_share_t g_worker_share[VPROF_WORKERS];
// The GPU's lists per frame in that window: cut by all the threads, by the
// caller alone, and the calls in the latter
static double g_lists_shared, g_lists_solo, g_lists_solo_calls;
// The overlay's figures, of the last whole window as its log line gives
// them: those of the window under way read 0 frames just after it starts
static struct {
    double fps, frame_avg, frame_max, music;
    double input, sim, render3d, ui2d, present;
    double traverse, raster, record, cmds, batches, wait;
    double gpuwait, gpucpu;
} g_shown;

// Frames of the window longer than one, two, three and six screen refreshes
static const SceInt64 SLOW_US[] = {20000, 34000, 50000, 100000};
#define VPROF_SLOW_STEPS ((int)(sizeof(SLOW_US) / sizeof(SLOW_US[0])))
static int g_slow[VPROF_SLOW_STEPS];
// Frames left out of the window's timings, and the longest
static int g_skipped;
static SceInt64 g_skipped_max_us;

typedef struct {
    const char *what;
    const void *who;
    int a, b;
    SceInt64 us;
} vprof_note_t;
// The slowest resource read since the second's line: which, from where
// ("res" the card, "resm" memory), and how long
static long long g_res_max_us;
static int g_res_max_id;
static const char *g_res_max_from = "res";

// The frame under way's, longest first
static vprof_note_t g_frame_notes[VPROF_NOTES_KEPT];
static int g_frame_note_count;

// A frame's hand-over to the screen, against the screen's refreshes and the
// music's stretches of work (docs/PERFORMANCE.md, step S12)
#define VPROF_SWAP_MCBS 3
typedef struct {
    short vbl;         // refreshes the frame spanned; -1: not known
    char late;         // two or more, with work short enough for one
    char known;        // the refresh the hand-over was for has been seen
    int work_us, wait_us;
    int swapat_us;     // the hand-over was asked for this long after a refresh; -1: not known
    int lag_us;        // how late the refresh's thread woke for the one after
    int mcb_n;         // the music's stretches about that refresh:
    struct {
        int rel_us;    // when it began, from the refresh
        int length_us; // -1: still going at the frame's end
        int cpu;
    } mcb[VPROF_SWAP_MCBS];
    int frame_mcb_n;   // and those during the frame, counted from its start
    struct {
        int rel_us, length_us, cpu;
    } frame_mcb[VPROF_SWAP_MCBS];
} vprof_swap_t;

typedef struct {
    SceInt64 at_us; // when the frame ended
    SceInt64 frame_us;
    short mode;
    vprof_swap_t swap;
    vprof_note_t notes[VPROF_NOTES_KEPT];
    int note_count;
    SceInt64 phase_us[VPROF_PHASE_COUNT];
    unsigned long long gpu_wait_us, gpu_submit_us, upload_us, texture_bytes, swap_wait_us;
    unsigned long long gpu_cut_wait_us; // the frame's wait for the workers' share of the GPU's list
    unsigned long long gpu_cpu_us; // the frame's calls of a GPU view that the CPU drew
    unsigned gpu_cpu_calls;
    unsigned cmds, views;
    char place[40]; // where the player was (vprof_place)
} vprof_spike_t;
// The worst stutters since the log was last written, in the order they came
static vprof_spike_t g_spikes[VPROF_SPIKES_KEPT];
static int g_spikes_kept;
static unsigned g_spikes_total;
static vprof_spike_t g_last_spike;
static SceInt64 g_prev_frame_avg_us;

// How long the main thread last took to build the log's lines and queue them:
// between two frames, so in no frame's time, but the screen waits for it.
static SceInt64 g_logwrite_us;

// Music synthesis time, added by the audio thread and taken by the main
// thread once per window, so only these two touch it, atomically.
static unsigned g_audio_us = 0;
// The same for an audio log's callback, and its longest call
static unsigned g_alog_us = 0;
static unsigned g_alog_max_us = 0;
static unsigned g_alog_dry = 0; // its calls that had nothing to give
static int g_audio_cpu = -1;
static int g_main_cpu = -1;

// ---- the hand-over to the screen (step S12) ------------------------------
//
// A frame whose work was short is sometimes shown a refresh late, and more
// often the more the music costs. To see whether the music's thread is at
// work when that happens: the time of each refresh, noted by a thread that
// sleeps on them; each stretch of the music's synthesis, noted by the audio
// thread; and when the frame's hand-over was asked for and came back.
//
// Times are the process clock's low 32 bits, in microseconds: right for
// differences of under half an hour.
#define VBL_KEPT 32
#define MCB_KEPT 16
// A little over a refresh. The refresh's thread wakes at a refresh or after
// it, never before, so a refresh is taken to be at the wake-up or this long
// after the one before, whichever is sooner: a late wake-up doesn't move it.
#define VBL_PERIOD_US 16700
// A refresh, at the screen's 59.94 a second
#define VBL_REFRESH_US 16683
// work that leaves a frame time to make the next refresh, and a frame that
// missed it all the same
#define SWAP_LIGHT_US 14000
#define SWAP_LATE_US 23000
// the music counts as near a refresh when it worked in this long before it
#define MCB_NEAR_US 4000

static uint32_t g_vbl_at[VBL_KEPT];
static uint32_t g_vbl_lag[VBL_KEPT]; // how late the thread woke for each
static unsigned g_vbl_count;         // the refresh's thread writes these three
static unsigned g_vbl_lag_max;
static SDL_Thread *g_vbl_thread;

static struct {
    uint32_t start, length;
    int cpu;
} g_mcb[MCB_KEPT];
static unsigned g_mcb_count;   // the audio thread writes these
static uint32_t g_mcb_running; // the start of the stretch under way, its low bit set; 0: none
static unsigned g_mcb_max_us;
static unsigned g_mcb_on_main; // stretches on the core the main thread was last seen on
static int g_audio_prio = -1, g_audio_mask = -1;
static SceUID g_audio_tid; // for the stall watcher
static int g_main_prio = -1, g_main_mask = -1;

static uint32_t g_swap_asked, g_swap_done;
static int g_swap_seen;
static vprof_swap_t g_swap; // the frame's
// in this window: frames with short work whose refresh was seen, those of
// them shown late, and the same of those with the music at work on that
// refresh, or near it
static int g_swap_light, g_swap_late, g_swap_on, g_swap_on_late, g_swap_near, g_swap_near_late;
static int g_swap_prev, g_swap_prev_late; // and with the music at work on the refresh before the asking
// the late ones of this window, for a line each
#define VPROF_LATE_KEPT 8
static struct {
    SceInt64 at_us, frame_us;
    vprof_swap_t swap;
} g_lates[VPROF_LATE_KEPT];
static int g_lates_kept;

static int vbl_thread(void *unused) {
    uint32_t at = 0;
    int first = 1;

    (void)unused;
    // above everything else of the game's: it does next to nothing, and its
    // wake-ups are the measure
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_ALL);
    sceKernelChangeThreadPriority(sceKernelGetThreadId(), 64); // the highest a program may ask for
    for (;;) {
        unsigned n = g_vbl_count;
        uint32_t now, lag;

        sceDisplayWaitVblankStart();
        now = (uint32_t)sceKernelGetProcessTimeWide();
        // (a wake-up most of a refresh late is taken for a refresh missed)
        if (first || (int32_t)(now - (at + VBL_PERIOD_US)) < 0 || now - (at + VBL_PERIOD_US) > 12000)
            at = now;
        else
            at += VBL_PERIOD_US;
        first = 0;
        lag = now - at;
        g_vbl_at[n % VBL_KEPT] = at;
        g_vbl_lag[n % VBL_KEPT] = lag;
        __atomic_store_n(&g_vbl_count, n + 1, __ATOMIC_RELEASE);
        if (lag > __atomic_load_n(&g_vbl_lag_max, __ATOMIC_RELAXED))
            __atomic_store_n(&g_vbl_lag_max, lag, __ATOMIC_RELAXED);
    }
    return 0;
}

void vprof_swap(long long asked, long long done) {
    g_swap_asked = (uint32_t)asked;
    g_swap_done = (uint32_t)done;
    g_swap_seen = 1;
}

// Works out g_swap for the frame that ends now, and counts it.
//
// The hand-over comes back just after a refresh, when the refresh's thread
// may not have noted it yet: so the refresh the hand-over was for is taken
// to be a period after the last one noted before the asking, with the
// thread's own note of it if that is there; and a frame is late by its
// length, not by a count of the notes.
static void vprof_swap_look(SceInt64 frame_t0, SceInt64 frame_end, SceInt64 elapsed) {
    vprof_swap_t *w = &g_swap;
    unsigned count = __atomic_load_n(&g_vbl_count, __ATOMIC_ACQUIRE), k;
    unsigned mcbs = __atomic_load_n(&g_mcb_count, __ATOMIC_ACQUIRE);
    uint32_t t0 = (uint32_t)frame_t0, end = (uint32_t)frame_end, before = 0, after, running;
    int have_before = 0, on = 0, near = 0, prev = 0;

    memset(w, 0, sizeof(*w));
    w->vbl = -1;
    w->swapat_us = -1;
    w->lag_us = -1;
    // the music's stretches during the frame, whatever the frame did
    for (k = mcbs > MCB_KEPT ? mcbs - MCB_KEPT : 0; k < mcbs && w->frame_mcb_n < VPROF_SWAP_MCBS; k++) {
        uint32_t start = g_mcb[k % MCB_KEPT].start, stop = start + g_mcb[k % MCB_KEPT].length;

        if ((int32_t)(stop - t0) <= 0 || (int32_t)(start - end) >= 0)
            continue;
        w->frame_mcb[w->frame_mcb_n].rel_us = (int32_t)(start - t0);
        w->frame_mcb[w->frame_mcb_n].length_us = (int)g_mcb[k % MCB_KEPT].length;
        w->frame_mcb[w->frame_mcb_n].cpu = g_mcb[k % MCB_KEPT].cpu;
        w->frame_mcb_n++;
    }
    if (!g_swap_seen || count < 2)
        return;
    g_swap_seen = 0;
    w->wait_us = (int32_t)(g_swap_done - g_swap_asked);
    w->work_us = (int)elapsed - w->wait_us;
    for (k = count > VBL_KEPT ? count - VBL_KEPT : 0; k < count; k++) {
        uint32_t at = g_vbl_at[k % VBL_KEPT];

        if ((int32_t)(at - g_swap_asked) <= 0) {
            before = at;
            have_before = 1;
        }
    }
    if (!have_before)
        return;
    w->swapat_us = (int32_t)(g_swap_asked - before);
    after = before + VBL_REFRESH_US;
    for (k = count > VBL_KEPT ? count - VBL_KEPT : 0; k < count; k++) {
        uint32_t at = g_vbl_at[k % VBL_KEPT];

        if ((int32_t)(at - after) > -3000 && (int32_t)(at - after) < 3000) {
            after = at;
            w->lag_us = (int)g_vbl_lag[k % VBL_KEPT];
        }
    }
    // refreshes from the frame's start to its end, by their period
    w->vbl = (short)(((int32_t)(end - before) + VBL_REFRESH_US) / VBL_REFRESH_US -
                     ((int32_t)(t0 - before) + VBL_REFRESH_US) / VBL_REFRESH_US);
    w->late = elapsed > SWAP_LATE_US && w->work_us < SWAP_LIGHT_US;
    w->known = (int32_t)(after - end) < 500;
    if (!w->known)
        return; // the hand-over didn't wait: its refresh is still to come

    for (k = mcbs > MCB_KEPT ? mcbs - MCB_KEPT : 0; k < mcbs; k++) {
        uint32_t start = g_mcb[k % MCB_KEPT].start, stop = start + g_mcb[k % MCB_KEPT].length;

        // (from the refresh before the asking: the frame handed over then
        // may be the one that was held up)
        if ((int32_t)(stop - (before - MCB_NEAR_US)) < 0 || (int32_t)(start - end) > 0)
            continue;
        if (w->mcb_n < VPROF_SWAP_MCBS) {
            w->mcb[w->mcb_n].rel_us = (int32_t)(start - after);
            w->mcb[w->mcb_n].length_us = (int)g_mcb[k % MCB_KEPT].length;
            w->mcb[w->mcb_n].cpu = g_mcb[k % MCB_KEPT].cpu;
            w->mcb_n++;
        }
        if ((int32_t)(start - after) <= 0 && (int32_t)(stop - after) >= 0)
            on = 1;
        if ((int32_t)(start - after) <= 0 && (int32_t)(stop - (after - MCB_NEAR_US)) >= 0)
            near = 1;
        if ((int32_t)(start - before) <= 0 && (int32_t)(stop - before) >= 0)
            prev = 1;
    }
    running = __atomic_load_n(&g_mcb_running, __ATOMIC_RELAXED);
    if (running != 0 && (int32_t)((running & ~1u) - after) <= 0) {
        on = near = 1;
        if (w->mcb_n < VPROF_SWAP_MCBS) {
            w->mcb[w->mcb_n].rel_us = (int32_t)((running & ~1u) - after);
            w->mcb[w->mcb_n].length_us = -1;
            w->mcb[w->mcb_n].cpu = -1;
            w->mcb_n++;
        }
    }
    if (w->work_us < SWAP_LIGHT_US) {
        g_swap_light++;
        g_swap_late += w->late;
        g_swap_on += on;
        g_swap_on_late += on && w->late;
        g_swap_near += near;
        g_swap_near_late += near && w->late;
        g_swap_prev += prev;
        g_swap_prev_late += prev && w->late;
    }
    if (w->late && g_lates_kept < VPROF_LATE_KEPT) {
        g_lates[g_lates_kept].at_us = frame_end;
        g_lates[g_lates_kept].frame_us = elapsed;
        g_lates[g_lates_kept].swap = *w;
        g_lates_kept++;
    }
}

static int g_startup_done = 0;
static int g_fixdiv_mismatches = -1;
static unsigned g_fixdiv_checked = 0;

static vita2d_pgf *g_pgf = NULL;

static const char *PROFILE_FILENAME = "profile.txt";

static FILE *vprof_open_log(void) {
    char path[256];
    snprintf(path, sizeof(path), "%s%s", VITA_PATH, PROFILE_FILENAME);
    return fopen(path, "a");
}

// ---- the log ----------------------------------------------------------------
// The main thread builds its lines in memory and queues them; a thread of
// their own writes them to the card, which takes tens of milliseconds and
// used to hold the screen up once a second.

#define LOG_TEXT_BYTES 12288
#define LOG_QUEUE_BYTES 65536 // a power of two
// The file is opened for each write and closed after it: on the Vita what
// was written reaches the card only when the file is closed, and a game
// closed from LiveArea never gets to close it. A kill loses at most the
// second being built and one nap.
#define LOG_WRITER_NAP_MS 250

static char g_log_text[LOG_TEXT_BYTES]; // the lines being built
static int g_log_len;
static char g_log_queue[LOG_QUEUE_BYTES];
static SDL_atomic_t g_log_head; // where the main thread puts
static SDL_atomic_t g_log_tail; // where the writer takes
static SDL_Thread *g_log_thread;
static SDL_atomic_t g_log_stop;
static unsigned g_log_drops;   // lines' worth of text the queue had no room for
static unsigned g_log_io_us;   // the writer's longest write since it was last read

static void log_printf(const char *fmt, ...) {
    va_list args;
    int room = (int)sizeof(g_log_text) - g_log_len, n;

    if (room <= 1)
        return;
    va_start(args, fmt);
    n = vsnprintf(g_log_text + g_log_len, room, fmt, args);
    va_end(args);
    if (n > 0)
        g_log_len += n < room ? n : room - 1;
}

static void log_putc(char c) {
    if (g_log_len < (int)sizeof(g_log_text) - 1)
        g_log_text[g_log_len++] = c;
}

// A thread of the profiler's that writes to the card (the log's, the frame
// dumps') runs at the main thread's priority, on the workers' two cores.
//
// It used to run at the lowest priority (SDL's LOW, 191), on any core. The
// main thread (160, core 0) and the rasterizer's workers (161, one on each
// of cores 1 and 2) are above that, and a worker without a job watches for
// one without giving up its core. In a view under 60 fps none of the three
// ever waits, so the writer had no core for as long as the view lasted: a
// write of the log took 14 to 178 s there (TEST hallway, docs/PERFORMANCE.md,
// "The log's writer kept off the cores"), lines were dropped, and others
// that used the card waited with it.
//
// At the main thread's priority it takes a core from a worker. It stays off
// core 0, because a thread there at the same priority would hold the main
// thread up until it waits (a thread isn't interrupted by another of its own
// priority). Its work is small: most of a write is waiting for the card.
void vprof_writer_setup(void) {
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(),
                                         SCE_KERNEL_CPU_MASK_USER_1 | SCE_KERNEL_CPU_MASK_USER_2);
    sceKernelChangeThreadPriority(sceKernelGetThreadId(), g_main_prio > 0 ? g_main_prio : 160);
}

// What the log's writer is doing, for the stall watcher (below): its thread,
// the call it is in (none, or open, write, close of the file) and since when.
enum { WR_NONE, WR_OPEN, WR_WRITE, WR_CLOSE };
static SceUID g_wr_tid;
static int g_wr_phase;
static SceInt64 g_wr_since;

static void wr_phase(int phase) {
    if (phase == WR_OPEN)
        __atomic_store_n(&g_wr_since, sceKernelGetProcessTimeWide(), __ATOMIC_RELAXED);
    __atomic_store_n(&g_wr_phase, phase, __ATOMIC_RELEASE);
}

static int log_writer(void *unused) {
    (void)unused;
    vprof_writer_setup();
    __atomic_store_n(&g_wr_tid, sceKernelGetThreadId(), __ATOMIC_RELEASE);
    for (;;) {
        int stop = SDL_AtomicGet(&g_log_stop);
        int head = SDL_AtomicGet(&g_log_head), tail = SDL_AtomicGet(&g_log_tail);

        if (head != tail) {
            SceInt64 t0 = sceKernelGetProcessTimeWide();
            FILE *fp;
            unsigned took;

            wr_phase(WR_OPEN);
            fp = vprof_open_log();
            if (fp != NULL) {
                wr_phase(WR_WRITE);
                if (head > tail) {
                    fwrite(g_log_queue + tail, 1, head - tail, fp);
                } else {
                    fwrite(g_log_queue + tail, 1, LOG_QUEUE_BYTES - tail, fp);
                    fwrite(g_log_queue, 1, head, fp);
                }
                wr_phase(WR_CLOSE);
                fclose(fp);
            }
            wr_phase(WR_NONE);
            SDL_AtomicSet(&g_log_tail, head);
            took = (unsigned)(sceKernelGetProcessTimeWide() - t0);
            if (took > __atomic_load_n(&g_log_io_us, __ATOMIC_RELAXED))
                __atomic_store_n(&g_log_io_us, took, __ATOMIC_RELAXED);
        }
        if (stop)
            break;
        SDL_Delay(LOG_WRITER_NAP_MS);
    }
    return 0;
}

// The last lines, when the game ends.
static void log_finish(void) {
    SDL_AtomicSet(&g_log_stop, 1);
    SDL_WaitThread(g_log_thread, NULL);
    g_log_thread = NULL;
}

// Queues what was built, all of it or none: the game doesn't wait for room.
static void log_submit(void) {
    int head = SDL_AtomicGet(&g_log_head), tail = SDL_AtomicGet(&g_log_tail);
    int room = LOG_QUEUE_BYTES - 1 - ((head - tail) & (LOG_QUEUE_BYTES - 1));
    int first = LOG_QUEUE_BYTES - head;

    if (g_log_thread == NULL && !SDL_AtomicGet(&g_log_stop)) {
        g_log_thread = SDL_CreateThread(log_writer, "vprof_log", NULL);
        if (g_log_thread != NULL)
            atexit(log_finish);
    }
    if (g_log_thread == NULL || g_log_len > room) {
        g_log_drops++;
    } else {
        if (first > g_log_len)
            first = g_log_len;
        memcpy(g_log_queue + head, g_log_text, first);
        memcpy(g_log_queue, g_log_text + first, g_log_len - first);
        SDL_AtomicSet(&g_log_head, (head + g_log_len) & (LOG_QUEUE_BYTES - 1));
    }
    g_log_len = 0;
}

// One-off checks run before the first frame, logged once at the top of the
// session.
static void vprof_startup_checks(void) {
    g_fixdiv_mismatches = fix_div_selfcheck(VPROF_FIXDIV_CHECK_CASES, &g_fixdiv_checked);
    log_printf("fixdiv_check mismatches=%d/%u\n", g_fixdiv_mismatches, g_fixdiv_checked);
    log_printf("%s\n", vgpu_report());
    // where a function of the game's file is on this console, for the
    // addresses in the stutters' notes
    log_printf("sym vprof_frame_end=%08x\n", (unsigned)(uintptr_t)&vprof_frame_end & ~1u);
    log_submit();
}

static void vprof_window_reset(SceInt64 now, short loop_mode) {
    int i;

    vprof_apply_settings();
    for (i = 0; i < VPROF_PHASE_COUNT; i++) {
        g_call_accum[i].total_us = 0;
        g_call_accum[i].max_us = 0;
        g_call_accum[i].samples = 0;
        g_call_accum[i].calls = 0;
        g_frame_phase_total_us[i] = 0;
        g_frame_accum[i].total_us = 0;
        g_frame_accum[i].max_us = 0;
    }
    g_frame_total_us = 0;
    g_frame_max_us = 0;
    g_frame_samples = 0;
    g_swap_light = g_swap_late = g_swap_on = g_swap_on_late = g_swap_near = g_swap_near_late = 0;
    g_swap_prev = g_swap_prev_late = 0;
    __atomic_store_n(&g_audio_us, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_alog_us, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_alog_max_us, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_alog_dry, 0, __ATOMIC_RELAXED);
    rastq_stats.cmds = 0;
    rastq_stats.flushes = 0;
    rastq_stats.copied = 0;
    rastq_stats.batches = 0;
    rastq_stats.wait_us = 0;
    rastq_stats.late_us = 0;
    rastq_stats.gpu_scenes = 0;
    rastq_stats.gpu_polys = 0;
    rastq_stats.gpu_culled = 0;
    rastq_stats.gpu_cpu_calls = 0;
    rastq_stats.gpu_pieces = 0;
    for (i = 0; i < RASTQ_GPU_KINDS; i++)
        rastq_stats.gpu_kinds[i] = 0;
    for (i = 0; i < RASTQ_GPU_WHYS; i++)
        rastq_stats.gpu_whys[i] = 0;
    rastq_stats.gpu_submit_us = 0;
    rastq_stats.gpu_wait_us = 0;
    rastq_stats.gpu_overlap_us = 0;
    rastq_stats.gpu_cpu_us = 0;
    {
        // the side buffers' checks run on, like the other self-checks'
        vgpu_counters_t kept = vgpu_counters;

        memset(&vgpu_counters, 0, sizeof(vgpu_counters));
        vgpu_counters.side_pixels = kept.side_pixels;
        vgpu_counters.side_lit = kept.side_lit;
        vgpu_counters.side_mismatch = kept.side_mismatch;
        vgpu_counters.hud_checks = kept.hud_checks;
        vgpu_counters.hud_zeros = kept.hud_zeros;
    }
    // the checks' counts run on, like the other self-checks'
    hudkeep_stats.text_hits = hudkeep_stats.text_misses = 0;
    hudkeep_stats.scaled_hits = hudkeep_stats.scaled_misses = 0;
    rastq_stats.gpu_prepare_us = 0;
    rastq_stats.gpu_cut_wait_us = 0;
    rastq_stats.gpu_cut_wait_max_us = 0;
    for (i = 0; i < RASTQ_THREADS; i++)
        rastq_stats.gpu_cut[i] = 0;
    for (i = 0; i < RASTQ_SOLO_REASONS; i++)
        rastq_stats.solo[i] = 0;
    for (i = 0; i < RASTQ_THREADS; i++)
        rastq_stats.busy_us[i] = 0;
    rastq_stats.gpu_lists_shared = 0;
    rastq_stats.gpu_lists_solo = 0;
    rastq_stats.gpu_solo_calls = 0;
    rastq_stats.gpu_lists_rested = 0;
    if (!g_workers_read) {
        for (i = 0; i < VPROF_WORKERS; i++)
            rastq_threads_times(i + 1, &g_workers_at_window[i]);
    }
    g_workers_read = 0;
    for (i = 0; i < VPROF_SLOW_STEPS; i++)
        g_slow[i] = 0;
    g_skipped = 0;
    g_skipped_max_us = 0;
    g_views = 0;
    g_window_start_us = now;
    g_window_loop_mode = loop_mode;
    g_window_open = 1;
}

static double us_to_ms(SceInt64 us) {
    return (double)us / 1000.0;
}

// ms/frame average for a phase, across however many frames are in the
// window so far (shares the same denominator as frame_avg/fps).
static double frame_avg_ms(vprof_phase_t phase, int frames) {
    return us_to_ms(g_frame_accum[phase].total_us) / (frames ? frames : 1);
}

static double frame_max_ms(vprof_phase_t phase) {
    return us_to_ms(g_frame_accum[phase].max_us);
}

// Music synthesis so far in this window, as a percentage of one core.
static double music_pct(SceInt64 now) {
    SceInt64 elapsed = now - g_window_start_us;
    return elapsed > 0 ? 100.0 * __atomic_load_n(&g_audio_us, __ATOMIC_RELAXED) / elapsed : 0.0;
}

void vprof_alog_add(unsigned micros) {
    __atomic_fetch_add(&g_alog_us, micros, __ATOMIC_RELAXED);
    // only the audio thread raises it
    if (micros > __atomic_load_n(&g_alog_max_us, __ATOMIC_RELAXED))
        __atomic_store_n(&g_alog_max_us, micros, __ATOMIC_RELAXED);
}

void vprof_alog_dry(void) { __atomic_fetch_add(&g_alog_dry, 1, __ATOMIC_RELAXED); }

// When each thread that reads ahead at start-up began and was through, on the
// process clock (0: not yet), and when the first frame began, before the
// start-up checks: readers= and firstframe= in the second's line.
static SceInt64 g_reader_at[VPROF_READER_COUNT][2];
static SceInt64 g_first_frame_us;

void vprof_reader(int which, int end) {
    if (which >= 0 && which < VPROF_READER_COUNT)
        __atomic_store_n(&g_reader_at[which][end != 0], sceKernelGetProcessTimeWide(), __ATOMIC_RELAXED);
}

static double reader_s(int which, int end) {
    return __atomic_load_n(&g_reader_at[which][end], __ATOMIC_RELAXED) / 1e6;
}

// The game's own log, since the second's line: lines written, their time,
// and the longest with where it was written from
static unsigned g_applog_lines, g_applog_us, g_applog_max_us;
static const void *g_applog_max_from;
static SceUID g_main_thread;

void vprof_applog_add(unsigned micros, const void *caller) {
    __atomic_fetch_add(&g_applog_lines, 1, __ATOMIC_RELAXED);
    __atomic_fetch_add(&g_applog_us, micros, __ATOMIC_RELAXED);
    // (two threads at once may leave the lesser of two here: no matter)
    if (micros > __atomic_load_n(&g_applog_max_us, __ATOMIC_RELAXED)) {
        __atomic_store_n(&g_applog_max_us, micros, __ATOMIC_RELAXED);
        __atomic_store_n(&g_applog_max_from, caller, __ATOMIC_RELAXED);
    }
    // the frame's notes are the main thread's
    if (g_main_thread != 0 && sceKernelGetThreadId() == g_main_thread)
        vprof_note("log", caller, 0, 0, micros);
}

void vprof_audio_begin(void) {
    __atomic_store_n(&g_mcb_running, (uint32_t)sceKernelGetProcessTimeWide() | 1u, __ATOMIC_RELAXED);
    if (g_audio_prio < 0) {
        SceKernelThreadInfo info;

        info.size = sizeof(info);
        __atomic_store_n(&g_audio_tid, sceKernelGetThreadId(), __ATOMIC_RELAXED);
        if (sceKernelGetThreadInfo(sceKernelGetThreadId(), &info) >= 0) {
            g_audio_mask = info.currentCpuAffinityMask;
            g_audio_prio = info.currentPriority;
        }
    }
}

void vprof_audio_add(unsigned micros, int cpu) {
    unsigned n = g_mcb_count;

    __atomic_fetch_add(&g_audio_us, micros, __ATOMIC_RELAXED);
    __atomic_store_n(&g_audio_cpu, cpu, __ATOMIC_RELAXED);
    g_mcb[n % MCB_KEPT].start = (uint32_t)sceKernelGetProcessTimeWide() - micros;
    g_mcb[n % MCB_KEPT].length = micros;
    g_mcb[n % MCB_KEPT].cpu = cpu;
    __atomic_store_n(&g_mcb_count, n + 1, __ATOMIC_RELEASE);
    __atomic_store_n(&g_mcb_running, 0, __ATOMIC_RELAXED);
    if (micros > __atomic_load_n(&g_mcb_max_us, __ATOMIC_RELAXED))
        __atomic_store_n(&g_mcb_max_us, micros, __ATOMIC_RELAXED);
    if (cpu == g_main_cpu)
        __atomic_fetch_add(&g_mcb_on_main, 1, __ATOMIC_RELAXED);
}

// The workers' share of the window that ends now.
static void vprof_workers_share(SceInt64 now) {
    double elapsed = (double)(now - g_window_start_us);
    int i;

    for (i = 0; i < VPROF_WORKERS; i++) {
        vprof_worker_share_t *share = &g_worker_share[i];
        const rastq_worker_times *from = &g_workers_at_window[i]; // until the end of this turn
        rastq_worker_times t;
        int slept;

        rastq_threads_times(i + 1, &t);
        // The counts wrap round, hence unsigned differences. A sleep under
        // way is read with a later clock than the window's, so that it can
        // come out a hair too long, and the next one a hair negative.
        slept = (int)(t.sleep_us - from->sleep_us);
        if (slept < 0)
            slept = 0;
        share->job = elapsed > 0 ? 100.0 * (unsigned)(t.job_us - from->job_us) / elapsed : 0.0;
        share->sleep = elapsed > 0 ? 100.0 * slept / elapsed : 0.0;
        if (share->sleep > 100.0)
            share->sleep = 100.0;
        share->spin = 100.0 - share->job - share->sleep;
        if (share->spin < 0.0)
            share->spin = 0.0;
        share->jobs = t.jobs - from->jobs;
        share->sleeps = t.sleeps - from->sleeps;
        g_workers_at_window[i] = t;
    }
    g_workers_read = 1;
}

// Where the player is, as level:x,y,z@heading. x and y are in map squares,
// the square's number then how far across it; z is the height and the
// heading a turn in degrees, both as the game counts them. A "c" after the
// level: cyberspace. "-" outside the game.
static void vprof_place(char *to, size_t size) {
    extern short _current_loop;

    if (_current_loop > FULLSCREEN_LOOP || global_fullmap == NULL || PLAYER_OBJ == OBJ_NULL)
        snprintf(to, size, "-");
    else {
        const ObjLoc *loc = &objs[PLAYER_OBJ].loc;
        snprintf(to, size, "%d%s:%.2f,%.2f,%d@%d", (int)player_struct.level, global_fullmap->cyber ? "c" : "",
                 loc->x / 256.0, loc->y / 256.0, (int)loc->z, (int)loc->h * 360 / 256);
    }
}

// Where most of a stutter went: a load when one took over half of it,
// otherwise the largest of the frame's five parts or of what they leave.
static const char *vprof_spike_cause(const vprof_spike_t *s, SceInt64 *us) {
    static const vprof_phase_t parts[] = {VPROF_INPUT, VPROF_SIM, VPROF_RENDER3D, VPROF_UI2D, VPROF_PRESENT};
    static const char *const names[] = {"input", "sim", "render3d", "ui2d", "present"};
    const char *name = "other";
    SceInt64 other = s->frame_us;
    unsigned i;

    if (2 * s->phase_us[VPROF_SNDLOAD] > s->frame_us) {
        *us = s->phase_us[VPROF_SNDLOAD];
        return "sndload";
    }
    if (2 * s->phase_us[VPROF_ALOGLOAD] > s->frame_us) {
        *us = s->phase_us[VPROF_ALOGLOAD];
        return "alogload";
    }
    if (2 * s->phase_us[VPROF_RESLOAD] > s->frame_us) {
        *us = s->phase_us[VPROF_RESLOAD];
        return "resload";
    }
    for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
        other -= s->phase_us[parts[i]];
    *us = other;
    for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++) {
        if (s->phase_us[parts[i]] > *us) {
            *us = s->phase_us[parts[i]];
            name = names[i];
        }
    }
    return name;
}

// The frame that just ended was a stutter: keeps it for the log if it is
// among the worst since the last write.
static void vprof_spike_add(SceInt64 now, SceInt64 elapsed) {
    vprof_spike_t *s;
    int i, least = 0;

    if (g_spikes_kept == VPROF_SPIKES_KEPT) {
        for (i = 1; i < VPROF_SPIKES_KEPT; i++)
            if (g_spikes[i].frame_us < g_spikes[least].frame_us)
                least = i;
        if (g_spikes[least].frame_us < elapsed) {
            memmove(&g_spikes[least], &g_spikes[least + 1],
                    (VPROF_SPIKES_KEPT - 1 - least) * sizeof(g_spikes[0]));
            g_spikes_kept--;
        }
    }
    s = g_spikes_kept < VPROF_SPIKES_KEPT ? &g_spikes[g_spikes_kept++] : &g_last_spike;
    s->at_us = now;
    s->frame_us = elapsed;
    s->mode = g_window_loop_mode;
    s->swap = g_swap;
    for (i = 0; i < VPROF_PHASE_COUNT; i++)
        s->phase_us[i] = g_frame_phase_total_us[i];
    s->gpu_wait_us = rastq_stats.gpu_wait_us - g_rastq_at_frame_begin.gpu_wait_us;
    s->gpu_cpu_us = rastq_stats.gpu_cpu_us - g_rastq_at_frame_begin.gpu_cpu_us;
    s->gpu_cut_wait_us = rastq_stats.gpu_cut_wait_us - g_rastq_at_frame_begin.gpu_cut_wait_us;
    s->gpu_cpu_calls = rastq_stats.gpu_cpu_calls - g_rastq_at_frame_begin.gpu_cpu_calls;
    s->gpu_submit_us = rastq_stats.gpu_submit_us - g_rastq_at_frame_begin.gpu_submit_us;
    s->upload_us = vgpu_counters.upload_us - g_vgpu_at_frame_begin.upload_us;
    s->texture_bytes = vgpu_counters.texture_bytes - g_vgpu_at_frame_begin.texture_bytes;
    s->swap_wait_us = vgpu_counters.swap_wait_us - g_vgpu_at_frame_begin.swap_wait_us;
    s->cmds = rastq_stats.cmds - g_rastq_at_frame_begin.cmds;
    s->views = rastq_stats.views - g_rastq_at_frame_begin.views;
    vprof_place(s->place, sizeof(s->place));
    memcpy(s->notes, g_frame_notes, sizeof(s->notes));
    s->note_count = g_frame_note_count;
    g_last_spike = *s;
    g_spikes_total++;
}

// The frame's longest pieces: time:name, then @ the address and # the two
// numbers where there are any.
// A frame's hand-over: the refreshes it spanned, how long after a refresh the
// hand-over was asked for, how late the refresh's thread woke for the next,
// and the music's stretches about that one, each as start+length@core in ms
// from it.
static void vprof_swap_write(const vprof_swap_t *w) {
    int i;

    if (w->vbl < 0) {
        log_printf(" vbl=- swapat=- vbllag=- mcb=-");
        return;
    }
    log_printf(" vbl=%d swapat=%.2f", w->vbl, w->swapat_us < 0 ? -1.0 : us_to_ms(w->swapat_us));
    if (!w->known) {
        log_printf(" vbllag=- mcb=?");
        return;
    }
    if (w->lag_us < 0)
        log_printf(" vbllag=- mcb=%s", w->mcb_n ? "" : "-");
    else
        log_printf(" vbllag=%.2f mcb=%s", us_to_ms(w->lag_us), w->mcb_n ? "" : "-");
    for (i = 0; i < w->mcb_n; i++) {
        if (w->mcb[i].length_us < 0)
            log_printf("%s%.2f+going", i ? "," : "", us_to_ms(w->mcb[i].rel_us));
        else
            log_printf("%s%.2f+%.2f@%d", i ? "," : "", us_to_ms(w->mcb[i].rel_us), us_to_ms(w->mcb[i].length_us),
                       w->mcb[i].cpu);
    }
}

// The frames of this window shown a refresh late for all their short work.
static void vprof_lates_write(void) {
    int i;

    for (i = 0; i < g_lates_kept; i++) {
        const vprof_swap_t *w = &g_lates[i].swap;

        log_printf("late t=%.2f frame=%.2f work=%.2f swapwait=%.2f", (double)g_lates[i].at_us / 1000000.0,
                   us_to_ms(g_lates[i].frame_us), us_to_ms(w->work_us), us_to_ms(w->wait_us));
        vprof_swap_write(w);
        log_printf("\n");
    }
    g_lates_kept = 0;
}

static void vprof_notes_write(const vprof_spike_t *s) {
    int i;

    log_printf(" | notes=");
    if (s->note_count == 0)
        log_putc('-');
    for (i = 0; i < s->note_count; i++) {
        const vprof_note_t *n = &s->notes[i];
        const char *c;
        int len = 0;

        log_printf("%s%.2f:", i ? ";" : "", us_to_ms(n->us));
        // a statement's text, without what would cut the field short
        for (c = n->what; *c != '\0' && len < 40; c++) {
            if (*c != ' ' && *c != '|' && *c != ';') {
                log_putc(*c);
                len++;
            }
        }
        if (n->who != NULL)
            log_printf("@%08x", (unsigned)(uintptr_t)n->who & ~1u);
        if (n->a != 0 || n->b != 0)
            log_printf("#%x/%d", (unsigned)n->a, n->b);
    }
    log_putc('\n');
}

static void vprof_spikes_write(void) {
    int i;

    for (i = 0; i < g_spikes_kept; i++) {
        const vprof_spike_t *s = &g_spikes[i];
        SceInt64 other = s->frame_us - s->phase_us[VPROF_INPUT] - s->phase_us[VPROF_SIM] -
                         s->phase_us[VPROF_RENDER3D] - s->phase_us[VPROF_UI2D] - s->phase_us[VPROF_PRESENT];

        log_printf(
                "spike t=%.2f mode=%d frame=%.2f input=%.2f sim=%.2f render3d=%.2f ui2d=%.2f present=%.2f "
                "other=%.2f | traverse=%.2f sendview=%.2f raster=%.2f record=%.2f helpscan=%.2f hud=%.2f "
                "viewout=%.2f sndload=%.2f resload=%.2f alogload=%.2f outlined=%.2f reswrite=%.2f respack=%.2f reslzw=%.2f resio=%.2f | "
                "gpuwait=%.2f gpusubmit=%.2f "
                "gpuupload=%.2f gputex=%.1fKB swapwait=%.2f cmds=%u views=%u at=%s",
                (double)s->at_us / 1000000.0, s->mode, us_to_ms(s->frame_us),
                us_to_ms(s->phase_us[VPROF_INPUT]), us_to_ms(s->phase_us[VPROF_SIM]),
                us_to_ms(s->phase_us[VPROF_RENDER3D]), us_to_ms(s->phase_us[VPROF_UI2D]),
                us_to_ms(s->phase_us[VPROF_PRESENT]), us_to_ms(other),
                us_to_ms(s->phase_us[VPROF_TRAVERSE]), us_to_ms(s->phase_us[VPROF_SENDVIEW]),
                us_to_ms(s->phase_us[VPROF_RASTER]), us_to_ms(s->phase_us[VPROF_RECORD]),
                us_to_ms(s->phase_us[VPROF_HELPSCAN]), us_to_ms(s->phase_us[VPROF_HUD]),
                us_to_ms(s->phase_us[VPROF_VIEWOUT]), us_to_ms(s->phase_us[VPROF_SNDLOAD]),
                us_to_ms(s->phase_us[VPROF_RESLOAD]), us_to_ms(s->phase_us[VPROF_ALOGLOAD]),
                us_to_ms(s->phase_us[VPROF_OUTLINED]), us_to_ms(s->phase_us[VPROF_RESWRITE]),
                us_to_ms(s->phase_us[VPROF_RESPACK]), us_to_ms(s->phase_us[VPROF_RESLZW]),
                us_to_ms(s->phase_us[VPROF_RESIO]),
                us_to_ms((SceInt64)s->gpu_wait_us), us_to_ms((SceInt64)s->gpu_submit_us),
                us_to_ms((SceInt64)s->upload_us), (double)s->texture_bytes / 1024.0,
                us_to_ms((SceInt64)s->swap_wait_us), s->cmds, s->views, s->place);
        log_printf(" gpucpu=%u/%.2f cutwait=%.2f", s->gpu_cpu_calls, us_to_ms((SceInt64)s->gpu_cpu_us),
                   us_to_ms((SceInt64)s->gpu_cut_wait_us));
        vprof_swap_write(&s->swap);
        {
            // the music's stretches during the frame: start+length@core, from the frame's start
            const vprof_swap_t *w = &s->swap;
            int k;

            log_printf(" mcbf=%s", w->frame_mcb_n ? "" : "-");
            for (k = 0; k < w->frame_mcb_n; k++)
                log_printf("%s%.2f+%.2f@%d", k ? "," : "", us_to_ms(w->frame_mcb[k].rel_us),
                           us_to_ms(w->frame_mcb[k].length_us), w->frame_mcb[k].cpu);
        }
        vprof_notes_write(s);
    }
    g_spikes_kept = 0;
}

// ---- the stall watcher -------------------------------------------------------
// A thread of its own looks every 100 ms at the log's writer and the main
// thread. When the writer has been in one call to the card for over a second,
// or the main thread hasn't begun or ended a frame for as long, it samples,
// until both are through: what state the game's busy threads are in (the
// writer, the main thread, the two workers, the audio thread), and the core
// each runs on. The main thread logs a stall line for each at the next
// second's line. Neither of the two can say it while it is held, and in S7c's
// freeze at quitting both were held (docs/PERFORMANCE.md, "The freeze at
// quitting").
//
// Only sceKernelGetThreadInfo: sceKernelGetThreadRunStatus, which says what
// runs on each core, crashed the game's thread that called it.

#define STALL_MIN_US 1000000
#define STALL_NAP_US 100000
#define STALL_KEPT 8
#define STALL_CORES 4 // core 3 is the system's

enum { ST_RUN, ST_READY, ST_WAIT, ST_OTHER, ST_COUNT };
enum { WT_WR, WT_MAIN, WT_W1, WT_W2, WT_AUDIO, WT_COUNT };
static const char *const ST_NAMES[ST_COUNT] = {"run", "ready", "wait", "other"};
static const char *const WT_NAMES[WT_COUNT] = {"wr", "main", "w1", "w2", "audio"};

typedef struct {
    unsigned st[ST_COUNT];
    unsigned on[STALL_CORES + 1]; // running, by core (the last: a core not 0 to 3)
    unsigned wait_type;           // the last seen while waiting
    SceUID wait_id;
    int cpu; // the core it last ran on
} stall_thread_t;

typedef struct {
    SceInt64 began_us;       // when the first of the two held began
    SceInt64 wr_us, main_us; // the longest each was held, as seen
    unsigned phases;         // the writer's calls seen held: 1 << WR_...
    unsigned samples;
    stall_thread_t t[WT_COUNT];
} stall_t;

static stall_t g_stalls[STALL_KEPT];
static unsigned g_stall_head;   // the watcher publishes one finished here
static unsigned g_stall_tail;   // the main thread takes from here
static unsigned g_stall_lost;   // not kept: no room
static SceInt64 g_main_beat_us; // when the main thread last began or ended a frame
static SDL_Thread *g_watch_thread;

static void stall_thread_sample(stall_thread_t *t, SceUID tid) {
    SceKernelThreadInfo info;
    int s = ST_OTHER;

    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (tid <= 0 || sceKernelGetThreadInfo(tid, &info) < 0) {
        t->st[ST_OTHER]++;
        return;
    }
    if (info.status & SCE_THREAD_RUNNING) {
        s = ST_RUN;
        t->on[info.currentCpuId >= 0 && info.currentCpuId < STALL_CORES ? info.currentCpuId : STALL_CORES]++;
    } else if (info.status & SCE_THREAD_READY) {
        s = ST_READY;
    } else if (info.status & SCE_THREAD_WAITING) {
        s = ST_WAIT;
        t->wait_type = info.waitType;
        t->wait_id = info.waitId;
    }
    t->st[s]++;
    t->cpu = info.lastExecutedCpuId;
}

static void stall_sample(stall_t *s) {
    SceUID tid[WT_COUNT];
    rastq_worker_times w;
    int i;

    tid[WT_WR] = __atomic_load_n(&g_wr_tid, __ATOMIC_ACQUIRE);
    tid[WT_MAIN] = g_main_thread;
    rastq_threads_times(1, &w);
    tid[WT_W1] = w.thread;
    rastq_threads_times(2, &w);
    tid[WT_W2] = w.thread;
    tid[WT_AUDIO] = __atomic_load_n(&g_audio_tid, __ATOMIC_RELAXED);
    s->samples++;
    for (i = 0; i < WT_COUNT; i++)
        stall_thread_sample(&s->t[i], tid[i]);
}

static int watch_thread(void *unused) {
    SceUID self = sceKernelGetThreadId();
    stall_t *s = NULL;

    (void)unused;
    // above the game's own threads, as the refresh's thread: it does next to
    // nothing, and it has to look while they are held
    sceKernelChangeThreadCpuAffinityMask(self, SCE_KERNEL_CPU_MASK_USER_ALL);
    sceKernelChangeThreadPriority(self, 64);
    for (;;) {
        SceInt64 now, wr = 0, main = 0, beat;
        int phase;

        sceKernelDelayThread(STALL_NAP_US);
        now = sceKernelGetProcessTimeWide();
        phase = __atomic_load_n(&g_wr_phase, __ATOMIC_ACQUIRE);
        if (phase != WR_NONE)
            wr = now - __atomic_load_n(&g_wr_since, __ATOMIC_RELAXED);
        beat = __atomic_load_n(&g_main_beat_us, __ATOMIC_RELAXED);
        if (beat != 0)
            main = now - beat;
        if (wr < STALL_MIN_US && main < STALL_MIN_US) {
            if (s != NULL) {
                __atomic_store_n(&g_stall_head, g_stall_head + 1, __ATOMIC_RELEASE);
                s = NULL;
            }
            continue;
        }
        if (s == NULL) {
            if (g_stall_head - __atomic_load_n(&g_stall_tail, __ATOMIC_ACQUIRE) >= STALL_KEPT) {
                // looked at again in 100 ms: a stall that lasts is kept once there's room
                __atomic_fetch_add(&g_stall_lost, 1, __ATOMIC_RELAXED);
                continue;
            }
            s = &g_stalls[g_stall_head % STALL_KEPT];
            memset(s, 0, sizeof(*s));
            s->began_us = now - (wr > main ? wr : main);
        }
        if (wr >= STALL_MIN_US)
            s->phases |= 1u << phase;
        if (wr > s->wr_us)
            s->wr_us = wr;
        if (main > s->main_us)
            s->main_us = main;
        stall_sample(s);
    }
    return 0;
}

static void vprof_main_beat(void) {
    __atomic_store_n(&g_main_beat_us, sceKernelGetProcessTimeWide(), __ATOMIC_RELAXED);
}

static void stall_thread_write(const char *key, const stall_thread_t *t) {
    int k;

    log_printf(" %s=", key);
    for (k = 0; k < ST_COUNT; k++)
        log_printf("%s%s:%u", k ? "," : "", ST_NAMES[k], t->st[k]);
    log_printf(" %son=%u/%u/%u/%u", key, t->on[0], t->on[1], t->on[2], t->on[3]);
    if (t->on[STALL_CORES])
        log_printf("/?%u", t->on[STALL_CORES]);
    log_printf(" %swt=%x/%x %scpu=%d", key, t->wait_type, (unsigned)t->wait_id, key, t->cpu);
}

static void vprof_stalls_write(void) {
    unsigned head = __atomic_load_n(&g_stall_head, __ATOMIC_ACQUIRE);
    unsigned lost = __atomic_exchange_n(&g_stall_lost, 0, __ATOMIC_RELAXED);

    while (g_stall_tail != head) {
        const stall_t *s = &g_stalls[g_stall_tail % STALL_KEPT];
        int i, k;

        log_printf("stall t=%.2f wrms=%.0f mainms=%.0f phase=", (double)s->began_us / 1e6, us_to_ms(s->wr_us),
                   us_to_ms(s->main_us));
        if (s->phases == 0)
            log_printf("-");
        for (k = WR_OPEN, i = 0; k <= WR_CLOSE; k++)
            if (s->phases & (1u << k))
                log_printf("%s%s", i++ ? "," : "", k == WR_OPEN ? "open" : k == WR_WRITE ? "write" : "close");
        log_printf(" n=%u", s->samples);
        for (i = 0; i < WT_COUNT; i++)
            stall_thread_write(WT_NAMES[i], &s->t[i]);
        if (lost)
            log_printf(" lost=%u", lost);
        lost = 0;
        log_putc('\n');
        __atomic_store_n(&g_stall_tail, g_stall_tail + 1, __ATOMIC_RELEASE);
    }
    if (lost)
        log_printf("stall lost=%u\n", lost);
}

static void vprof_window_flush(SceInt64 now) {
    double fps;
    double frame_avg, frame_max;
    double raster_calls_per_frame, raster_call_avg_ms;
    SceInt64 write_t0;
    int snd_ready, snd_total, snd_decode_ms, snd_bytes;
    int img_ready, img_wanted, img_bytes, img_ms;
    char place[40];

    if (!g_window_open || g_frame_samples == 0) {
        return;
    }

    frame_avg = us_to_ms(g_frame_total_us) / g_frame_samples;
    frame_max = us_to_ms(g_frame_max_us);
    fps = frame_avg > 0.0 ? 1000.0 / frame_avg : 0.0;

    raster_calls_per_frame = (double)g_call_accum[VPROF_RASTER].calls / g_frame_samples;
    raster_call_avg_ms = us_to_ms(g_call_accum[VPROF_RASTER].total_us) /
                          (g_call_accum[VPROF_RASTER].samples ? g_call_accum[VPROF_RASTER].samples : 1);

    vprof_workers_share(now);
    g_lists_shared = (double)rastq_stats.gpu_lists_shared / g_frame_samples;
    g_lists_solo = (double)rastq_stats.gpu_lists_solo / g_frame_samples;
    g_lists_solo_calls = (double)rastq_stats.gpu_solo_calls / g_frame_samples;
    g_shown.fps = fps;
    g_shown.frame_avg = frame_avg;
    g_shown.frame_max = frame_max;
    g_shown.music = music_pct(now);
    g_shown.input = frame_avg_ms(VPROF_INPUT, g_frame_samples);
    g_shown.sim = frame_avg_ms(VPROF_SIM, g_frame_samples);
    g_shown.render3d = frame_avg_ms(VPROF_RENDER3D, g_frame_samples);
    g_shown.ui2d = frame_avg_ms(VPROF_UI2D, g_frame_samples);
    g_shown.present = frame_avg_ms(VPROF_PRESENT, g_frame_samples);
    g_shown.traverse = frame_avg_ms(VPROF_TRAVERSE, g_frame_samples);
    g_shown.raster = frame_avg_ms(VPROF_RASTER, g_frame_samples);
    g_shown.record = frame_avg_ms(VPROF_RECORD, g_frame_samples);
    g_shown.cmds = (double)rastq_stats.cmds / g_frame_samples;
    g_shown.batches = (double)rastq_stats.batches / g_frame_samples;
    g_shown.wait = us_to_ms(rastq_stats.wait_us) / g_frame_samples;
    g_shown.gpuwait = us_to_ms(rastq_stats.gpu_wait_us) / g_frame_samples;
    g_shown.gpucpu = (double)rastq_stats.gpu_cpu_calls / g_frame_samples;
    g_prev_frame_avg_us = g_frame_total_us / g_frame_samples;
    snd_preload_stats(&snd_ready, &snd_total, &snd_decode_ms, &snd_bytes);
    resimage_stats(&img_ready, &img_wanted, &img_bytes, &img_ms);
    vprof_place(place, sizeof(place));

    write_t0 = sceKernelGetProcessTimeWide();
    {
        log_printf(
                "t=%lld mode=%d var=%d checks=%d fps=%.1f frame_avg=%.2f frame_max=%.2f "
                "input=%.2f/%.2f sim=%.2f/%.2f render3d=%.2f/%.2f "
                "ui2d=%.2f/%.2f present=%.2f/%.2f | "
                "traverse=%.2f/%.2f sendview=%.2f/%.2f raster=%.2f/%.2f "
                "calls_per_frame=%.1f raster_call_avg=%.3f | music=%.1f%% acpu=%d mcpu=%d | "
                "record=%.2f/%.2f cmds=%.1f copied=%.1fKB flushes=%.2f check=%u/%u | "
                "views=%.2f batches=%.1f solo=%.1f/%.1f wait=%.2f busy=%.2f/%.2f/%.2f late=%u "
                "split=%d/%d/%d wcpu=%d/%d/%d leaks=%u | helpscan=%.2f/%.2f | "
                "gpuscenes=%.2f gpupolys=%.1f gpusubmit=%.2f gpuwait=%.2f gpufallbacks=%u gpudiff=%llu/%llu "
                "gpuculled=%.1f gpucpu=%.1f/%.2f gputex=%.1fKB swapwait=%.2f | "
                "gpukinds=flat:%.1f,plain:%.1f,clut:%.1f,lit:%.1f,shaded:%.1f,line:%.1f,point:%.1f,tluc:%.1f,tlucbm:%.1f gpupieces=%.1f "
                "gpuwhy=tlucbm:%.1f,spoly:%.1f,tlucpoly:%.1f,poly:%.1f,fill:%.1f,verts:%.1f,light:%.1f,clip:%.1f,"
                "size:%.1f,other:%.1f | "
                "gpuprepare=%.2f gpuupload=%.2f gpudraw=%.2f gpudraws=%.1f | "
                "helprend=%.2f/%.2f stars=%.2f/%.2f hud=%.2f/%.2f viewout=%.2f/%.2f | "
                "sndload=%.2f/%.2f resload=%.2f/%.2f | "
                "gpuoverlap=%.2f hudparts=hand:%.2f,label:%.2f,text:%.2f,buttons:%.2f,mfd:%.2f,inv:%.2f,"
                "vitals:%.2f,icons:%.2f | "
                "hudkept=text:%.1f/%.2f,scaled:%.1f/%.2f hudcheck=%u/%u | gpucut=%.1f/%.1f/%.1f | "
                "wjob=%.1f/%.1f%% wspin=%.1f/%.1f%% wsleep=%.1f/%.1f%% wjobs=%.2f/%.2f wsleeps=%u/%u | "
                "cutlists=shared:%.2f,solo:%.2f,solocalls:%.1f,rested:%.2f | "
                "slow=20:%d,34:%d,50:%d,100:%d skipped=%d/%.2f logwrite=%.2f | "
                "sndready=%d/%d snddecode=%d sndmem=%.1fMB alogload=%.2f/%.2f alogcpu=%.1f%% alogcbmax=%.2f "
                "alogdry=%u | batt=%d battmv=%d batttemp=%.2f charging=%d | logio=%.2f logdrop=%u | "
                "outlined=%.2f/%.2f resimg=%d/%d resimgmb=%.1f resimgms=%d "
                "readers=img:%.2f-%.2f,snd:%.2f-%.2f,xmi:%.2f-%.2f firstframe=%.2f resmax=%s#%x:%.2f "
                "applog=%u:%.2f applogmax=%08x:%.2f | at=%s | amap=%.2f/%.2f amaps=%d amapmax=%.2f | "
                "lateswap=%d light=%d onmcb=%d/%d nearmcb=%d/%d prevmcb=%d/%d mcb0=%u mcbmax=%.2f vbllag=%.2f aprio=%d amask=%x mprio=%d "
                "mmask=%x cutwait=%.2f/%.2f | side=%.2f/%.2f sidecheck=%llu/%llu/%llu cmpms=%.2f dumpms=%.0f shown=%.2f lut=%.2f/%.3f/%.1f shownover=%.2f hudover=%.2f hudzero=%llu/%llu\n",
                (long long)(now / 1000000),
                g_window_loop_mode,
                vprof_variant,
                vprof_checks,
                fps,
                frame_avg,
                frame_max,
                frame_avg_ms(VPROF_INPUT, g_frame_samples), frame_max_ms(VPROF_INPUT),
                frame_avg_ms(VPROF_SIM, g_frame_samples), frame_max_ms(VPROF_SIM),
                frame_avg_ms(VPROF_RENDER3D, g_frame_samples), frame_max_ms(VPROF_RENDER3D),
                frame_avg_ms(VPROF_UI2D, g_frame_samples), frame_max_ms(VPROF_UI2D),
                frame_avg_ms(VPROF_PRESENT, g_frame_samples), frame_max_ms(VPROF_PRESENT),
                frame_avg_ms(VPROF_TRAVERSE, g_frame_samples), frame_max_ms(VPROF_TRAVERSE),
                frame_avg_ms(VPROF_SENDVIEW, g_frame_samples), frame_max_ms(VPROF_SENDVIEW),
                frame_avg_ms(VPROF_RASTER, g_frame_samples), frame_max_ms(VPROF_RASTER),
                raster_calls_per_frame,
                raster_call_avg_ms,
                music_pct(now),
                __atomic_load_n(&g_audio_cpu, __ATOMIC_RELAXED),
                g_main_cpu,
                frame_avg_ms(VPROF_RECORD, g_frame_samples), frame_max_ms(VPROF_RECORD),
                (double)rastq_stats.cmds / g_frame_samples,
                (double)rastq_stats.copied / 1024.0 / g_frame_samples,
                (double)rastq_stats.flushes / g_frame_samples,
                rastq_stats.check_bad_rows,
                rastq_stats.check_runs,
                (double)g_views / g_frame_samples,
                (double)rastq_stats.batches / g_frame_samples,
                (double)rastq_stats.solo[RASTQ_SOLO_MAPPER] / g_frame_samples,
                (double)rastq_stats.solo[RASTQ_SOLO_DIRECT] / g_frame_samples,
                us_to_ms(rastq_stats.wait_us) / g_frame_samples,
                us_to_ms(rastq_stats.busy_us[0]) / g_frame_samples,
                us_to_ms(rastq_stats.busy_us[1]) / g_frame_samples,
                us_to_ms(rastq_stats.busy_us[2]) / g_frame_samples,
                rastq_stats.late_us,
                rastq_stats.rows[1], rastq_stats.rows[2], rastq_stats.rows[3],
                rastq_stats.cpu[0], rastq_stats.cpu[1], rastq_stats.cpu[2],
                rastq_stats.check_leak_rows,
                frame_avg_ms(VPROF_HELPSCAN, g_frame_samples), frame_max_ms(VPROF_HELPSCAN),
                (double)rastq_stats.gpu_scenes / g_frame_samples,
                (double)rastq_stats.gpu_polys / g_frame_samples,
                us_to_ms(rastq_stats.gpu_submit_us) / g_frame_samples,
                us_to_ms(rastq_stats.gpu_wait_us) / g_frame_samples,
                rastq_stats.gpu_fallbacks,
                rastq_stats.gpu_check_diff,
                rastq_stats.gpu_check_pixels,
                (double)rastq_stats.gpu_culled / g_frame_samples,
                (double)rastq_stats.gpu_cpu_calls / g_frame_samples,
                us_to_ms(rastq_stats.gpu_cpu_us) / g_frame_samples,
                (double)vgpu_counters.texture_bytes / 1024.0 / g_frame_samples,
                us_to_ms(vgpu_counters.swap_wait_us) / g_frame_samples,
                (double)rastq_stats.gpu_kinds[RASTQ_GPU_KIND_FLAT] / g_frame_samples,
                (double)rastq_stats.gpu_kinds[RASTQ_GPU_KIND_PLAIN] / g_frame_samples,
                (double)rastq_stats.gpu_kinds[RASTQ_GPU_KIND_CLUT] / g_frame_samples,
                (double)rastq_stats.gpu_kinds[RASTQ_GPU_KIND_LIT] / g_frame_samples,
                (double)rastq_stats.gpu_kinds[RASTQ_GPU_KIND_SHADED] / g_frame_samples,
                (double)rastq_stats.gpu_kinds[RASTQ_GPU_KIND_LINE] / g_frame_samples,
                (double)rastq_stats.gpu_kinds[RASTQ_GPU_KIND_POINT] / g_frame_samples,
                (double)rastq_stats.gpu_kinds[RASTQ_GPU_KIND_TLUC] / g_frame_samples,
                (double)rastq_stats.gpu_kinds[RASTQ_GPU_KIND_TLUCBM] / g_frame_samples,
                (double)rastq_stats.gpu_pieces / g_frame_samples,
                (double)rastq_stats.gpu_whys[RASTQ_GPU_WHY_TLUC_BITMAP] / g_frame_samples,
                (double)rastq_stats.gpu_whys[RASTQ_GPU_WHY_SHADED_POLY] / g_frame_samples,
                (double)rastq_stats.gpu_whys[RASTQ_GPU_WHY_TLUC_POLY] / g_frame_samples,
                (double)rastq_stats.gpu_whys[RASTQ_GPU_WHY_OTHER_POLY] / g_frame_samples,
                (double)rastq_stats.gpu_whys[RASTQ_GPU_WHY_FILL] / g_frame_samples,
                (double)rastq_stats.gpu_whys[RASTQ_GPU_WHY_VERTS] / g_frame_samples,
                (double)rastq_stats.gpu_whys[RASTQ_GPU_WHY_LIGHT] / g_frame_samples,
                (double)rastq_stats.gpu_whys[RASTQ_GPU_WHY_CLIP] / g_frame_samples,
                (double)rastq_stats.gpu_whys[RASTQ_GPU_WHY_SIZE] / g_frame_samples,
                (double)rastq_stats.gpu_whys[RASTQ_GPU_WHY_OTHER] / g_frame_samples,
                us_to_ms(rastq_stats.gpu_prepare_us) / g_frame_samples,
                us_to_ms(vgpu_counters.upload_us) / g_frame_samples,
                us_to_ms(vgpu_counters.draw_us) / g_frame_samples,
                (double)vgpu_counters.draws / g_frame_samples,
                frame_avg_ms(VPROF_HELPREND, g_frame_samples), frame_max_ms(VPROF_HELPREND),
                frame_avg_ms(VPROF_STARS, g_frame_samples), frame_max_ms(VPROF_STARS),
                frame_avg_ms(VPROF_HUD, g_frame_samples), frame_max_ms(VPROF_HUD),
                frame_avg_ms(VPROF_VIEWOUT, g_frame_samples), frame_max_ms(VPROF_VIEWOUT),
                frame_avg_ms(VPROF_SNDLOAD, g_frame_samples), frame_max_ms(VPROF_SNDLOAD),
                frame_avg_ms(VPROF_RESLOAD, g_frame_samples), frame_max_ms(VPROF_RESLOAD),
                us_to_ms(rastq_stats.gpu_overlap_us) / g_frame_samples,
                frame_avg_ms(VPROF_HUD_HAND, g_frame_samples),
                frame_avg_ms(VPROF_HUD_LABEL, g_frame_samples),
                frame_avg_ms(VPROF_HUD_TEXT, g_frame_samples),
                frame_avg_ms(VPROF_HUD_BUTTONS, g_frame_samples),
                frame_avg_ms(VPROF_HUD_MFD, g_frame_samples),
                frame_avg_ms(VPROF_HUD_INV, g_frame_samples),
                frame_avg_ms(VPROF_HUD_VITALS, g_frame_samples),
                frame_avg_ms(VPROF_HUD_ICONS, g_frame_samples),
                (double)hudkeep_stats.text_hits / g_frame_samples,
                (double)hudkeep_stats.text_misses / g_frame_samples,
                (double)hudkeep_stats.scaled_hits / g_frame_samples,
                (double)hudkeep_stats.scaled_misses / g_frame_samples,
                hudkeep_stats.check_bad, hudkeep_stats.checks,
                (double)rastq_stats.gpu_cut[0] / g_frame_samples,
                (double)rastq_stats.gpu_cut[1] / g_frame_samples,
                (double)rastq_stats.gpu_cut[2] / g_frame_samples,
                g_worker_share[0].job, g_worker_share[1].job,
                g_worker_share[0].spin, g_worker_share[1].spin,
                g_worker_share[0].sleep, g_worker_share[1].sleep,
                (double)g_worker_share[0].jobs / g_frame_samples,
                (double)g_worker_share[1].jobs / g_frame_samples,
                g_worker_share[0].sleeps, g_worker_share[1].sleeps,
                g_lists_shared, g_lists_solo, g_lists_solo_calls,
                (double)rastq_stats.gpu_lists_rested / g_frame_samples,
                g_slow[0], g_slow[1], g_slow[2], g_slow[3],
                g_skipped, us_to_ms(g_skipped_max_us),
                us_to_ms(g_logwrite_us),
                snd_ready, snd_total, snd_decode_ms, (double)snd_bytes / (1024.0 * 1024.0),
                frame_avg_ms(VPROF_ALOGLOAD, g_frame_samples), frame_max_ms(VPROF_ALOGLOAD),
                now > g_window_start_us
                    ? 100.0 * __atomic_load_n(&g_alog_us, __ATOMIC_RELAXED) / (double)(now - g_window_start_us)
                    : 0.0,
                us_to_ms(__atomic_load_n(&g_alog_max_us, __ATOMIC_RELAXED)),
                __atomic_load_n(&g_alog_dry, __ATOMIC_RELAXED),
                scePowerGetBatteryRemainCapacity(), scePowerGetBatteryVolt(),
                scePowerGetBatteryTemp() / 100.0, (int)scePowerIsBatteryCharging(),
                us_to_ms(__atomic_exchange_n(&g_log_io_us, 0, __ATOMIC_RELAXED)), g_log_drops,
                frame_avg_ms(VPROF_OUTLINED, g_frame_samples), frame_max_ms(VPROF_OUTLINED),
                img_ready, img_wanted, (double)img_bytes / (1024.0 * 1024.0), img_ms,
                reader_s(VPROF_READER_IMG, 0), reader_s(VPROF_READER_IMG, 1),
                reader_s(VPROF_READER_SND, 0), reader_s(VPROF_READER_SND, 1),
                reader_s(VPROF_READER_XMI, 0), reader_s(VPROF_READER_XMI, 1), g_first_frame_us / 1e6,
                g_res_max_from, (unsigned)g_res_max_id, us_to_ms(g_res_max_us),
                __atomic_exchange_n(&g_applog_lines, 0, __ATOMIC_RELAXED),
                us_to_ms((SceInt64)__atomic_exchange_n(&g_applog_us, 0, __ATOMIC_RELAXED)),
                (unsigned)(uintptr_t)__atomic_load_n(&g_applog_max_from, __ATOMIC_RELAXED) & ~1u,
                us_to_ms((SceInt64)__atomic_exchange_n(&g_applog_max_us, 0, __ATOMIC_RELAXED)), place,
                frame_avg_ms(VPROF_AMAP, g_frame_samples), frame_max_ms(VPROF_AMAP),
                g_call_accum[VPROF_AMAP].samples, us_to_ms(g_call_accum[VPROF_AMAP].max_us),
                g_swap_late, g_swap_light, g_swap_on_late, g_swap_on, g_swap_near_late, g_swap_near,
                g_swap_prev_late, g_swap_prev, __atomic_exchange_n(&g_mcb_on_main, 0, __ATOMIC_RELAXED),
                us_to_ms((SceInt64)__atomic_exchange_n(&g_mcb_max_us, 0, __ATOMIC_RELAXED)),
                us_to_ms((SceInt64)__atomic_exchange_n(&g_vbl_lag_max, 0, __ATOMIC_RELAXED)),
                g_audio_prio, (unsigned)g_audio_mask, g_main_prio, (unsigned)g_main_mask,
                us_to_ms((SceInt64)rastq_stats.gpu_cut_wait_us) / g_frame_samples,
                us_to_ms((SceInt64)rastq_stats.gpu_cut_wait_max_us),
                (double)vgpu_counters.side_scenes / g_frame_samples,
                us_to_ms(vgpu_counters.side_draw_us) / g_frame_samples,
                vgpu_counters.side_lit, vgpu_counters.side_mismatch, vgpu_counters.side_pixels,
                us_to_ms((SceInt64)vgpu_counters.compare_max_us),
                us_to_ms((SceInt64)__atomic_load_n(&vgpu_dump_us, __ATOMIC_RELAXED)),
                (double)vgpu_counters.smooth_frames / g_frame_samples,
                (double)vgpu_counters.lut_builds / g_frame_samples,
                us_to_ms((SceInt64)vgpu_counters.lut_us) / g_frame_samples,
                (double)vgpu_counters.lut_texels / g_frame_samples,
                (double)vgpu_counters.copied_frames / g_frame_samples,
                (double)vgpu_counters.hud_overlays / g_frame_samples,
                vgpu_counters.hud_zeros, vgpu_counters.hud_checks);
        __atomic_store_n(&g_applog_max_from, NULL, __ATOMIC_RELAXED);
        g_res_max_us = 0;
        g_res_max_id = 0;
        vprof_spikes_write();
        vprof_lates_write();
        vprof_stalls_write();
        log_submit();
    }
    g_logwrite_us = sceKernelGetProcessTimeWide() - write_t0;
}

void vprof_note(const char *what, const void *who, int a, int b, long long micros) {
    int at;

    if (micros < VPROF_NOTE_MIN_US)
        return;
    // among the longest, in its place
    for (at = g_frame_note_count; at > 0 && g_frame_notes[at - 1].us < micros; at--)
        ;
    if (at >= VPROF_NOTES_KEPT)
        return;
    if (g_frame_note_count < VPROF_NOTES_KEPT)
        g_frame_note_count++;
    memmove(&g_frame_notes[at + 1], &g_frame_notes[at], (g_frame_note_count - 1 - at) * sizeof(g_frame_notes[0]));
    g_frame_notes[at].what = what;
    g_frame_notes[at].who = who;
    g_frame_notes[at].a = a;
    g_frame_notes[at].b = b;
    g_frame_notes[at].us = micros;
}

void vprof_record(vprof_phase_t phase, long long micros, const char *what, int n1, int n2) {
    if (what != NULL)
        vprof_note(what, NULL, n1, n2, micros);
    if (phase == VPROF_RESLOAD && what != NULL && micros > g_res_max_us) {
        g_res_max_us = micros;
        g_res_max_id = n1;
        g_res_max_from = what;
    }
    vprof_call_accum_t *a = &g_call_accum[phase];
    a->total_us += micros;
    a->samples++;
    if (micros > a->max_us) {
        a->max_us = micros;
    }
    if (phase == VPROF_RASTER) {
        a->calls++;
    }

    g_frame_phase_total_us[phase] += micros;
}

void vprof_mark_begin(vprof_phase_t phase) {
    g_mark_t0[phase] = sceKernelGetProcessTimeWide();
}

void vprof_mark_end(vprof_phase_t phase) {
    vprof_record(phase, sceKernelGetProcessTimeWide() - g_mark_t0[phase], NULL, 0, 0);
}

void vprof_frame_begin(void) {
    SceInt64 now;
    int i;

    if (!g_startup_done) {
        SceKernelThreadInfo info;

        g_startup_done = 1;
        g_first_frame_us = sceKernelGetProcessTimeWide();
        g_main_thread = sceKernelGetThreadId();
        info.size = sizeof(info);
        if (sceKernelGetThreadInfo(g_main_thread, &info) >= 0) {
            g_main_mask = info.currentCpuAffinityMask;
            g_main_prio = info.currentPriority;
        }
        g_vbl_thread = SDL_CreateThread(vbl_thread, "vprof_vbl", NULL);
        if (g_vbl_thread != NULL)
            SDL_DetachThread(g_vbl_thread);
        g_watch_thread = SDL_CreateThread(watch_thread, "vprof_watch", NULL);
        if (g_watch_thread != NULL)
            SDL_DetachThread(g_watch_thread);
        vprof_startup_checks();
    }

    now = sceKernelGetProcessTimeWide();
    if (!g_window_open) {
        vprof_window_reset(now, _current_loop);
    } else if (_current_loop != g_window_loop_mode) {
        // Loop mode changed mid-window: drop it rather than log a blended
        // line, then start a fresh window for the new mode.
        vprof_window_reset(now, _current_loop);
    }

    for (i = 0; i < VPROF_PHASE_COUNT; i++) {
        g_frame_phase_total_us[i] = 0;
        g_call_accum_at_frame_begin[i] = g_call_accum[i];
    }
    g_rastq_at_frame_begin = rastq_stats;
    g_vgpu_at_frame_begin = vgpu_counters;
    g_frame_discard = 0;
    g_frame_note_count = 0;

    g_frame_t0 = now;
    vprof_main_beat();
}

void vprof_frame_discard(void) {
    g_frame_discard = 1;
}

void vprof_frame_end(void) {
    SceInt64 now = sceKernelGetProcessTimeWide();
    SceInt64 elapsed = now - g_frame_t0;
    int i;

    g_main_cpu = sceKernelGetCpuId();
    vprof_main_beat();

    if (g_frame_discard) {
        // The frame's counts go, but not the self-check's results, nor what
        // tells the next views apart.
        rastq_stats_t now_stats = rastq_stats;
        vgpu_counters_t now_gpu = vgpu_counters;

        for (i = 0; i < VPROF_PHASE_COUNT; i++) {
            g_call_accum[i] = g_call_accum_at_frame_begin[i];
        }
        rastq_stats = g_rastq_at_frame_begin;
        rastq_stats.views = now_stats.views;
        rastq_stats.check_runs = now_stats.check_runs;
        rastq_stats.check_bad_rows = now_stats.check_bad_rows;
        rastq_stats.check_leak_rows = now_stats.check_leak_rows;
        rastq_stats.gpu_fallbacks = now_stats.gpu_fallbacks;
        rastq_stats.gpu_check_pixels = now_stats.gpu_check_pixels;
        rastq_stats.gpu_check_diff = now_stats.gpu_check_diff;
        vgpu_counters = g_vgpu_at_frame_begin;
        vgpu_counters.side_pixels = now_gpu.side_pixels;
        vgpu_counters.side_lit = now_gpu.side_lit;
        vgpu_counters.side_mismatch = now_gpu.side_mismatch;
        vgpu_counters.hud_checks = now_gpu.hud_checks;
        vgpu_counters.hud_zeros = now_gpu.hud_zeros;
        // a comparison is what makes a frame be left out: its time stays
        vgpu_counters.compare_max_us = now_gpu.compare_max_us;
        g_skipped++;
        if (elapsed > g_skipped_max_us) {
            g_skipped_max_us = elapsed;
        }
    } else {
        for (i = 0; i < VPROF_SLOW_STEPS; i++) {
            if (elapsed > SLOW_US[i]) {
                g_slow[i]++;
            }
        }
        vprof_swap_look(g_frame_t0, now, elapsed);
        if (elapsed >= VPROF_SPIKE_MIN_US && 2 * elapsed >= 3 * g_prev_frame_avg_us) {
            vprof_spike_add(now, elapsed);
        }
        g_views += rastq_stats.views - g_rastq_at_frame_begin.views;
        g_frame_total_us += elapsed;
        g_frame_samples++;
        if (elapsed > g_frame_max_us) {
            g_frame_max_us = elapsed;
        }
        for (i = 0; i < VPROF_PHASE_COUNT; i++) {
            g_frame_accum[i].total_us += g_frame_phase_total_us[i];
            if (g_frame_phase_total_us[i] > g_frame_accum[i].max_us) {
                g_frame_accum[i].max_us = g_frame_phase_total_us[i];
            }
        }
    }

    if (now - g_window_start_us >= 1000000) {
        vprof_window_flush(now);
        // Switch only at a window boundary, so no window mixes two variants.
        if (gShockPrefs.profAlternate && ++g_windows_in_variant >= VPROF_WINDOWS_PER_VARIANT) {
            g_windows_in_variant = 0;
            vprof_variant = (vprof_variant + 1) % VPROF_VARIANT_COUNT;
        }
        vprof_window_reset(now, _current_loop);
    }
}

void vprof_overlay_draw(void) {
    char line[128];

    if (g_pgf == NULL) {
        g_pgf = vita2d_load_default_pgf();
    }
    if (g_pgf == NULL) {
        return;
    }

    // lines 1 to 3 and line 4's GPU figures: of the last whole window
    snprintf(line, sizeof(line), "fps=%.1f frame=%.2f/%.2fms music=%.0f%%", g_shown.fps, g_shown.frame_avg,
             g_shown.frame_max, g_shown.music);
    vita2d_pgf_draw_text(g_pgf, 4, 16, 0xffffffff, 1.0f, line);

    snprintf(line, sizeof(line), "input=%.1f sim=%.1f render3d=%.1f ui2d=%.1f present=%.1f", g_shown.input,
             g_shown.sim, g_shown.render3d, g_shown.ui2d, g_shown.present);
    vita2d_pgf_draw_text(g_pgf, 4, 32, 0xffffffff, 1.0f, line);

    snprintf(line, sizeof(line), "traverse=%.1f raster=%.1fms record=%.2fms cmds=%.0f batches=%.0f wait=%.1fms",
             g_shown.traverse, g_shown.raster, g_shown.record, g_shown.cmds, g_shown.batches, g_shown.wait);
    vita2d_pgf_draw_text(g_pgf, 4, 48, 0xffffffff, 1.0f, line);

    // the screen, the path and the self-checks' running counts: as they are now
    snprintf(line, sizeof(line),
             "mode=%d var=%d checks=%d check=%u/%u leaks=%u gpuwait=%.1fms gpucpu=%.0f gpudiff=%.1f/1000",
             _current_loop, vprof_variant, vprof_checks, rastq_stats.check_bad_rows, rastq_stats.check_runs,
             rastq_stats.check_leak_rows, g_shown.gpuwait, g_shown.gpucpu,
             rastq_stats.gpu_check_pixels
                 ? 1000.0 * (double)rastq_stats.gpu_check_diff / (double)rastq_stats.gpu_check_pixels
                 : 0.0);
    vita2d_pgf_draw_text(g_pgf, 4, 64, 0xffffffff, 1.0f, line);

    // of the last whole window
    snprintf(line, sizeof(line),
             "workers job=%.0f/%.0f%% spin=%.0f/%.0f%% sleep=%.0f/%.0f%% lists=%.1f shared, %.1f solo (%.0f calls)",
             g_worker_share[0].job, g_worker_share[1].job, g_worker_share[0].spin, g_worker_share[1].spin,
             g_worker_share[0].sleep, g_worker_share[1].sleep, g_lists_shared, g_lists_solo, g_lists_solo_calls);
    vita2d_pgf_draw_text(g_pgf, 4, 80, 0xffffffff, 1.0f, line);

    if (g_spikes_total == 0) {
        snprintf(line, sizeof(line), "spikes=0");
    } else {
        SceInt64 cause_us;
        const char *cause = vprof_spike_cause(&g_last_spike, &cause_us);

        snprintf(line, sizeof(line), "spikes=%u last=%.1fms t=%lld (%s %.1f)", g_spikes_total,
                 us_to_ms(g_last_spike.frame_us), (long long)(g_last_spike.at_us / 1000000), cause,
                 us_to_ms(cause_us));
    }
    vita2d_pgf_draw_text(g_pgf, 4, 96, 0xffffffff, 1.0f, line);
}

#endif // VITA_PROFILE
