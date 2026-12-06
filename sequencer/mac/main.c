/* genvolve-live: Genvolve Live for the Mac mini (milestone 1, PR 1).
 *
 * Plays a Genvolve set in real time from its own timing thread and writes the
 * MIDI to a capture file. CoreMIDI output (PR 2) and per-track routing (PR 3)
 * come next; controllers come in milestone 2. See mac/PLAN.md.
 *
 *   genvolve-live [--demo | --pattern FILE | --style NAME] [--bpm N]
 *                 [--bars N] [--capture FILE] [--quiet] [--version]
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
#include "../src/gen.h"

#ifndef GV_COMMIT
#define GV_COMMIT "unknown"
#endif
#define GV_VERSION "0.1"

static volatile sig_atomic_t quit;
static void on_signal(int sig) { (void)sig; quit = 1; }

static void usage(void) {
    fprintf(stderr, "usage: genvolve-live [--demo | --pattern FILE | --style NAME] [--bpm N] [--bars N]\n"
                    "                     [--capture FILE] [--quiet] [--version]\n");
}

int main(int argc, char **argv) {
    const char *pattern = NULL, *style = NULL, *capture = "-";
    int bpm = 0, bars = 0, quiet = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--pattern") && i + 1 < argc) pattern = argv[++i];
        else if (!strcmp(argv[i], "--demo")) pattern = style = NULL;
        else if (!strcmp(argv[i], "--style") && i + 1 < argc) style = argv[++i];
        else if (!strcmp(argv[i], "--bpm") && i + 1 < argc) bpm = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--bars") && i + 1 < argc) bars = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--capture") && i + 1 < argc) capture = argv[++i];
        else if (!strcmp(argv[i], "--quiet")) quiet = 1;
        else if (!strcmp(argv[i], "--version")) { printf("genvolve-live %s core %s\n", GV_VERSION, GV_COMMIT); return 0; }
        else { usage(); return 2; }
    }
    if (bpm && (bpm < 30 || bpm > 300)) { fprintf(stderr, "genvolve-live: --bpm must be 30..300\n"); return 2; }
    if (bars < 0) { fprintf(stderr, "genvolve-live: --bars must be 0 or more\n"); return 2; }

    char err[160];
    Midi *out = midi_capture_open(capture, 0, NULL, err, sizeof err);
    if (!out) { fprintf(stderr, "genvolve-live: %s\n", err); return 1; }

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
    struct timespec nap = {.tv_sec = 0, .tv_nsec = 20000000L};
    while (!quit && !atomic_load(&h.finished)) nanosleep(&nap, NULL);
    host_end(&h);   /* notes off, All Notes Off, Stop */
    out->close(out);
    host_print_stats(&h.st, stderr);
    return 0;
}
