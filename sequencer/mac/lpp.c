#include "lpp.h"

#include <string.h>

static const uint8_t HDR[] = {0xF0, 0x00, 0x20, 0x29, 0x02, 0x0E};

int lpp_programmer(uint8_t *buf, int on) {
    memcpy(buf, HDR, sizeof HDR);
    buf[6] = 0x0E;
    buf[7] = on ? 1 : 0;
    buf[8] = 0xF7;
    return 9;
}

int lpp_parse(const uint8_t *msg, int len, LppEvent *ev) {
    memset(ev, 0, sizeof *ev);
    if (len < 3) return LPP_NONE;
    uint8_t st = msg[0] & 0xF0;
    int d1 = msg[1] & 0x7F, d2 = msg[2] & 0x7F;
    if (st == 0x90 || st == 0x80) {
        int row = d1 / 10, col = d1 % 10;
        if (row < 1 || row > 8 || col < 1 || col > 8) return LPP_NONE;
        ev->kind = LPP_PAD;
        ev->x = col - 1;
        ev->y = row - 1;
        ev->index = d1;
        ev->down = st == 0x90 && d2 > 0;
        ev->vel = ev->down ? d2 : 0;
        return LPP_PAD;
    }
    if (st == 0xB0) {
        ev->kind = LPP_BUTTON;
        ev->index = d1;
        ev->down = d2 > 0;
        ev->vel = d2;
        return LPP_BUTTON;
    }
    return LPP_NONE;
}

void lpp_leds_init(LppLeds *l) { memset(l, 0, sizeof *l); }
void lpp_leds_resend(LppLeds *l) { memset(l->known, 0, sizeof l->known); }
void lpp_clear(LppLeds *l) { memset(l->want, 0, sizeof l->want); }

static uint8_t c7(int v) { return (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v); }

void lpp_set(LppLeds *l, int index, int r, int g, int b) {
    if (index < 0 || index >= LPP_LEDS) return;
    l->want[index][0] = c7(r);
    l->want[index][1] = c7(g);
    l->want[index][2] = c7(b);
}

/* Programmer numbers that have an LED: the grid and the buttons around it. */
static int has_led(int i) {
    return (i >= 1 && i <= 8) || (i >= 10 && i <= 99) || (i >= 101 && i <= 108);
}

int lpp_flush(LppLeds *l, uint8_t *buf, int max) {
    int n = 0;
    if (max < (int)sizeof HDR + 2 + 5) return 0;
    memcpy(buf, HDR, sizeof HDR);
    n = sizeof HDR;
    buf[n++] = 0x03;
    int specs = 0;
    for (int i = 0; i < LPP_LEDS && n + 5 + 1 <= max && specs < 100; i++) {
        if (!has_led(i)) continue;
        if (l->known[i] && !memcmp(l->want[i], l->sent[i], 3)) continue;
        buf[n++] = 0x03;   /* RGB colour spec: type, index, R, G, B */
        buf[n++] = (uint8_t)i;
        buf[n++] = l->want[i][0];
        buf[n++] = l->want[i][1];
        buf[n++] = l->want[i][2];
        memcpy(l->sent[i], l->want[i], 3);
        l->known[i] = 1;
        specs++;
    }
    if (!specs) return 0;
    buf[n++] = 0xF7;
    return n;
}
