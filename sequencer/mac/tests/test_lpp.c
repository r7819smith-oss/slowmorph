/* Launchpad Pro MK3 bytes (lpp.c) and the track view (lpview.c). Linux and macOS. */
#include <stdio.h>
#include <string.h>

#include "../lpp.h"
#include "../lpview.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static int has(const uint8_t *buf, int len, const uint8_t *spec) {
    for (int i = 7; i + 5 <= len - 1; i += 5) if (!memcmp(buf + i, spec, 5)) return 1;
    return 0;
}

static void sink(void *ctx, const uint8_t *msg, int len) { (void)ctx; (void)msg; (void)len; }

int main(void) {
    uint8_t b[600];
    /* Programmer mode on / off (reference: F0 00 20 29 02 0E 0E <mode> F7). */
    static const uint8_t on[] = {0xF0, 0x00, 0x20, 0x29, 0x02, 0x0E, 0x0E, 0x01, 0xF7};
    CHECK(lpp_programmer(b, 1) == 9 && !memcmp(b, on, 9));
    CHECK(lpp_programmer(b, 0) == 9 && b[7] == 0);

    /* Parsing. */
    LppEvent e;
    uint8_t m1[] = {0x90, 11, 100};
    CHECK(lpp_parse(m1, 3, &e) == LPP_PAD && e.x == 0 && e.y == 0 && e.down && e.vel == 100);
    uint8_t m2[] = {0x90, 88, 0};
    CHECK(lpp_parse(m2, 3, &e) == LPP_PAD && e.x == 7 && e.y == 7 && !e.down);
    uint8_t m3[] = {0x80, 18, 40};
    CHECK(lpp_parse(m3, 3, &e) == LPP_PAD && e.x == 7 && e.y == 0 && !e.down);
    uint8_t m4[] = {0x90, 19, 100};   /* column 9 is a button, not a pad */
    CHECK(lpp_parse(m4, 3, &e) == LPP_NONE);
    uint8_t m5[] = {0xB0, 91, 127};
    CHECK(lpp_parse(m5, 3, &e) == LPP_BUTTON && e.index == 91 && e.down);
    uint8_t m6[] = {0xB0, 91, 0};
    CHECK(lpp_parse(m6, 3, &e) == LPP_BUTTON && !e.down);
    uint8_t m7[] = {0xA0, 11, 50};   /* aftertouch: ignored */
    CHECK(lpp_parse(m7, 3, &e) == LPP_NONE);
    uint8_t m8[] = {0xF8};
    CHECK(lpp_parse(m8, 1, &e) == LPP_NONE);

    /* LED frames: first flush sends every LED (in chunks), then only changes. */
    LppLeds l;
    lpp_leds_init(&l);
    int total = 0, chunks = 0, len;
    while ((len = lpp_flush(&l, b, sizeof b)) > 0) {
        CHECK(b[0] == 0xF0 && b[6] == 0x03 && b[len - 1] == 0xF7 && (len - 8) % 5 == 0);
        total += (len - 8) / 5;
        chunks++;
    }
    CHECK(total == 8 + 90 + 8);   /* 1-8, 10-99, 101-108 */
    CHECK(chunks >= 1);
    CHECK(lpp_flush(&l, b, sizeof b) == 0);
    lpp_set(&l, 11, 127, 0, 0);
    lpp_set(&l, 200, 1, 1, 1);   /* out of range: ignored */
    len = lpp_flush(&l, b, sizeof b);
    static const uint8_t red11[] = {0x03, 11, 127, 0, 0};
    CHECK(len == 8 + 5 && has(b, len, red11));
    lpp_set(&l, 11, 127, 0, 0);   /* same colour: nothing to send */
    CHECK(lpp_flush(&l, b, sizeof b) == 0);
    lpp_leds_resend(&l);
    total = 0;
    while ((len = lpp_flush(&l, b, sizeof b)) > 0) total += (len - 8) / 5;
    CHECK(total == 106);
    lpp_set(&l, 12, 300, -5, 64);   /* clamped to 0..127 */
    len = lpp_flush(&l, b, sizeof b);
    static const uint8_t c12[] = {0x03, 12, 127, 0, 64};
    CHECK(has(b, len, c12));

    /* Track view: mute row and meters. */
    static Seq s;
    seq_init(&s, sink, NULL);
    LpView v;
    lpview_init(&v);
    lpp_leds_init(&l);
    lpview_draw(&v, &s, &l);
    CHECK(l.want[11][0] == 127 && l.want[11][1] == 10);   /* T1 playing: red */
    CHECK(l.want[21][0] == 0 && l.want[21][1] == 0 && l.want[21][2] == 0);   /* no activity */
    LppEvent press = {LPP_PAD, 2, 0, 13, 1, 100};
    CHECK(lpview_press(&v, &s, &press) == 1 && s.track[2].mute);
    LppEvent rel = {LPP_PAD, 2, 0, 13, 0, 0};
    CHECK(lpview_press(&v, &s, &rel) == 0 && s.track[2].mute);
    LppEvent upper = {LPP_PAD, 2, 4, 53, 1, 100};
    CHECK(lpview_press(&v, &s, &upper) == 0);
    lpview_note(&v, 0, 127);
    lpview_note(&v, 2, 127);   /* muted track: meter hidden */
    lpview_note(&v, 1, 20);
    lpview_draw(&v, &s, &l);
    CHECK(l.want[13][0] == 20 && l.want[13][1] == 0);   /* T3 muted: dim red */
    CHECK(l.want[81][0] > 0);   /* T1 full height */
    CHECK(l.want[23][0] == 0);  /* T3 meter not shown while muted */
    CHECK(l.want[22][0] > 0 && l.want[32][0] == 0);   /* T2: one row */
    for (int f = 0; f < 3 * 7 + 1; f++) lpview_draw(&v, &s, &l);
    CHECK(l.want[21][0] == 0 && l.want[81][0] == 0);   /* fell back */
    CHECK(lpview_press(&v, &s, &press) == 1 && !s.track[2].mute);
    lpview_draw(&v, &s, &l);
    CHECK(l.want[13][0] == 120);   /* T3 playing again: yellow */

    if (fails) { fprintf(stderr, "test_lpp: %d failed\n", fails); return 1; }
    printf("test_lpp: OK\n");
    return 0;
}
