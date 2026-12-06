/* Tests for per-track routing (mac/route.c), with the real engine. */
#include <stdio.h>
#include <string.h>

#include "../route.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
                                         fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

typedef struct {
    Midi base;
    long clocks, starts, stops, notes_on, other_ch;   /* other_ch: channel messages not on channel `want` */
    int want;
    long sent;
    uint8_t last[3];
    long first_start_at;    /* index of the first Start in what was sent, -1 = none */
} Dev;

static void dev_send(Midi *m, const uint8_t *msg, int len) {
    Dev *d = (Dev *)m;
    d->sent++;
    if (msg[0] == 0xF8) d->clocks++;
    else if (msg[0] == 0xFA) { if (d->first_start_at < 0) d->first_start_at = d->sent; d->starts++; }
    else if (msg[0] == 0xFC) d->stops++;
    else if (msg[0] < 0xF0) {
        if ((msg[0] & 15) != d->want) d->other_ch++;
        if ((msg[0] & 0xF0) == 0x90 && len == 3 && msg[2]) d->notes_on++;
    }
    memcpy(d->last, msg, (size_t)(len > 3 ? 3 : len));
}
static void dev_close(Midi *m) { (void)m; }
static void dev_init(Dev *d, int want) {
    memset(d, 0, sizeof *d);
    d->base.send = dev_send; d->base.close = dev_close; d->want = want; d->first_start_at = -1;
}

static Router R;
static void seq_cb(void *ctx, const uint8_t *msg, int len) { (void)ctx; R.base.send(&R.base, msg, len); }

static Seq S;
static void ticks(int n) { for (int i = 0; i < n; i++) seq_tick(&S); }

/* FM1 A and FM1 B both listen on channel 1: tracks 1 and 2 must reach only
 * their own unit. Track 3 goes to the Digitone on channel 3; track 4 nowhere. */
static void test_same_channel_two_devices(void) {
    Dev a, b, dt;
    dev_init(&a, 0); dev_init(&b, 0); dev_init(&dt, 2);
    seq_init(&S, seq_cb, NULL);
    seq_load_demo(&S);
    route_init(&R, &S);
    uint8_t old[SEQ_TRACKS];
    route_take_channels(&S, old);
    CHECK(old[0] == 0 && old[3] == 3 && S.track[3].channel == 3 && S.track[5].channel == 5, "channels taken");
    int ia = route_add_dev(&R, "FM1A", "FM-1", 1, 1), ib = route_add_dev(&R, "FM1B", "FM-1 #2", 0, 0);
    int id = route_add_dev(&R, "DT", "Digitone", 1, 1);
    CHECK(ia == 0 && ib == 1 && id == 2 && route_add_dev(&R, "DT", "x", 1, 1) < 0, "devices");
    R.dev[ia].out = &a.base; R.dev[ib].out = &b.base; R.dev[id].out = &dt.base;
    route_track(&R, 0, ia, 0);
    route_track(&R, 1, ib, 0);
    route_track(&R, 2, id, 2);
    seq_start(&S);
    ticks(SEQ_PPQN * 4 * 2);
    CHECK(a.notes_on > 0 && b.notes_on > 0 && dt.notes_on > 0, "notes %ld %ld %ld", a.notes_on, b.notes_on, dt.notes_on);
    CHECK(a.other_ch == 0 && b.other_ch == 0 && dt.other_ch == 0, "wrong channel %ld %ld %ld", a.other_ch, b.other_ch, dt.other_ch);
    /* demo: tracks 1 and 2 play every step, different notes; each unit got its own count */
    CHECK(a.notes_on == b.notes_on && a.notes_on >= 8, "per-unit notes %ld %ld", a.notes_on, b.notes_on);
    CHECK(R.dropped > 0, "track 4 should be dropped (not routed)");
    /* clock and transport only where wanted */
    CHECK(a.clocks == 192 && b.clocks == 0 && dt.clocks == 192, "clocks %ld %ld %ld", a.clocks, b.clocks, dt.clocks);
    CHECK(a.starts == 1 && b.starts == 0, "starts %ld %ld", a.starts, b.starts);
    seq_stop(&S);
    for (int i = 0; i < R.ndev; i++) CHECK(route_sounding(&R, i) == 0, "device %d still holds notes after stop", i);
    CHECK(a.stops == 1 && b.stops == 0, "stops");
}

/* Replug mid-bar: held notes are turned off now, Start comes at the next bar
 * line just before that bar's first clock, and only for that device. */
