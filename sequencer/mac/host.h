/* The Genvolve Live host: owns the Seq and the timing thread that calls
 * seq_tick() 96 times per beat. Timing never waits on the UI, the network or
 * the disk: the thread only locks, ticks, unlocks and sleeps to an absolute
 * deadline. Everything else touching the Seq must hold host_lock(). */
#ifndef GV_HOST_H
#define GV_HOST_H

#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>

#include "../src/engine.h"
#include "../src/midi.h"

#define HOST_HIST 5000          /* lateness histogram: 10 us buckets up to 50 ms */
#define HOST_BEHIND_NS 50000000ULL   /* further behind than this: skip, don't burst */

typedef struct {
    uint64_t ticks;             /* ticks processed */
    uint64_t measured;          /* ticks whose wake-up lateness was measured */
    uint64_t late_1ms;          /* woke more than 1 ms after the deadline */
    uint64_t skipped;           /* times the thread fell > 50 ms behind and re-based */
    double   sum_us;            /* sum of lateness, for the mean */
    uint32_t worst_us;
    uint32_t hist[HOST_HIST];
    int      realtime;          /* the OS granted real-time scheduling */
} HostStats;

typedef struct {
    Seq seq;
    Midi *midi;
    pthread_mutex_t mu;
    pthread_t thread;
    atomic_int run;
    atomic_int finished;        /* stopped itself after stop_after ticks */
    uint64_t stop_after;        /* 0 = play until host_end() */
    HostStats st;               /* written by the timing thread only */
} Host;

void host_init(Host *h, Midi *midi);
int  host_begin(Host *h);       /* seq_start + timing thread; 0 on success */
void host_end(Host *h);         /* stop the thread, then seq_stop (notes off, Stop) */
void host_lock(Host *h);
void host_unlock(Host *h);

/* Lateness of the timing thread's wake-ups, in microseconds. */
double   host_mean_us(const HostStats *s);
uint32_t host_pct_us(const HostStats *s, double pct);   /* e.g. 99.0 */
void     host_print_stats(const HostStats *s, FILE *f);

#endif
