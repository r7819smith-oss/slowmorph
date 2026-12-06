/* genvolve-live: Genvolve Live for the Mac mini (milestone 1, PR 1).
 *
 * Plays a Genvolve set in real time from its own timing thread, to a CoreMIDI
 * destination (--out) and/or a capture file. Per-track routing (M1.3) comes
 * next; controllers come in milestone 2. See mac/PLAN.md.
 *
 *   genvolve-live --list
 *   genvolve-live [--demo | --pattern FILE | --style NAME] [--bpm N]
 *                 [--bars N] [--out NAME] [--capture FILE] [--quiet] [--version]
 *
 * --out NAME sends to the first MIDI destination whose name contains NAME
 * (e.g. --out Digitone) and follows it by its CoreMIDI unique ID: unplugged,
 * it waits; plugged back in, it silences hanging notes and rejoins at the
 * next bar. Without --out, MIDI goes to the capture file (default: screen).
 *
 * --pattern reads a handheld or browser save (seq4h 1 format) read-only: the
 * file is opened for reading and never written. --bars N stops by itself
 * after N bars (0 = until Ctrl-C). Timing figures go to stderr at the end.
 */
#define _GNU_SOURCE
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "host.h"
#include "midi_core.h"
#include "../src/gen.h"

#ifndef GV_COMMIT
#define GV_COMMIT "unknown"
#endif
#define GV_VERSION "0.1"

static volatile sig_atomic_t quit;
static void on_signal(int sig) { (void)sig; quit = 1; }

static void usage(void) {
    fprintf(stderr, "usage: genvolve-live --list\n"
                    "       genvolve-live [--demo | --pattern FILE | --style NAME] [--bpm N] [--bars N]\n"
                    "                     [--out NAME] [--capture FILE] [--quiet] [--version]\n");
}

int main(int argc, char **argv) {
    const char *pattern = NULL, *style = NULL, *capture = NULL, *outname = NULL;
    int bpm = 0, bars = 0, quiet = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--pattern") && i + 1 < argc) pattern = argv[++i];
        else if (!strcmp(argv[i], "--demo")) pattern = style = NULL;
        else if (!strcmp(argv[i], "--style") && i + 1 < argc) style = argv[++i];
        else if (!strcmp(argv[i], "--bpm") && i + 1 < argc) bpm = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--bars") && i + 1 < argc) bars = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--capture") && i + 1 < argc) capture = argv[++i];
        else if (!strcmp(argv[i], "--out") && i + 1 < argc) outname = argv[++i];
        else if (!strcmp(argv[i], "--list")) return midi_core_list() < 0 ? 1 : 0;
        else if (!strcmp(argv[i], "--quiet")) quiet = 1;
        else if (!strcmp(argv[i], "--version")) { printf("genvolve-live %s core %s\n", GV_VERSION, GV_COMMIT); return 0; }
        else { usage(); return 2; }
    }
    if (bpm && (bpm < 30 || bpm > 300)) { fprintf(stderr, "genvolve-live: --bpm must be 30..300\n"); return 2; }
    if (bars < 0) { fprintf(stderr, "genvolve-live: --bars must be 0 or more\n"); return 2; }

    char err[160] = "";
    Midi *dev = NULL, *cap = NULL, *out;
    if (outname) {
        dev = midi_core_open(outname, err, sizeof err);
        if (!dev) { fprintf(stderr, "genvolve-live: %s\n", err); return 1; }
        if (err[0] && !quiet) fprintf(stderr, "genvolve-live: %s; waiting for it\n", err);
    }
    if (capture || !dev) {
        cap = midi_capture_open(capture ? capture : "-", 0, NULL, err, sizeof err);
        if (!cap) { fprintf(stderr, "genvolve-live: %s\n", err); if (dev) dev->close(dev); return 1; }
    }
    out = dev && cap ? midi_tee_open(dev, cap) : dev ? dev : cap;
    if (!out) { fprintf(stderr, "genvolve-live: out of memory\n"); return 1; }

    static Host h;   /* large: keep it off the stack */
    host_init(&h, out);
    if (style) {
        int st = -1;
        for (int k = 0; k < style_count(); k++) if (!strcmp(style, style_name(k))) st = k;
        if (st < 0) { fprintf(stderr, "genvolve-live: no style %s\n", style); out->close(out); return 1; }
        style_apply(&h.seq, st, 0);
    } else if (pattern) {
        FILE *f = fopen(pattern, "r");   /* read-only: handheld files are never written */
        int bad = !f || seq_load(&h.seq, f) != 0;
        if (f) fclose(f);
        if (bad) { fprintf(stderr, "genvolve-live: cannot load %s\n", pattern); out->close(out); return 1; }
    } else {
        seq_load_demo(&h.seq);
    }
    if (bpm) h.seq.bpm = bpm;
    h.stop_after = (uint64_t)bars * SEQ_PPQN * 4;

    if (!quiet) fprintf(stderr, "genvolve-live %s core %s: %d BPM, %s\n", GV_VERSION, GV_COMMIT, h.seq.bpm,
                        bars ? "stops after the set bars" : "Ctrl-C stops");

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    if (host_begin(&h) != 0) { fprintf(stderr, "genvolve-live: cannot start the timing thread\n"); out->close(out); return 1; }
    if (!quiet) fprintf(stderr, "MIDI: %s\n", out->desc);
    struct timespec nap = {.tv_sec = 0, .tv_nsec = 20000000L};
    int up = out->poll ? out->poll(out) : 1, n = 0;
    while (!quit && !atomic_load(&h.finished)) {
        nanosleep(&nap, NULL);
        if (!out->poll || ++n < 50) continue;   /* about once a second */
        n = 0;
        int now = out->poll(out);   /* rescans CoreMIDI; safe without the lock */
        if (now != up) {
            if (now) {   /* back: silence what may hang, rejoin at the next bar */
                host_lock(&h);
                seq_reconnected(&h.seq);
                host_unlock(&h);
            }
            if (!quiet) fprintf(stderr, "MIDI: %s\n", now ? out->desc : "disconnected, waiting");
            up = now;
        }
    }
    host_end(&h);   /* notes off, All Notes Off, Stop */
    out->close(out);
    host_print_stats(&h.st, stderr);
    return 0;
}
