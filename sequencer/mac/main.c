/* genvolve-live: Genvolve Live for the Mac mini (milestone 1, PR 1).
 *
 * Plays a Genvolve set in real time from its own timing thread, to CoreMIDI
 * devices (--out, or per track with --routing) and/or a capture file.
 * A Launchpad Pro MK3 shows the tracks and mutes them (lpview.h). See
 * mac/PLAN.md and README.md.
 *
 *   genvolve-live --list
 *   genvolve-live [--demo | --pattern FILE | --style NAME] [--bpm N]
 *                 [--bars N] [--out NAME | --routing FILE] [--capture FILE]
 *                 [--launchpad NAME | --no-launchpad] [--monitor]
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
 *
 * With --out or --routing, a Launchpad Pro MK3 ("LPProMK3 MIDI", or the
 * name given to --launchpad) is used when it is there, and picked up when
 * plugged in later; --no-launchpad leaves it alone. --monitor prints every
 * pad and button press (to check the button numbers on the real unit).
 */
#define _GNU_SOURCE
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <stdatomic.h>

#include "host.h"
#include "lpp.h"
#include "lpview.h"
#include "midi_in.h"
#include "midi_core.h"
#include "route.h"
#include "../src/gen.h"

#ifndef GV_COMMIT
#define GV_COMMIT "unknown"
#endif
#define GV_VERSION "0.1"

static volatile sig_atomic_t quit;
static void on_signal(int sig) { (void)sig; quit = 1; }

/* Sits between the core and the outputs and notes which tracks play, for
 * the Launchpad's meters. Runs on the timing thread with the lock held. */
typedef struct {
    Midi base;
    Midi *inner;
    const Seq *seq;
    _Atomic uint8_t vel[SEQ_TRACKS];   /* loudest note-on since the main loop last looked */
} ActTap;

static void tap_send(Midi *m, const uint8_t *msg, int len) {
    ActTap *a = (ActTap *)m;
    if (len >= 3 && (msg[0] & 0xF0) == 0x90 && msg[2]) {
        int ch = msg[0] & 0x0F;
        for (int t = 0; t < SEQ_TRACKS; t++)
            if (a->seq->track[t].channel == ch && msg[2] > atomic_load(&a->vel[t])) atomic_store(&a->vel[t], msg[2]);
    }
    a->inner->send(a->inner, msg, len);
}

static void usage(void) {
    fprintf(stderr, "usage: genvolve-live --list\n"
                    "       genvolve-live [--demo | --pattern FILE | --style NAME] [--bpm N] [--bars N]\n"
                    "                     [--out NAME | --routing FILE] [--capture FILE]\n"
                    "                     [--launchpad NAME | --no-launchpad] [--monitor] [--quiet] [--version]\n");
}

int main(int argc, char **argv) {
    const char *pattern = NULL, *style = NULL, *capture = NULL, *outname = NULL, *routing = NULL;
    const char *lpname = "LPProMK3 MIDI";
    int bpm = 0, bars = 0, quiet = 0, monitor = 0;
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
        else if (!strcmp(argv[i], "--launchpad") && i + 1 < argc) lpname = argv[++i];
        else if (!strcmp(argv[i], "--no-launchpad")) lpname = NULL;
        else if (!strcmp(argv[i], "--monitor")) monitor = 1;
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
    static ActTap tap;
    tap.base.send = tap_send;
    tap.inner = out;
    tap.seq = &h.seq;
    h.midi = &tap.base;

    /* Launchpad Pro MK3: its own output and input, both waiting for it. */
    Midi *lp_out = NULL;
    MidiIn *lp_in = NULL;
    int lp_up = 0;
    static LppLeds leds;
    static LpView view;
    lpp_leds_init(&leds);
    lpview_init(&view);
    if (routed && lpname) {
        char e2[160] = "";
        lp_out = midi_core_open(lpname, e2, sizeof e2);
        if (lp_out) lp_in = midi_in_open(lpname, e2, sizeof e2);
        if (!lp_in && lp_out) { lp_out->close(lp_out); lp_out = NULL; }
        if (!quiet) fprintf(stderr, "Launchpad: %s\n", lp_in ? midi_in_desc(lp_in) : e2);
    }

    if (!quiet) fprintf(stderr, "genvolve-live %s core %s: %d BPM, %s\n", GV_VERSION, GV_COMMIT, h.seq.bpm,
                        bars ? "stops after the set bars" : "Ctrl-C stops");

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    if (host_begin(&h) != 0) { fprintf(stderr, "genvolve-live: cannot start the timing thread\n"); return 1; }
    struct timespec nap = {.tv_sec = 0, .tv_nsec = 20000000L};
    int n = 49;   /* first device check straight away */
    uint8_t buf[600];
    while (!quit && !atomic_load(&h.finished)) {
        nanosleep(&nap, NULL);
        if (lp_in) {
            uint8_t msg[8];
            int len;
            LppEvent ev;
            host_lock(&h);
            while ((len = midi_in_read(lp_in, msg, sizeof msg)) > 0)
                if (lpp_parse(msg, len, &ev) != LPP_NONE) {
                    if (monitor && ev.kind == LPP_PAD)
                        fprintf(stderr, "pad column %d row %d (note %d) %s, velocity %d\n", ev.x + 1, ev.y + 1, ev.index,
                                ev.down ? "down" : "up", ev.vel);
                    else if (monitor)
                        fprintf(stderr, "button CC %d %s\n", ev.index, ev.down ? "down" : "up");
                    lpview_press(&view, &h.seq, &ev);
                }
            for (int t = 0; t < SEQ_TRACKS; t++) lpview_note(&view, t, atomic_exchange(&tap.vel[t], 0));
            lpview_draw(&view, &h.seq, &leds);
            host_unlock(&h);
            if (lp_up) while ((len = lpp_flush(&leds, buf, sizeof buf)) > 0) lp_out->send(lp_out, buf, len);
        }
        if (!routed || ++n < 50) continue;   /* about once a second */
        n = 0;
        if (lp_in) {
            int now = lp_out->poll(lp_out) && midi_in_poll(lp_in);
            if (now && !lp_up) {   /* (back) in: Programmer mode, redraw everything */
                int len = lpp_programmer(buf, 1);
                lp_out->send(lp_out, buf, len);
                lpp_leds_resend(&leds);
            }
            if (now != lp_up && !quiet) fprintf(stderr, "Launchpad: %s\n", now ? midi_in_desc(lp_in) : "disconnected, waiting");
            lp_up = now;
        }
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
    if (lp_in) {   /* dark pads, back to Live mode */
        int len;
        if (lp_up) {
            lpp_clear(&leds);
            while ((len = lpp_flush(&leds, buf, sizeof buf)) > 0) lp_out->send(lp_out, buf, len);
            len = lpp_programmer(buf, 0);
            lp_out->send(lp_out, buf, len);
        }
        midi_in_close(lp_in);
        lp_out->close(lp_out);
    }
    if (cap) cap->close(cap);
    if (routed) for (int i = 0; i < r.ndev; i++) r.dev[i].out->close(r.dev[i].out);
    host_print_stats(&h.st, stderr);
    return 0;
}
