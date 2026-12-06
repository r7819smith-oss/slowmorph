/* genvolve-live: Genvolve Live for the Mac mini (milestone 1, PR 1).
 *
 * Plays a Genvolve set in real time from its own timing thread, to CoreMIDI
 * devices (--out, or per track with --routing) and/or a capture file.
 * Controllers come in milestone 2. See mac/PLAN.md and README.md.
 *
 *   genvolve-live --list
 *   genvolve-live [--demo | --pattern FILE | --style NAME] [--bpm N]
 *                 [--bars N] [--out NAME | --routing FILE] [--capture FILE]
 *                 [--quiet] [--version]
 *
 * --out NAME sends to the first MIDI destination whose name contains NAME
 * (e.g. --out Digitone) and follows it by its CoreMIDI unique ID: unplugged,
 * it waits; plugged back in, it silences hanging notes and rejoins at the
 * next bar. --routing FILE sends each track to its own device and channel
 * (format in route.h; example in routing-example.txt), so two devices on the
 * same channel stay apart; clock and Start/Stop per device. Without --out or
 * --routing, MIDI goes to the capture file (default: screen).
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
#include "route.h"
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
                    "                     [--out NAME | --routing FILE] [--capture FILE] [--quiet] [--version]\n");
}

int main(int argc, char **argv) {
    const char *pattern = NULL, *style = NULL, *capture = NULL, *outname = NULL, *routing = NULL;
    int bpm = 0, bars = 0, quiet = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--pattern") && i + 1 < argc) pattern = argv[++i];
        else if (!strcmp(argv[i], "--demo")) pattern = style = NULL;
        else if (!strcmp(argv[i], "--style") && i + 1 < argc) style = argv[++i];
        else if (!strcmp(argv[i], "--bpm") && i + 1 < argc) bpm = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--bars") && i + 1 < argc) bars = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--capture") && i + 1 < argc) capture = argv[++i];
        else if (!strcmp(argv[i], "--out") && i + 1 < argc) outname = argv[++i];
        else if (!strcmp(argv[i], "--routing") && i + 1 < argc) routing = argv[++i];
        else if (!strcmp(argv[i], "--list")) return midi_core_list() < 0 ? 1 : 0;
        else if (!strcmp(argv[i], "--quiet")) quiet = 1;
        else if (!strcmp(argv[i], "--version")) { printf("genvolve-live %s core %s\n", GV_VERSION, GV_COMMIT); return 0; }
        else { usage(); return 2; }
    }
    if (bpm && (bpm < 30 || bpm > 300)) { fprintf(stderr, "genvolve-live: --bpm must be 30..300\n"); return 2; }
    if (bars < 0) { fprintf(stderr, "genvolve-live: --bars must be 0 or more\n"); return 2; }
    if (routing && outname) { fprintf(stderr, "genvolve-live: use --out or --routing, not both\n"); return 2; }

    static Host h;   /* large: keep it off the stack */
    host_init(&h, NULL);
    if (style) {
        int st = -1;
        for (int k = 0; k < style_count(); k++) if (!strcmp(style, style_name(k))) st = k;
        if (st < 0) { fprintf(stderr, "genvolve-live: no style %s\n", style); return 1; }
        style_apply(&h.seq, st, 0);
    } else if (pattern) {
        FILE *f = fopen(pattern, "r");   /* read-only: handheld files are never written */
        int bad = !f || seq_load(&h.seq, f) != 0;
        if (f) fclose(f);
        if (bad) { fprintf(stderr, "genvolve-live: cannot load %s\n", pattern); return 1; }
    } else {
        seq_load_demo(&h.seq);
    }
    if (bpm) h.seq.bpm = bpm;
    h.stop_after = (uint64_t)bars * SEQ_PPQN * 4;

    /* Routing: a file, or --out NAME = every track to that device on the
     * channel it has in the set. Without either, the core's output goes
     * straight to the capture (channels as in the set). */
    char err[160] = "";
    static Router r;
    int routed = routing || outname;
    if (routed) {
        route_init(&r, &h.seq);
        uint8_t old[SEQ_TRACKS];
        route_take_channels(&h.seq, old);
        if (routing) {
            FILE *f = fopen(routing, "r");
            if (!f) { fprintf(stderr, "genvolve-live: cannot read %s\n", routing); return 1; }
            int bad = route_load(&r, f, err, sizeof err);
            fclose(f);
            if (bad) { fprintf(stderr, "genvolve-live: %s: %s\n", routing, err); return 1; }
        } else {
            route_add_dev(&r, "OUT", outname, 1, 1);
            for (int t = 0; t < SEQ_TRACKS; t++) route_track(&r, t, 0, old[t]);
        }
        for (int i = 0; i < r.ndev; i++) {
            err[0] = 0;
            r.dev[i].out = midi_core_open(r.dev[i].match, err, sizeof err);
            if (!r.dev[i].out) {
                fprintf(stderr, "genvolve-live: %s\n", err);
                for (int k = 0; k < i; k++) r.dev[k].out->close(r.dev[k].out);
                return 1;
            }
            r.dev[i].up = r.dev[i].out->poll(r.dev[i].out);
        }
        if (!quiet)
            for (int t = 0; t < SEQ_TRACKS; t++) {
                int d = r.track_dev[t];
                if (d < 0) fprintf(stderr, "T%d -> not sent\n", t + 1);
                else fprintf(stderr, "T%d -> %s ch %d (%s)\n", t + 1, r.dev[d].id, r.track_ch[t] + 1, r.dev[d].out->desc);
            }
    }
    if (!routed && !capture && !quiet) {
        /* Started with no output chosen (e.g. double-clicked): say so, and
         * show what it could play to, instead of sitting silent. */
        fprintf(stderr, "Output: none chosen, so no MIDI device plays (the set is written to this screen).\n"
                        "To play a device, double-click Play-Genvolve.command, or run\n"
                        "  ./genvolve-live --demo --out Digitone\n"
                        "MIDI devices this Mac can send to:\n");
        fflush(stderr);
        midi_core_list();
        fflush(stdout);
    }
    Midi *cap = NULL;
    if (capture || !routed) {
        cap = midi_capture_open(capture ? capture : "-", 0, NULL, err, sizeof err);
        if (!cap) { fprintf(stderr, "genvolve-live: %s\n", err); return 1; }
    }
    Midi *out = routed && cap ? midi_tee_open(&r.base, cap) : routed ? &r.base : cap;
    if (!out) { fprintf(stderr, "genvolve-live: out of memory\n"); return 1; }
    h.midi = out;

    if (!quiet) fprintf(stderr, "genvolve-live %s core %s: %d BPM, %s\n", GV_VERSION, GV_COMMIT, h.seq.bpm,
                        bars ? "stops after the set bars" : "Ctrl-C stops");

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    if (host_begin(&h) != 0) { fprintf(stderr, "genvolve-live: cannot start the timing thread\n"); return 1; }
    struct timespec nap = {.tv_sec = 0, .tv_nsec = 20000000L};
    int n = 0;
    while (!quit && !atomic_load(&h.finished)) {
        nanosleep(&nap, NULL);
        if (!routed || ++n < 50) continue;   /* about once a second */
        n = 0;
        for (int i = 0; i < r.ndev; i++) {
            RouteDev *d = &r.dev[i];
            int now = d->out->poll(d->out);   /* rescans CoreMIDI; safe without the lock */
            if (now == d->up) continue;
            if (now) {   /* (back) in: silence what may hang there, Start at the next bar */
                host_lock(&h);
                route_reconnected(&r, i);
                host_unlock(&h);
            }
            if (!quiet) fprintf(stderr, "MIDI %s: %s\n", d->id, now ? d->out->desc : "disconnected, waiting");
            d->up = now;
        }
    }
    host_end(&h);   /* notes off, All Notes Off, Stop: routed to every device */
    if (cap) cap->close(cap);
    if (routed) for (int i = 0; i < r.ndev; i++) r.dev[i].out->close(r.dev[i].out);
    host_print_stats(&h.st, stderr);
    return 0;
}
