#include "lpview.h"

#include <string.h>

/* Track colours (R, G, B 0..127), the same order as the browser edition's
 * track strips: red, orange, yellow, green, cyan, blue, purple, pink. */
static const uint8_t COL[8][3] = {
    {127, 10, 10}, {127, 50, 0}, {120, 110, 0}, {10, 127, 20},
    {0, 110, 120}, {10, 40, 127}, {80, 20, 127}, {127, 20, 80},
};

#define FALL_FRAMES 3   /* at 50 frames a second: one row every 60 ms */

void lpview_init(LpView *v) { memset(v, 0, sizeof *v); }

void lpview_note(LpView *v, int t, int vel) {
    if (t < 0 || t >= 8 || vel <= 0) return;
    int h = 1 + vel * 6 / 127;   /* 1..7 rows */
    if (h > 7) h = 7;
    if (h > v->level[t]) { v->level[t] = (uint8_t)h; v->fall[t] = FALL_FRAMES; }
}

void lpview_draw(LpView *v, const Seq *s, LppLeds *l) {
    for (int t = 0; t < 8; t++) {
        int on = t < SEQ_TRACKS && seq_track_audible(s, t);
        const uint8_t *c = COL[t];
        if (t < SEQ_TRACKS && s->track[t].mute) lpp_set(l, lpp_pad_index(t, 0), 20, 0, 0);
        else if (on) lpp_set(l, lpp_pad_index(t, 0), c[0], c[1], c[2]);
        else lpp_set(l, lpp_pad_index(t, 0), c[0] / 8, c[1] / 8, c[2] / 8);   /* silent by solo */
        for (int y = 1; y < 8; y++) {
            int lit = on && y <= v->level[t];
            lpp_set(l, lpp_pad_index(t, y), lit ? c[0] / 2 : 0, lit ? c[1] / 2 : 0, lit ? c[2] / 2 : 0);
        }
        if (v->level[t] && --v->fall[t] == 0) { v->level[t]--; v->fall[t] = FALL_FRAMES; }
    }
}

int lpview_press(LpView *v, Seq *s, const LppEvent *e) {
    (void)v;
    if (e->kind != LPP_PAD || !e->down) return 0;
    if (e->y == 0 && e->x < SEQ_TRACKS) { seq_track_mute_toggle(s, e->x); return 1; }
    return 0;
}
