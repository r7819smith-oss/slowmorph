#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>

#include "host.h"
#include "clock_mac.h"

static void send_cb(void *ctx, const uint8_t *msg, int len) {
    Host *h = ctx;
    if (h->midi) h->midi->send(h->midi, msg, len);
}

void host_init(Host *h, Midi *midi) {
    memset(h, 0, sizeof *h);
    h->midi = midi;
    pthread_mutex_init(&h->mu, NULL);
    atomic_init(&h->run, 0);
    atomic_init(&h->finished, 0);
    seq_init(&h->seq, send_cb, h);
}

void host_lock(Host *h) { pthread_mutex_lock(&h->mu); }
void host_unlock(Host *h) { pthread_mutex_unlock(&h->mu); }

static uint64_t tick_ns(int bpm) { return 60000000000ULL / ((uint64_t)bpm * SEQ_PPQN); }

static void record(HostStats *s, uint64_t late_ns) {
    uint64_t us = late_ns / 1000;
    s->measured++;
    s->sum_us += (double)us;
    if (us > s->worst_us) s->worst_us = us > UINT32_MAX ? UINT32_MAX : (uint32_t)us;
    if (us > 1000) s->late_1ms++;
    uint64_t b = us / 10;
    s->hist[b < HOST_HIST ? b : HOST_HIST - 1]++;
}

static void *run(void *arg) {
    Host *h = arg;
    host_lock(h);
    int bpm = h->seq.bpm;
    host_unlock(h);
    h->st.realtime = lt_make_realtime(tick_ns(bpm));

    uint64_t next = lt_now_ns();
    int first = 1;
    while (atomic_load(&h->run)) {
        uint64_t now = lt_now_ns();
        if (!first) record(&h->st, now > next ? now - next : 0);
        first = 0;

        host_lock(h);
        bpm = h->seq.bpm;
        seq_tick(&h->seq);
        host_unlock(h);
        h->st.ticks++;
        if (h->stop_after && h->st.ticks >= h->stop_after) {
            atomic_store(&h->finished, 1);
            break;
        }

        next += tick_ns(bpm);
        now = lt_now_ns();
        if (now > next + HOST_BEHIND_NS) { next = now; h->st.skipped++; }
        lt_sleep_until(next);
    }
    return NULL;
}

int host_begin(Host *h) {
    host_lock(h);
    seq_start(&h->seq);
    host_unlock(h);
    atomic_store(&h->run, 1);
    return pthread_create(&h->thread, NULL, run, h);
}

void host_end(Host *h) {
    atomic_store(&h->run, 0);
    pthread_join(h->thread, NULL);
    host_lock(h);
    seq_stop(&h->seq);
    host_unlock(h);
}

double host_mean_us(const HostStats *s) { return s->measured ? s->sum_us / (double)s->measured : 0; }

uint32_t host_pct_us(const HostStats *s, double pct) {
    if (!s->measured) return 0;
    uint64_t want = (uint64_t)((double)s->measured * pct / 100.0 + 0.999999), seen = 0;
    for (int b = 0; b < HOST_HIST; b++) {
        seen += s->hist[b];
        if (seen >= want) return (uint32_t)(b + 1) * 10;   /* upper edge of the bucket */
    }
    return s->worst_us;
}

void host_print_stats(const HostStats *s, FILE *f) {
    fprintf(f, "timing: ticks %llu measured %llu mean_us %.1f p99_us %u worst_us %u late_1ms %llu skipped %llu realtime %d\n",
            (unsigned long long)s->ticks, (unsigned long long)s->measured, host_mean_us(s), host_pct_us(s, 99.0),
            s->worst_us, (unsigned long long)s->late_1ms, (unsigned long long)s->skipped, s->realtime);
}