static void test_reconnect(void) {
    Dev a, b;
    dev_init(&a, 0); dev_init(&b, 1);
    seq_init(&S, seq_cb, NULL);
    seq_load_demo(&S);
    route_init(&R, &S);
    uint8_t old[SEQ_TRACKS];
    route_take_channels(&S, old);
    int ia = route_add_dev(&R, "A", "a", 1, 1), ib = route_add_dev(&R, "B", "b", 1, 1);
    R.dev[ia].out = &a.base; R.dev[ib].out = &b.base;
    route_track(&R, 0, ia, 0);
    route_track(&R, 1, ib, 1);
    seq_start(&S);
    ticks(SEQ_PPQN * 4 + 13);   /* a note of track 1 is sounding now (gate) */
    int held = route_sounding(&R, ia);
    long before = a.sent;
    route_reconnected(&R, ia);
    CHECK(route_sounding(&R, ia) == 0, "still holding after reconnect");
    CHECK(a.sent - before == held + 1, "note-offs %d + All Notes Off, sent %ld", held, a.sent - before);
    CHECK(a.last[0] == 0xB0 && a.last[1] == 123, "ends with All Notes Off");
    long starts_a = a.starts, starts_b = b.starts;
    ticks(SEQ_PPQN * 4 - 13);              /* every tick before the bar line */
    CHECK(a.starts == starts_a, "Start came early");
    long sent_before_bar = a.sent;
    ticks(1);                              /* the bar line */
    CHECK(a.starts == starts_a + 1 && a.stops >= 1, "Stop+Start at the bar (%ld)", a.starts);
    CHECK(b.starts == starts_b, "the other device was restarted too");
    (void)sent_before_bar;
    seq_stop(&S);
}

static void test_file(void) {
    const char *text = "# Roy's rig\ngenvolve-live routing 1\n"
                       "device DT 1 1 Elektron Digitone\n"
                       "device FM1A 0 1 FM-1\n"
                       "track 1 DT 1\ntrack 2 DT 2\ntrack 5 FM1A 1\ntrack 8 - 3\n";
    FILE *f = fmemopen((void *)text, strlen(text), "r");
    Router r;
    route_init(&r, NULL);
    char err[128] = "";
    CHECK(f && route_load(&r, f, err, sizeof err) == 0, "load: %s", err);
    if (f) fclose(f);
    CHECK(r.ndev == 2 && !strcmp(r.dev[0].match, "Elektron Digitone") && r.dev[1].clock == 0 && r.dev[1].transport == 1, "devices");
    CHECK(r.track_dev[0] == 0 && r.track_ch[1] == 1 && r.track_dev[4] == 1 && r.track_dev[7] == -1 && r.track_dev[2] == -1, "tracks");

    char buf[1024];
    FILE *o = fmemopen(buf, sizeof buf, "w");
    route_save(&r, o);
    fclose(o);
    Router r2;
    route_init(&r2, NULL);
    FILE *g = fmemopen(buf, strlen(buf), "r");
    CHECK(route_load(&r2, g, err, sizeof err) == 0, "reload: %s", err);
    fclose(g);
    CHECK(!memcmp(r.track_dev, r2.track_dev, sizeof r.track_dev) && !memcmp(r.track_ch, r2.track_ch, sizeof r.track_ch) &&
          r2.ndev == 2 && !strcmp(r2.dev[1].match, "FM-1"), "round trip");

    const char *bad[] = {"device DT 1 1 X\n", "genvolve-live routing 1\ntrack 9 - 1\n",
                         "genvolve-live routing 1\ntrack 1 NOPE 1\n", "genvolve-live routing 1\nbogus\n",
                         "genvolve-live routing 1\ndevice A 1 1 X\ndevice A 1 1 Y\n", ""};
    for (int i = 0; i < 6; i++) {
        Router rb;
        route_init(&rb, NULL);
        FILE *h = fmemopen((void *)bad[i], strlen(bad[i]) ? strlen(bad[i]) : 1, "r");
        err[0] = 0;
        CHECK(route_load(&rb, h, err, sizeof err) < 0 && err[0], "bad file %d accepted", i);
        fclose(h);
    }
}

int main(void) {
    test_same_channel_two_devices();
    test_reconnect();
    test_file();
    if (fails) { fprintf(stderr, "test_route: %d failure(s)\n", fails); return 1; }
    printf("test_route: all passed\n");
    return 0;
}
