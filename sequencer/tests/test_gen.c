/* Tests for the newer generators (FOLLOW, ARP, TURING, MOTIF), the pattern
 * transforms, scale snapping, and evolution's anchor, probability drift and
 * density limits. Pure engine code: no SDL, no MIDI, no hardware. */
#include "../src/engine.h"
#include "../src/gen.h"
#include "../src/drum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int fails;
#define AMBIENT_HASH 0xbf8089b6u   /* the first-run ambient Roy tested on 2026-11-19 */
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static int hits(const Seq *s, int t) { return gen_hits(s, t); }

static void clear_and_set(Seq *s, int t, int i) {
    for (int k = 0; k < SEQ_STEPS; k++) s->track[t].step[k].on = 0;
    s->track[t].step[i].on = 1;
}

static int same_steps(const SeqStep *a, const SeqStep *b, int n) {
    for (int i = 0; i < n; i++)
        if (a[i].on != b[i].on || a[i].note != b[i].note || a[i].vel != b[i].vel || a[i].gate != b[i].gate ||
            a[i].prob != b[i].prob || a[i].lock != b[i].lock)
            return 0;
    return 1;
}

static void test_scale_helpers(void) {
    Seq s;
    seq_init(&s, NULL, NULL);
    for (int sc = 0; sc < scale_count(); sc++) {
        for (int root = 0; root < 12; root += 5) {
            seq_set_scale(&s, sc, root, 0);
            for (int n = 0; n < 128; n++) {
                int sn = gen_snap_note(&s, n);
                CHECK(seq_in_scale(&s, sn));
                CHECK(abs(sn - n) <= 2);             /* no scale here has a gap wider than 3 semitones */
                if (seq_in_scale(&s, n)) {
                    CHECK(sn == n);
                    CHECK(gen_degree_note(&s, gen_note_degree(&s, n)) == n);
                }
            }
        }
    }

    /* switching scale with snap leaves every note in the new scale */
    seq_init(&s, NULL, NULL);
    seq_load_demo(&s);
    s.track[0].step[5].note = 61;                    /* C#: not in C minor pentatonic */
    seq_set_scale(&s, 1, 2, 1);                      /* D major */
    for (int t = 0; t < SEQ_TRACKS; t++)
        for (int i = 0; i < SEQ_STEPS; i++) CHECK(seq_in_scale(&s, s.track[t].step[i].note));
    CHECK(s.scale == 1 && s.root == 2);

    /* without snap, notes are left alone */
    seq_init(&s, NULL, NULL);
    s.track[0].step[0].note = 61;
    seq_set_scale(&s, 1, 0, 0);
    CHECK(s.track[0].step[0].note == 61);
}

static void test_follow(void) {
    Seq s;
    seq_init(&s, NULL, NULL);
    seq_load_demo(&s);                               /* track 1: kick on 0, 4, 8, 12 */
    s.track[0].step[4].vel = 127;
    gen_set_type(&s, 2, GEN_FOLLOW);
    CHECK(s.track[2].gen.p[0] == 2);                 /* defaults to the track above */
    s.track[2].gen.p[0] = 1;                         /* follow track 1 */

    s.track[2].gen.p[1] = 0;                         /* SAME */
    gen_apply(&s, 2);
    for (int i = 0; i < 16; i++) CHECK(s.track[2].step[i].on == s.track[0].step[i].on);
    CHECK(s.track[2].step[4].vel == 127);            /* accents follow */

    s.track[2].gen.p[1] = 1;                         /* GAPS */
    gen_apply(&s, 2);
    for (int i = 0; i < 16; i++) CHECK(s.track[2].step[i].on == !s.track[0].step[i].on);

    s.track[2].gen.p[1] = 2;                         /* ECHO */
    gen_apply(&s, 2);
    for (int i = 0; i < 16; i++) CHECK(s.track[2].step[i].on == s.track[0].step[(i + 15) % 16].on);

    s.track[2].gen.p[1] = 3;                         /* HALF */
    gen_apply(&s, 2);
    CHECK(hits(&s, 2) == 2 && s.track[2].step[0].on && !s.track[2].step[4].on && s.track[2].step[8].on);

    /* ROOT pitch plus an interval: every hit is the lowest pool note moved up 4 degrees */
    s.track[2].gen.p[1] = 0; s.track[2].gen.p[2] = 7 + 4; s.track[2].gen.p[3] = 0;
    gen_apply(&s, 2);
    { uint8_t pool[64]; gen_pool(&s, 2, pool);
      for (int i = 0; i < 16; i++) if (s.track[2].step[i].on) CHECK(s.track[2].step[i].note == gen_step_note(&s, pool[0], 4)); }

    /* HARMONY: source pitch + interval, folded into the track's own range */
    s.track[2].gen.p[3] = 1;
    s.track[0].step[8].note = 40;
    gen_apply(&s, 2);
    { uint8_t pool[64]; int n = gen_pool(&s, 2, pool);
      for (int i = 0; i < 16; i++) {
          int nt = s.track[2].step[i].note;
          CHECK(seq_in_scale(&s, nt) && nt >= pool[0] && nt <= pool[n - 1]);
      } }

    /* the source's own length wraps (polymeter): source len 3 with a hit on 0 */
    seq_init(&s, NULL, NULL);
    s.track[1].len = 3; s.track[1].step[0].on = 1;
    gen_set_type(&s, 0, GEN_FOLLOW);                 /* track 1 follows track 2 */
    gen_apply(&s, 0);
    for (int i = 0; i < 16; i++) CHECK(s.track[0].step[i].on == (i % 3 == 0));

    /* KEEP leaves this track's notes alone */
    seq_init(&s, NULL, NULL);
    s.track[1].step[2].on = 1;
    for (int i = 0; i < 16; i++) s.track[0].step[i].note = 41;
    gen_set_type(&s, 0, GEN_FOLLOW); s.track[0].gen.p[3] = 2;
    gen_apply(&s, 0);
    for (int i = 0; i < 16; i++) CHECK(s.track[0].step[i].note == 41);
}

static void test_arp(void) {
    Seq s;
    seq_init(&s, NULL, NULL);
    seq_set_scale(&s, 1, 0, 0);                      /* C major */
    gen_set_type(&s, 2, GEN_ARP);
    GenSettings *g = &s.track[2].gen;
    g->base = 48; g->span = 2;
    g->p[0] = 0; g->p[1] = 0; g->p[2] = 1; g->p[3] = 1;   /* triad, up, 1 octave, every step */
    gen_apply(&s, 2);
    static const int up[3] = {48, 52, 55};
    for (int i = 0; i < 16; i++) { CHECK(s.track[2].step[i].on); CHECK(s.track[2].step[i].note == up[i % 3]); }

    g->p[1] = 1; gen_apply(&s, 2);                   /* down */
    for (int i = 0; i < 16; i++) CHECK(s.track[2].step[i].note == up[2 - i % 3]);

    g->p[1] = 2; gen_apply(&s, 2);                   /* up-down: 48 52 55 52 */
    static const int ud[4] = {48, 52, 55, 52};
    for (int i = 0; i < 16; i++) CHECK(s.track[2].step[i].note == ud[i % 4]);

    g->p[0] = 1; g->p[1] = 4; gen_apply(&s, 2);      /* seventh, inward: 48 59 52 55 */
    static const int in[4] = {48, 59, 52, 55};
    for (int i = 0; i < 16; i++) CHECK(s.track[2].step[i].note == in[i % 4]);

    g->p[0] = 0; g->p[1] = 0; g->p[2] = 2; gen_apply(&s, 2);   /* two octaves: 48 52 55 60 64 67 */
    CHECK(s.track[2].step[3].note == 60 && s.track[2].step[5].note == 67 && s.track[2].step[6].note == 48);

    g->p[2] = 1; g->p[3] = 4; gen_apply(&s, 2);      /* rate 1/4: hits on 0, 4, 8, 12 only */
    for (int i = 0; i < 16; i++) CHECK(s.track[2].step[i].on == (i % 4 == 0));

    g->p[3] = 1; g->p[1] = 3; gen_apply(&s, 2);      /* random order uses chord tones only */
    for (int i = 0; i < 16; i++) { int n = s.track[2].step[i].note; CHECK(n == 48 || n == 52 || n == 55); }

    /* octaves are capped by the track's range */
    g->span = 1; g->p[1] = 0; g->p[2] = 4; gen_apply(&s, 2);
    for (int i = 0; i < 16; i++) CHECK(s.track[2].step[i].note <= 60);
}

static void test_turing(void) {
    Seq s;
    seq_init(&s, NULL, NULL);
    gen_set_type(&s, 3, GEN_TURING);
    GenSettings *g = &s.track[3].gen;
    CHECK((g->state & 0xFFFF) != 0);
    g->p[0] = 0; g->p[1] = 10; g->p[3] = 4;          /* never changes, always on, loop of 4 */
    gen_apply(&s, 3);
    SeqStep first[SEQ_STEPS];
    memcpy(first, s.track[3].step, sizeof first);
    for (int i = 0; i < 16; i++) CHECK(s.track[3].step[i].note == s.track[3].step[i % 4].note);

    for (int k = 0; k < 10; k++) gen_roll(&s, 3);    /* CHANGE 0: rolling just goes round the loop */
    CHECK(same_steps(first, s.track[3].step, 16));

    g->p[0] = 10; g->p[3] = 16;                      /* 50% of bits flip each roll */
    gen_apply(&s, 3);
    memcpy(first, s.track[3].step, sizeof first);
    int changed = 0;
    for (int k = 0; k < 5; k++) { gen_roll(&s, 3); changed |= !same_steps(first, s.track[3].step, 16); }
    CHECK(changed);

    g->p[1] = 0; gen_apply(&s, 3);                   /* density 0: silent */
    CHECK(hits(&s, 3) == 0);

    /* small CHANGE drifts slowly: one roll at 5% flips few of 16 bits */
    g->p[0] = 1; g->p[1] = 10;
    int flips = 0;
    for (int k = 0; k < 200; k++) {
        uint32_t before = g->state & 0xFFFF;
        gen_roll(&s, 3);
        flips += __builtin_popcount(before ^ (g->state & 0xFFFF)) > 0;
    }
    CHECK(flips > 50 && flips < 190);   /* P(no flip in 16 bits) = 0.95^16 = 44% */
}

static void test_motif(void) {
    Seq s;
    seq_init(&s, NULL, NULL);
    gen_set_type(&s, 2, GEN_MOTIF);
    GenSettings *g = &s.track[2].gen;
    g->p[1] = 0;                                     /* no development: the motif just repeats */
    for (int cl = 2; cl <= 8; cl++) {
        g->p[0] = (uint8_t)cl;
        gen_apply(&s, 2);
        CHECK(s.track[2].step[0].on);
        for (int i = cl; i < 16; i++) {
            CHECK(s.track[2].step[i].on == s.track[2].step[i % cl].on);
            CHECK(s.track[2].step[i].note == s.track[2].step[i % cl].note);
        }
    }
    /* with full development, at least one repeat differs from the first cell */
    g->p[0] = 4; g->p[1] = 10; g->p[2] = 10;
    int developed = 0;
    for (int k = 0; k < 10 && !developed; k++) {
        gen_apply(&s, 2);
        for (int i = 4; i < 16; i++) developed |= s.track[2].step[i].note != s.track[2].step[i % 4].note;
    }
    CHECK(developed);
}

/* Every generator, across every scale, writes in-scale notes inside the pool. */
static void test_all_generators_in_range(void) {
    for (int sc = 0; sc < scale_count(); sc++) {
        for (int type = GEN_EUCLID; type < GEN_COUNT; type++) {
            Seq s;
            seq_init(&s, NULL, NULL);
            seq_load_demo(&s);
            seq_set_scale(&s, sc, 5, 1);
            gen_set_type(&s, 1, type);
            if (type == GEN_EUCLID) s.track[1].gen.p[2] = 2;   /* random pitches */
            uint8_t pool[64];
            int n = gen_pool(&s, 1, pool);
            for (int k = 0; k < 20; k++) {
                gen_roll(&s, 1);
                for (int i = 0; i < 16; i++) {
                    int nt = s.track[1].step[i].note;
                    if (type == GEN_FOLLOW && s.track[1].gen.p[3] == 2) continue;
                    CHECK(seq_in_scale(&s, nt));
                    CHECK(nt >= pool[0] && nt <= pool[n - 1] + 12);
                    if (!seq_in_scale(&s, nt)) { fprintf(stderr, "  gen %s scale %s note %d\n", gen_name(type), scale_name(sc), nt); return; }
                }
            }
        }
    }
    /* parameter text never overflows or crashes */
    for (int type = 0; type < GEN_COUNT; type++)
        for (int k = 0; k < gen_param_count(type); k++)
            for (int v = gen_param_min(type, k); v <= gen_param_max(type, k); v++) {
                char out[16];
                gen_param_text(type, k, v, out);
                CHECK(strlen(out) > 0 && strlen(out) < 16);
            }
}

static void test_transforms(void) {
    Seq s;
    seq_init(&s, NULL, NULL);
    seq_load_demo(&s);
    seq_set_scale(&s, s.scale, s.root, 1);           /* the demo lead has a D outside the pentatonic */
    SeqTrack *tr = &s.track[3];
    SeqStep orig[SEQ_STEPS];
    memcpy(orig, tr->step, sizeof orig);

    gen_transform(&s, 3, XF_REVERSE, 0);
    CHECK(tr->step[15].on == orig[0].on && tr->step[15].note == orig[0].note);
    gen_transform(&s, 3, XF_REVERSE, 0);
    CHECK(same_steps(orig, tr->step, 16));

    /* a locked step stays put while the others reverse around it */
    tr->step[7].lock = 1;
    memcpy(orig, tr->step, sizeof orig);
    gen_transform(&s, 3, XF_REVERSE, 0);
    CHECK(same_steps(&orig[7], &tr->step[7], 1));
    gen_transform(&s, 3, XF_REVERSE, 0);
    CHECK(same_steps(orig, tr->step, 16));
    tr->step[7].lock = 0;

    memcpy(orig, tr->step, sizeof orig);
    gen_transform(&s, 3, XF_SHIFT, 1);
    for (int i = 0; i < 16; i++) CHECK(tr->step[(i + 1) % 16].note == orig[i].note && tr->step[(i + 1) % 16].on == orig[i].on);
    gen_transform(&s, 3, XF_SHIFT, -1);
    CHECK(same_steps(orig, tr->step, 16));
    gen_transform(&s, 3, XF_SHIFT, 16);
    CHECK(same_steps(orig, tr->step, 16));

    gen_transform(&s, 3, XF_TRANSPOSE, 2);
    for (int i = 0; i < 16; i++) CHECK(gen_note_degree(&s, tr->step[i].note) == gen_note_degree(&s, orig[i].note) + 2);
    gen_transform(&s, 3, XF_TRANSPOSE, -2);
    CHECK(same_steps(orig, tr->step, 16));

    gen_transform(&s, 3, XF_INVERT, 0);
    int pivot = orig[0].note;                         /* step 0 is the first sounding note */
    CHECK(tr->step[0].note == pivot);
    for (int i = 0; i < 16; i++)
        CHECK(gen_note_degree(&s, tr->step[i].note) - gen_note_degree(&s, pivot) ==
              gen_note_degree(&s, pivot) - gen_note_degree(&s, orig[i].note));
    gen_transform(&s, 3, XF_INVERT, 0);
    CHECK(same_steps(orig, tr->step, 16));

    /* thin removes offbeats before downbeats */
    seq_init(&s, NULL, NULL);
    for (int i = 0; i < 16; i++) s.track[0].step[i].on = 1;
    gen_transform(&s, 0, XF_THIN, 8);
    CHECK(hits(&s, 0) == 8);
    for (int i = 0; i < 16; i += 2) CHECK(s.track[0].step[i].on);
    gen_transform(&s, 0, XF_THIN, 100);
    CHECK(hits(&s, 0) == 0);

    /* fill borrows a neighbour's note */
    seq_init(&s, NULL, NULL);
    s.track[0].step[0].on = 1; s.track[0].step[0].note = 43;
    for (int i = 1; i < 16; i++) s.track[0].step[i].note = 30;
    gen_transform(&s, 0, XF_FILL, 3);
    CHECK(hits(&s, 0) == 4);
    for (int i = 0; i < 16; i++) if (s.track[0].step[i].on) CHECK(s.track[0].step[i].note == 43);

    /* humanize stays within +/- amount and leaves locks alone */
    seq_init(&s, NULL, NULL);
    s.track[0].step[3].lock = 1; s.track[0].step[3].vel = 64;
    gen_transform(&s, 0, XF_HUMANIZE, 10);
    for (int i = 0; i < 16; i++) CHECK(abs(s.track[0].step[i].vel - 100) <= 10 || i == 3);
    CHECK(s.track[0].step[3].vel == 64);
    memcpy(orig, s.track[0].step, sizeof orig);
    gen_transform(&s, 0, XF_HUMANIZE, 0);
    CHECK(same_steps(orig, s.track[0].step, 16));

    /* no transform touches steps beyond the track's length */
    seq_init(&s, NULL, NULL);
    s.track[0].len = 5;
    s.track[0].step[10].on = 1; s.track[0].step[10].note = 50;
    for (int op = 0; op < XF_COUNT; op++) gen_transform(&s, 0, op, 3);
    CHECK(s.track[0].step[10].on && s.track[0].step[10].note == 50);
    CHECK(strcmp(gen_xform_name(XF_FILL), "FILL") == 0);
}

static void test_evolution(void) {
    Seq s;
    /* pull 100 with nothing else enabled returns to the anchor in one bar */
    seq_init(&s, NULL, NULL);
    seq_load_demo(&s);
    gen_set_anchor(&s, 3);
    SeqStep orig[SEQ_STEPS];
    memcpy(orig, s.track[3].step, sizeof orig);
    gen_transform(&s, 3, XF_REVERSE, 0);
    gen_transform(&s, 3, XF_TRANSPOSE, 3);
    s.track[3].evo = (EvolveSettings){1, 0, 0, 100, 0, 0};
    gen_evolve_bar(&s, 3);
    CHECK(same_steps(orig, s.track[3].step, 16));

    /* pull 0 leaves it wherever it went */
    gen_transform(&s, 3, XF_TRANSPOSE, 3);
    s.track[3].evo.pull = 0;
    gen_evolve_bar(&s, 3);
    CHECK(!same_steps(orig, s.track[3].step, 16));

    /* with mutation and pull together, the pattern stays near the anchor */
    seq_init(&s, NULL, NULL);
    seq_load_demo(&s);
    gen_set_anchor(&s, 3);
    s.track[3].evo = (EvolveSettings){1, 20, EVO_PITCH | EVO_RHYTHM, 50, 0, 0};
    int total = 0;
    for (int bar = 0; bar < 200; bar++) {
        gen_evolve_bar(&s, 3);
        int diff = 0;
        for (int i = 0; i < 16; i++) diff += s.track[3].step[i].on != s.track[3].anchor[i].on || s.track[3].step[i].note != s.track[3].anchor[i].note;
        total += diff;
    }
    CHECK(total / 200 <= 6);                          /* drifts, but is held near home */
    gen_clear_anchor(&s, 3);
    CHECK(!s.track[3].has_anchor);

    /* density limits hold no matter how hard rhythm mutates */
    seq_init(&s, NULL, NULL);
    seq_load_demo(&s);
    s.track[2].evo = (EvolveSettings){1, 100, EVO_RHYTHM, 0, 4, 6};
    for (int bar = 0; bar < 300; bar++) {
        gen_evolve_bar(&s, 2);
        int h = hits(&s, 2);
        CHECK(h >= 4 && h <= 6);
        if (h < 4 || h > 6) break;
    }
    /* min above what's possible with locks stops at what it can do */
    seq_init(&s, NULL, NULL);
    s.track[0].len = 4;
    for (int i = 0; i < 4; i++) s.track[0].step[i].lock = 1;
    s.track[0].evo = (EvolveSettings){1, 100, EVO_RHYTHM, 0, 3, 0};
    gen_evolve_bar(&s, 0);
    CHECK(hits(&s, 0) == 0);

    /* probability drift stays within 10..100 and changes something */
    seq_init(&s, NULL, NULL);
    s.track[1].evo = (EvolveSettings){1, 100, EVO_PROB, 0, 0, 0};
    int moved = 0;
    for (int bar = 0; bar < 100; bar++) {
        gen_evolve_bar(&s, 1);
        for (int i = 0; i < 16; i++) {
            CHECK(s.track[1].step[i].prob >= 10 && s.track[1].step[i].prob <= 100);
            moved |= s.track[1].step[i].prob != 100;
        }
    }
    CHECK(moved);

    /* locks survive all of it, including the anchor pull and rotate */
    seq_init(&s, NULL, NULL);
    seq_load_demo(&s);
    gen_set_anchor(&s, 0);
    s.track[0].step[5] = (SeqStep){1, 40, 77, 33, 66, 1, 0, 0, {0}, 0, 0};
    s.track[0].evo = (EvolveSettings){1, 100, EVO_ALL, 100, 2, 8};
    gen_set_type(&s, 0, GEN_TURING);
    for (int bar = 0; bar < 50; bar++) {
        gen_evolve_bar(&s, 0);
        const SeqStep *st = &s.track[0].step[5];
        CHECK(st->on == 1 && st->note == 40 && st->vel == 77 && st->gate == 33 && st->prob == 66 && st->lock);
    }

    /* rotate now works with locked steps (it rotates around them) */
    seq_init(&s, NULL, NULL);
    s.track[0].step[0].on = 1; s.track[0].step[0].lock = 1;
    s.track[0].step[1].on = 1;
    s.track[0].evo = (EvolveSettings){1, 100, EVO_ROTATE, 0, 0, 0};
    gen_evolve_bar(&s, 0);
    CHECK(s.track[0].step[0].on && !s.track[0].step[1].on && hits(&s, 0) == 2);
}

static void test_save_load(void) {
    Seq a, b;
    seq_init(&a, NULL, NULL);
    seq_load_demo(&a);
    gen_set_type(&a, 3, GEN_TURING);
    a.track[3].gen.state = 0xBEEF;
    gen_set_type(&a, 2, GEN_FOLLOW);
    a.track[2].gen.p[0] = 1; a.track[2].gen.p[2] = 10;
    a.track[1].evo = (EvolveSettings){2, 30, EVO_PROB | EVO_PITCH, 40, 3, 9};
    gen_set_anchor(&a, 1);
    a.track[1].anchor[6].note = 70;
    FILE *f = tmpfile();
    seq_save(&a, f); rewind(f);
    seq_init(&b, NULL, NULL);
    CHECK(seq_load(&b, f) == 0);
    fclose(f);
    CHECK(b.track[3].gen.type == GEN_TURING && b.track[3].gen.state == 0xBEEF);
    CHECK(b.track[2].gen.type == GEN_FOLLOW && b.track[2].gen.p[0] == 1 && b.track[2].gen.p[2] == 10);
    CHECK(b.track[1].evo.kinds == (EVO_PROB | EVO_PITCH) && b.track[1].evo.pull == 40);
    CHECK(b.track[1].evo.min_hits == 3 && b.track[1].evo.max_hits == 9);
    CHECK(b.track[1].has_anchor && b.track[1].anchor[6].note == 70);
    CHECK(!b.track[0].has_anchor);
    /* the restored TURING register gives the same pattern */
    gen_apply(&a, 3); gen_apply(&b, 3);
    CHECK(same_steps(a.track[3].step, b.track[3].step, 16));

    /* a file from before these features loads with neutral defaults */
    f = tmpfile();
    fputs("seq4h 1\nbpm 100\ne 0 2 30 3\ns 0 0 1 36 100 50 100 0\n", f);
    rewind(f);
    seq_init(&b, NULL, NULL);
    CHECK(seq_load(&b, f) == 0);
    fclose(f);
    CHECK(b.track[0].evo.every == 2 && b.track[0].evo.pull == 0 && b.track[0].evo.max_hits == 0);
    CHECK(!b.track[0].has_anchor);
}


typedef struct { int on[16]; uint32_t *now; } Count;
static void count_notes(void *ctx, const uint8_t *m, int n) {
    Count *c = ctx; (void)n;
    if ((m[0] & 0xF0) == 0x90) c->on[m[0] & 0x0F]++;
}

static void test_long_patterns(void) {
    Seq s;
    Count c;
    memset(&c, 0, sizeof c);
    seq_init(&s, count_notes, &c);
    CHECK(s.track[0].len == SEQ_DEFAULT_LEN && SEQ_STEPS == 32);
    seq_track_len(&s, 0, 100);
    CHECK(s.track[0].len == 32);
    s.track[0].step[31].on = 1;                       /* only the last of 32 steps */
    seq_start(&s);
    for (int i = 0; i < 384 * 4; i++) seq_tick(&s);   /* 4 bars = two passes of 32 steps */
    CHECK(c.on[0] == 2);

    gen_set_type(&s, 1, GEN_EUCLID);
    s.track[1].len = 32; s.track[1].gen.p[0] = 12; s.track[1].gen.p[2] = 0;
    gen_apply(&s, 1);
    CHECK(hits(&s, 1) == 12);

    gen_set_type(&s, 2, GEN_TURING);
    s.track[2].len = 32; s.track[2].gen.p[0] = 0; s.track[2].gen.p[1] = 10; s.track[2].gen.p[3] = 32;
    gen_apply(&s, 2);
    SeqStep first[SEQ_STEPS];
    memcpy(first, s.track[2].step, sizeof first);
    gen_roll(&s, 2);                                  /* a 32-bit loop with CHANGE 0 is stable too */
    CHECK(same_steps(first, s.track[2].step, 32));

    /* cellular uses the track length as its world: centre of 32 is 16 */
    gen_set_type(&s, 3, GEN_CELLULAR);
    s.track[3].len = 32; s.track[3].gen.p[1] = 0; s.track[3].gen.p[2] = 0;
    gen_apply(&s, 3);
    for (int i = 0; i < 32; i++) CHECK(s.track[3].step[i].on == (i == 16));
}

static void test_slots_and_chain(void) {
    Seq s;
    seq_init(&s, NULL, NULL);
    CHECK(seq_slot_recall(&s, 0, 3) == -1);           /* empty */
    s.track[0].step[0].on = 1; s.track[0].len = 8;
    seq_slot_store(&s, 0, 0);
    clear_and_set(&s, 0, 4);                          /* a different pattern in slot 1 */
    s.track[0].len = 12;
    seq_slot_store(&s, 0, 1);
    CHECK(seq_slot_recall(&s, 0, 0) == 0);
    CHECK(s.track[0].step[0].on && !s.track[0].step[4].on && s.track[0].len == 8 && s.track[0].cur_slot == 0);

    /* jump chain 0,1 every 2 bars, driven by the clock */
    uint8_t seq01[2] = {0, 1};
    seq_chain_set(&s, 0, seq01, 2, 2, 0);
    seq_start(&s);
    for (int i = 0; i < 384 + 1; i++) seq_tick(&s);  /* bar 1: no change yet */
    CHECK(s.track[0].cur_slot == 0 && s.track[0].len == 8);
    for (int i = 0; i < 384; i++) seq_tick(&s);      /* bar 2: link changes */
    CHECK(s.track[0].cur_slot == 1 && s.track[0].len == 12 && s.track[0].step[4].on && !s.track[0].step[0].on);
    for (int i = 0; i < 384 * 2; i++) seq_tick(&s);  /* bar 4: back to slot 0 */
    CHECK(s.track[0].cur_slot == 0 && s.track[0].len == 8);

    /* morph chain: moves step by step and arrives */
    seq_init(&s, NULL, NULL);
    for (int i = 0; i < 16; i++) { s.track[1].step[i].on = 0; s.track[1].step[i].note = 48; }
    seq_slot_store(&s, 1, 0);
    for (int i = 0; i < 16; i++) { s.track[1].step[i].on = 1; s.track[1].step[i].note = 55; }
    seq_slot_store(&s, 1, 1);
    seq_chain_set(&s, 1, seq01, 2, 16, 30);           /* starts on slot 0, heads for 1 at bar 16 */
    CHECK(hits(&s, 1) == 0);
    for (uint32_t bar = 1; bar < 16; bar++) seq_chain_bar(&s, 1, bar);
    CHECK(hits(&s, 1) == 0);                          /* morphing towards slot 0, already there */
    seq_chain_bar(&s, 1, 16);
    int h1 = hits(&s, 1);
    CHECK(h1 > 0 && h1 < 16);                         /* partway */
    for (uint32_t bar = 17; bar < 31; bar++) seq_chain_bar(&s, 1, bar);
    CHECK(same_steps(s.track[1].step, s.track[1].slot[1].step, 16));

    /* locks are kept through morphing */
    seq_init(&s, NULL, NULL);
    seq_slot_store(&s, 0, 0);
    s.track[0].step[2] = (SeqStep){1, 70, 90, 50, 100, 1, 0, 0, {0}, 0, 0};
    uint8_t one[1] = {0};
    seq_chain_set(&s, 0, one, 1, 1, 100);
    s.track[0].step[2] = (SeqStep){1, 70, 90, 50, 100, 1, 0, 0, {0}, 0, 0};
    for (uint32_t bar = 1; bar < 5; bar++) seq_chain_bar(&s, 0, bar);
    CHECK(s.track[0].step[2].note == 70 && s.track[0].step[2].lock);

    /* save/load keeps slots, chain and style */
    Seq a, b;
    seq_init(&a, NULL, NULL);
    a.style = STYLE_TECHNO;
    a.track[2].step[5].on = 1; a.track[2].step[5].note = 61; a.track[2].len = 20;
    seq_slot_store(&a, 2, 6);
    uint8_t chain[3] = {6, 2, 6};
    a.track[2].slot[2] = a.track[2].slot[6];
    seq_chain_set(&a, 2, chain, 3, 8, 40);
    FILE *f = tmpfile();
    seq_save(&a, f); rewind(f);
    seq_init(&b, NULL, NULL);
    CHECK(seq_load(&b, f) == 0);
    fclose(f);
    CHECK(b.style == STYLE_TECHNO);
    CHECK(b.track[2].slot[6].used && b.track[2].slot[6].len == 20 && b.track[2].slot[6].step[5].note == 61);
    CHECK(!b.track[2].slot[0].used && b.track[2].slot[2].used);
    CHECK(b.track[2].chain_len == 3 && b.track[2].chain[0] == 6 && b.track[2].chain[1] == 2 && b.track[2].chain[2] == 6);
    CHECK(b.track[2].chain_bars == 8 && b.track[2].chain_morph == 40 && b.track[2].cur_slot == 6);
}

static void test_slot_names(void) {
    Seq a, b;
    char nm[SEQ_SLOT_NAME + 1];
    seq_init(&a, NULL, NULL);
    seq_slot_name(&a, 1, 2, nm);
    CHECK(!strcmp(nm, "SLOT 3"));                         /* default name */
    seq_slot_set_name(&a, 1, 2, "drone a!xyz");           /* upper case, odd characters to spaces, 8 max */
    seq_slot_name(&a, 1, 2, nm);
    CHECK(!strcmp(nm, "DRONE A"));                        /* "DRONE A " trimmed */
    seq_slot_set_name(&a, 1, 3, "SLOT 4   ");             /* the default is stored as "" */
    CHECK(a.track[1].slot[3].name[0] == 0);
    seq_slot_set_name(&a, 0, 0, "  -9");
    seq_slot_set_name(&a, 0, 7, "EMPTY OK");              /* an empty slot can carry a name */

    /* copy takes pattern and name; an empty source copies nothing */
    a.track[1].step[3].on = 1; a.track[1].step[3].note = 50; a.track[1].len = 24;
    seq_slot_store(&a, 1, 2);
    CHECK(seq_slot_copy(&a, 1, 2, 5) == 0);
    CHECK(a.track[1].slot[5].used && a.track[1].slot[5].len == 24 && a.track[1].slot[5].step[3].note == 50);
    CHECK(!strcmp(a.track[1].slot[5].name, "DRONE A"));
    CHECK(seq_slot_copy(&a, 1, 6, 5) == -1 && a.track[1].slot[5].used);

    /* names survive save/load; spaces are kept */
    FILE *f = tmpfile();
    seq_save(&a, f); rewind(f);
    seq_init(&b, NULL, NULL);
    CHECK(seq_load(&b, f) == 0);
    fclose(f);
    CHECK(!strcmp(b.track[1].slot[2].name, "DRONE A") && !strcmp(b.track[1].slot[5].name, "DRONE A"));
    CHECK(!strcmp(b.track[0].slot[0].name, "  -9") && !strcmp(b.track[0].slot[7].name, "EMPTY OK"));
    CHECK(!b.track[0].slot[7].used && b.track[1].slot[5].used && b.track[1].slot[3].name[0] == 0);

    /* clear empties the slot and resets its name */
    seq_slot_clear(&b, 1, 5);
    CHECK(!b.track[1].slot[5].used && b.track[1].slot[5].name[0] == 0);
    CHECK(seq_slot_recall(&b, 1, 5) == -1);

    /* a file from before slot names loads, with default names */
    const char *old = "seq4h 1\nbpm 90\nsl 0 1 16\nss 0 1 0 1 60 100 50 100 0\n";
    f = tmpfile();
    fputs(old, f); rewind(f);
    seq_init(&b, NULL, NULL);
    CHECK(seq_load(&b, f) == 0);
    fclose(f);
    seq_slot_name(&b, 0, 1, nm);
    CHECK(b.bpm == 90 && b.track[0].slot[1].used && !strcmp(nm, "SLOT 2"));
}

static void test_hold(void) {
    /* hold 3 at gate 50%: note off 3.5 steps (84 ticks) after note on */
    Seq s;
    seq_init(&s, NULL, NULL);
    s.track[0].step[0].on = 1; s.track[0].step[0].gate = 50;
    seq_step_hold(&s, 0, 0, 3);
    CHECK(s.track[0].step[0].hold == 3);
    seq_step_hold(&s, 0, 0, 100);
    CHECK(s.track[0].step[0].hold == SEQ_MAX_HOLD);
    seq_step_hold(&s, 0, 0, -100);
    seq_step_hold(&s, 0, 0, 3);
    Count c; memset(&c, 0, sizeof c);
    s.send = count_notes; s.ctx = &c;
    seq_start(&s);
    int off_tick = -1;
    for (int i = 0; i < 200 && off_tick < 0; i++) {
        seq_tick(&s);
        if (s.track[0].sounding < 0 && c.on[0] == 1) off_tick = (int)s.tick - 1;
    }
    CHECK(off_tick == 84);

    /* a later note on the same track cuts the hold short */
    seq_init(&s, NULL, NULL);
    s.track[0].step[0].on = 1; s.track[0].step[0].hold = 10;
    s.track[0].step[2].on = 1; s.track[0].step[2].note = 40;
    seq_start(&s);
    for (int i = 0; i < 49; i++) seq_tick(&s);
    CHECK(s.track[0].sounding == 40);

    /* hold survives save/load, slots and anchors */
    Seq a, b;
    seq_init(&a, NULL, NULL);
    a.track[1].step[4].hold = 9;
    seq_slot_store(&a, 1, 2);
    gen_set_anchor(&a, 1);
    a.track[1].step[4].hold = 5;
    FILE *f = tmpfile();
    seq_save(&a, f); rewind(f);
    seq_init(&b, NULL, NULL);
    CHECK(seq_load(&b, f) == 0);
    fclose(f);
    CHECK(b.track[1].step[4].hold == 5 && b.track[1].slot[2].step[4].hold == 9 && b.track[1].anchor[4].hold == 9);
    CHECK(b.track[1].step[3].hold == 0);
}

/* Note-on times (ticks) of track 0, from a seq_tick run. */
typedef struct { int n; uint32_t at[64]; uint8_t note[64]; const Seq *s; } OnLog;
static void log_ons(void *ctx, const uint8_t *m, int n) {
    OnLog *l = ctx; (void)n;
    if ((m[0] & 0xF0) == 0x90 && (m[0] & 0x0F) == 0 && l->n < 64) { l->at[l->n] = l->s->tick; l->note[l->n++] = m[1]; }
}

static void run_ons(Seq *s, OnLog *l, int ticks) {
    memset(l, 0, sizeof *l);
    l->s = s; s->send = log_ons; s->ctx = l;
    for (int t = 1; t < SEQ_TRACKS; t++) s->track[t].mute = 1;
    seq_start(s);
    for (int i = 0; i < ticks; i++) seq_tick(s);
}

static void test_nudge(void) {
    Seq s; OnLog l;
    /* range clamp */
    seq_init(&s, NULL, NULL);
    seq_step_nudge(&s, 0, 0, 100);
    CHECK(s.track[0].step[0].nudge == SEQ_MAX_NUDGE);
    seq_step_nudge(&s, 0, 0, -100);
    CHECK(s.track[0].step[0].nudge == -SEQ_MAX_NUDGE);

    /* late and early notes on a 16-step track: step 4 late by 5, step 8 early by 7.
     * Step 0 early by 3 plays at Start the first time, then 3 ticks before
     * each bar line. */
    seq_init(&s, NULL, NULL);
    for (int i = 0; i < SEQ_STEPS; i++) s.track[0].step[i].on = 0;
    s.track[0].len = 16;
    s.track[0].step[0] = (SeqStep){1, 60, 100, 50, 100, 0, 0, -3, {0}, 0, 0};
    s.track[0].step[4] = (SeqStep){1, 62, 100, 50, 100, 0, 0, 5, {0}, 0, 0};
    s.track[0].step[8] = (SeqStep){1, 64, 100, 50, 100, 0, 0, -7, {0}, 0, 0};
    run_ons(&s, &l, 2 * 384);
    CHECK(l.n == 7 && l.at[6] == 2 * 384 - 3);   /* bar 3's step 0, early */
    CHECK(l.at[0] == 0 && l.note[0] == 60);
    CHECK(l.at[1] == 4 * 24 + 5 && l.note[1] == 62);
    CHECK(l.at[2] == 8 * 24 - 7 && l.note[2] == 64);
    CHECK(l.at[3] == 384 - 3 && l.note[3] == 60);
    CHECK(l.at[4] == 384 + 4 * 24 + 5);
    CHECK(l.at[5] == 384 + 8 * 24 - 7);

    /* the offset adds to swing: an odd step with swing 6 and offset -11 plays 5 early */
    seq_init(&s, NULL, NULL);
    for (int i = 0; i < SEQ_STEPS; i++) s.track[0].step[i].on = 0;
    s.track[0].len = 16; s.swing = 6;
    s.track[0].step[3] = (SeqStep){1, 60, 100, 50, 100, 0, 0, -11, {0}, 0, 0};
    s.track[0].step[5] = (SeqStep){1, 62, 100, 50, 100, 0, 0, 11, {0}, 0, 0};   /* swing 6 + 11 = 17 late */
    run_ons(&s, &l, 384);
    CHECK(l.n == 2 && l.at[0] == 3 * 24 - 5 && l.at[1] == 5 * 24 + 17);

    /* two steps due on the same tick both play (late step 1 with swing 12, early step 2) */
    seq_init(&s, NULL, NULL);
    for (int i = 0; i < SEQ_STEPS; i++) s.track[0].step[i].on = 0;
    s.track[0].len = 16; s.swing = 12;
    s.track[0].step[1] = (SeqStep){1, 60, 100, 50, 100, 0, 0, 11, {0}, 0, 0};    /* 24 + 23 = 47 */
    s.track[0].step[2] = (SeqStep){1, 62, 100, 50, 100, 0, 0, -1, {0}, 0, 0};    /* 48 - 1 = 47 */
    run_ons(&s, &l, 100);
    CHECK(l.n == 2 && l.at[0] == 47 && l.at[1] == 47 && l.note[1] == 62);

    /* gate counts from where the note really starts */
    seq_init(&s, NULL, NULL);
    for (int i = 0; i < SEQ_STEPS; i++) s.track[0].step[i].on = 0;
    s.track[0].step[2] = (SeqStep){1, 60, 100, 50, 100, 0, 0, 4, {0}, 0, 0};
    run_ons(&s, &l, 2 * 24 + 4 + 12);   /* ticks 0..63: the note starts at 52 */
    CHECK(l.n == 1 && l.at[0] == 52 && s.track[0].sounding == 60);
    seq_tick(&s);   /* tick 64: 12 ticks (50% of a step) after the note started */
    CHECK(s.track[0].sounding < 0);

    /* no offsets: playback is unchanged (every step on the grid) */
    seq_init(&s, NULL, NULL);
    for (int i = 0; i < SEQ_STEPS; i++) s.track[0].step[i].on = 0;
    s.track[0].len = 16;
    for (int i = 0; i < 16; i += 2) s.track[0].step[i].on = 1;
    run_ons(&s, &l, 384);
    CHECK(l.n == 8);
    for (int k = 0; k < l.n; k++) CHECK(l.at[k] == (uint32_t)k * 48);

    /* offsets survive save/load, slots and anchors; old files load with none */
    Seq a, b;
    seq_init(&a, NULL, NULL);
    a.track[2].step[6].nudge = -4;
    seq_slot_store(&a, 2, 1);
    gen_set_anchor(&a, 2);
    a.track[2].step[6].nudge = 9;
    FILE *f = tmpfile();
    seq_save(&a, f); rewind(f);
    seq_init(&b, NULL, NULL);
    CHECK(seq_load(&b, f) == 0);
    fclose(f);
    CHECK(b.track[2].step[6].nudge == 9 && b.track[2].slot[1].step[6].nudge == -4 && b.track[2].anchor[6].nudge == -4);
    CHECK(b.track[2].step[5].nudge == 0);
    f = tmpfile();
    fputs("seq4h 1\ns 0 3 1 60 100 50 100 0\no 0 3 99\n", f); rewind(f);   /* out of range: clamped */
    seq_init(&b, NULL, NULL);
    CHECK(seq_load(&b, f) == 0);
    fclose(f);
    CHECK(b.track[0].step[3].nudge == SEQ_MAX_NUDGE);
}

/* Hats on every 1/16 of track 0, 16 steps, for the shuffle tests. */
static void hats(Seq *s) {
    seq_init(s, NULL, NULL);
    s->track[0].len = 16;
    for (int i = 0; i < SEQ_STEPS; i++) s->track[0].step[i] = (SeqStep){i < 16, 60, 100, 20, 100, 0, 0, 0, {0}, 0, 0};
}

/* Run `bars` bars and check every 1/16 played exactly once, with its offset
 * (from the nearest grid line) in [lo, hi] and, if `offgrid`, never within
 * SEQ_OFFGRID_MIN of the grid. Returns how many different offsets were heard. */
static int check_shuffled(Seq *s, int bars, int lo, int hi, int offgrid) {
    static uint32_t at[1024];
    int n = 0;
    OnLog l;
    for (int t = 1; t < SEQ_TRACKS; t++) s->track[t].mute = 1;
    memset(&l, 0, sizeof l); l.s = s; s->send = log_ons; s->ctx = &l;
    seq_start(s);
    for (int i = 0; i < bars * 384; i++) {
        seq_tick(s);
        if (l.n) { for (int k = 0; k < l.n && n < 1024; k++) at[n++] = l.at[k]; l.n = 0; }
    }
    CHECK(n == bars * 16 || (n == bars * 16 + 1));   /* +1: the next bar's step 1 may already have played early */
    int seen[2 * SEQ_MAX_NUDGE + 1] = {0}, distinct = 0;
    int got[1024] = {0};
    for (int k = 0; k < n; k++) {
        int g = (int)((at[k] + 12) / 24), off = (int)at[k] - g * 24;
        if (k == 0 && at[k] == 0) off = lo > 0 ? lo : off;   /* an early first step plays at Start */
        else {
            CHECK(off >= lo && off <= hi);
            if (offgrid) CHECK(off <= -SEQ_OFFGRID_MIN || off >= SEQ_OFFGRID_MIN);
        }
        if (g < 1024) got[g]++;
        if (off >= -SEQ_MAX_NUDGE && off <= SEQ_MAX_NUDGE && !seen[off + SEQ_MAX_NUDGE]++) distinct++;
    }
    for (int g = 0; g < bars * 16; g++) CHECK(got[g] == 1);
    return distinct;
}

static void test_shuffle(void) {
    Seq s;
    /* live shuffle up to 5 ticks: every hat plays once per pass, within +/-5, and it varies */
    hats(&s);
    seq_track_shuffle(&s, 0, 5);
    CHECK(s.track[0].shuffle == 5);
    CHECK(check_shuffled(&s, 8, -5, 5, 0) >= 6);
    CHECK(s.track[0].step[3].nudge == 0);   /* the pattern itself is unchanged */

    /* the most, with NEVER ON GRID: nothing on (or within 1 tick of) the grid */
    hats(&s);
    seq_track_shuffle(&s, 0, 100);
    CHECK(s.track[0].shuffle == SEQ_MAX_NUDGE);
    seq_track_offgrid(&s, 0, 1);
    CHECK(check_shuffled(&s, 8, -SEQ_MAX_NUDGE, SEQ_MAX_NUDGE, 1) >= 12);

    /* NEVER ON GRID alone pushes on-grid notes 2 ticks off, and leaves offset ones alone */
    hats(&s);
    seq_track_offgrid(&s, 0, 1);
    check_shuffled(&s, 2, -SEQ_OFFGRID_MIN, SEQ_OFFGRID_MIN, 1);
    hats(&s);
    for (int i = 0; i < 16; i++) s.track[0].step[i].nudge = 6;
    seq_track_offgrid(&s, 0, 1);
    CHECK(check_shuffled(&s, 2, 6, 6, 1) == 1);

    /* shuffle around a step's own offset, with swing; still once per pass */
    hats(&s);
    s.swing = 6;
    for (int i = 0; i < 16; i++) s.track[0].step[i].nudge = (int8_t)(i % 2 ? -6 : 0);   /* cancel the swing on odd steps */
    seq_track_shuffle(&s, 0, 3);
    CHECK(check_shuffled(&s, 4, -3, 3, 0) >= 4);

    /* SPREAD: every note a different offset, none on the grid; locked notes kept */
    hats(&s);
    s.track[0].step[5].lock = 1; s.track[0].step[5].nudge = 0;
    gen_transform(&s, 0, XF_SPREAD, 0);
    {
        int seen[2 * SEQ_MAX_NUDGE + 1] = {0};
        for (int i = 0; i < 16; i++) {
            int v = s.track[0].step[i].nudge;
            if (i == 5) { CHECK(v == 0); continue; }
            CHECK(v >= -SEQ_MAX_NUDGE && v <= SEQ_MAX_NUDGE && (v <= -SEQ_OFFGRID_MIN || v >= SEQ_OFFGRID_MIN));
            CHECK(seen[v + SEQ_MAX_NUDGE]++ == 0);
        }
    }
    /* a small range repeats offsets only once all of them are used */
    hats(&s);
    gen_transform(&s, 0, XF_SPREAD, 4);   /* -4..-2, 2..4: six offsets */
    {
        int seen[2 * SEQ_MAX_NUDGE + 1] = {0};
        for (int i = 0; i < 16; i++) {
            int v = s.track[0].step[i].nudge;
            CHECK(v >= -4 && v <= 4 && (v <= -2 || v >= 2));
            seen[v + SEQ_MAX_NUDGE]++;
        }
        for (int v = -4; v <= 4; v++) if (v <= -2 || v >= 2) CHECK(seen[v + SEQ_MAX_NUDGE] >= 2);
    }
    gen_transform(&s, 0, XF_GRID, 0);
    for (int i = 0; i < 16; i++) CHECK(s.track[0].step[i].nudge == 0);

    /* EVO OFFSET drifts offsets within range; with NEVER ON GRID they stay off it */
    hats(&s);
    s.track[0].evo = (EvolveSettings){.every = 1, .amount = 100, .kinds = EVO_OFFSET};
    s.track[0].offgrid = 1;
    gen_transform(&s, 0, XF_SPREAD, 0);
    SeqStep before[SEQ_STEPS];
    memcpy(before, s.track[0].step, sizeof before);
    for (int b = 0; b < 30; b++) {
        gen_evolve_bar(&s, 0);
        for (int i = 0; i < 16; i++) {
            int v = s.track[0].step[i].nudge;
            CHECK(v >= -SEQ_MAX_NUDGE && v <= SEQ_MAX_NUDGE && (v <= -SEQ_OFFGRID_MIN || v >= SEQ_OFFGRID_MIN));
            CHECK(s.track[0].step[i].on && s.track[0].step[i].note == 60);   /* only offsets change */
        }
    }
    { int changed = 0; for (int i = 0; i < 16; i++) changed += s.track[0].step[i].nudge != before[i].nudge; CHECK(changed >= 8); }

    /* shuffle settings survive save/load; files without them load with none */
    Seq a, b;
    seq_init(&a, NULL, NULL);
    seq_track_shuffle(&a, 3, 7);
    seq_track_offgrid(&a, 3, 1);
    FILE *f = tmpfile();
    seq_save(&a, f); rewind(f);
    seq_init(&b, NULL, NULL);
    CHECK(seq_load(&b, f) == 0);
    fclose(f);
    CHECK(b.track[3].shuffle == 7 && b.track[3].offgrid == 1 && b.track[0].shuffle == 0 && b.track[0].offgrid == 0);
}

/* Pitch class of a note, as a scale degree 0..6 from the root (7-note scales). */
static int degree7(const Seq *s, int note) { return ((gen_note_degree(s, note) - gen_note_degree(s, s->root)) % 7 + 7) % 7; }

/* Each style's first pattern is the same every time, in key, and has the
 * shape the style promises. */
static void test_style_presets(void) {
    static const int styles[] = {STYLE_AMBIENT, STYLE_TECHNO, STYLE_MELODIC};
    for (unsigned k = 0; k < sizeof styles / sizeof styles[0]; k++) {
        Seq a, b;
        seq_init(&a, NULL, NULL);
        seq_init(&b, NULL, NULL);
        style_apply(&a, styles[k], 0);
        style_apply(&b, styles[k], 0);
        CHECK(a.bpm == b.bpm && a.scale == b.scale && a.root == b.root && a.swing == b.swing);
        for (int t = 0; t < SEQ_BANK; t++) {
            CHECK(a.track[t].len == b.track[t].len && a.track[t].gen.type == b.track[t].gen.type);
            CHECK(memcmp(a.track[t].gen.p, b.track[t].gen.p, 4) == 0);
            CHECK(same_steps(a.track[t].step, b.track[t].step, SEQ_STEPS));
            for (int i = 0; i < SEQ_STEPS; i++) CHECK(seq_in_scale(&a, a.track[t].step[i].note));
            CHECK(a.track[t].channel == t);                       /* channels 1-4, one per track */
        }
    }

    /* Techno: four-on-the-floor kick, locked offbeat hats, bass in the kick's gaps */
    {
        Seq s;
        seq_init(&s, NULL, NULL);
        style_apply(&s, STYLE_TECHNO, 0);
        CHECK(s.bpm >= 124 && s.bpm <= 132);
        CHECK(!strcmp(scale_name(s.scale), "PHRYGIAN") || !strcmp(scale_name(s.scale), "MINOR"));
        for (int i = 0; i < 16; i++) {
            CHECK(s.track[0].step[i].on == (i % 4 == 0));
            if (i % 4 == 0) CHECK(s.track[0].step[i].note % 12 == s.root);
            if (i % 4 == 2) CHECK(s.track[1].step[i].on && s.track[1].step[i].lock);
            if (i % 4 == 0) CHECK(!s.track[2].step[i].on);
            else CHECK(s.track[2].step[i].on);
        }
        CHECK(s.track[0].evo.every == 0);                         /* the kick never drifts */
        int accents = 0, gates[101] = {0}, ng = 0;
        for (int i = 0; i < 16; i++) {
            const SeqStep *st = &s.track[2].step[i];
            if (!st->on) continue;
            accents += st->vel >= 110;
            if (!gates[st->gate]++) ng++;
        }
        CHECK(accents == 4 && ng >= 2);                           /* offbeat accents, varied gates */
        /* 32 bars on: kick and offbeat hats are untouched, bass still dodges the kick */
        SeqStep kick[SEQ_STEPS];
        memcpy(kick, s.track[0].step, sizeof kick);
        seq_start(&s);
        for (int i = 0; i < 384 * 32; i++) seq_tick(&s);
        CHECK(same_steps(kick, s.track[0].step, SEQ_STEPS));
        for (int i = 0; i < 16; i++) {
            if (i % 4 == 2) CHECK(s.track[1].step[i].on);
            if (i % 4 == 0) CHECK(!s.track[2].step[i].on);
            CHECK(seq_in_scale(&s, s.track[2].step[i].note) && seq_in_scale(&s, s.track[3].step[i].note));
        }
    }

    /* Melodic: bass on chord roots, chord-tone arp, call and response */
    {
        Seq s;
        seq_init(&s, NULL, NULL);
        style_apply(&s, STYLE_MELODIC, 0);
        CHECK(s.bpm >= 90 && s.bpm <= 110);
        CHECK(!strcmp(scale_name(s.scale), "DORIAN") || !strcmp(scale_name(s.scale), "MAJOR"));
        const SeqTrack *bass = &s.track[0], *arp = &s.track[1], *call = &s.track[2], *ans = &s.track[3];
        CHECK(bass->step[0].on && bass->step[0].lock && bass->step[0].note % 12 == s.root);
        for (int t = 0; t < SEQ_BANK; t++) CHECK(s.track[t].len == 32);
        int calls = 0;
        for (int i = 0; i < 32; i++) {
            int seg = i / 8, root = degree7(&s, bass->step[seg * 8].note);   /* chord root under this step */
            int d = (degree7(&s, arp->step[i].note) - root + 7) % 7;
            if (arp->step[i].on && i % 2 == 0) CHECK(d == 0 || d == 2 || d == 4 || d == 6);
            if (seg % 2) {
                CHECK(!call->step[i].on && call->step[i].lock);
                CHECK(ans->step[i].on == call->step[i - 8].on);  /* the answer keeps the call's rhythm */
                calls += call->step[i - 8].on;
            } else {
                CHECK(!ans->step[i].on && ans->step[i].lock);
            }
            if (i % 4 == 0 && call->step[i].on) {
                int dc = (degree7(&s, call->step[i].note) - root + 7) % 7;
                CHECK(dc == 0 || dc == 2 || dc == 4 || dc == 6);  /* strong beats land on chord tones */
            }
        }
        CHECK(calls >= 4);
        seq_start(&s);
        for (int i = 0; i < 384 * 32; i++) seq_tick(&s);
        for (int i = 0; i < 32; i++) {
            if ((i / 8) % 2) CHECK(!s.track[2].step[i].on);
            else CHECK(!s.track[3].step[i].on);
            for (int t = 0; t < SEQ_TRACKS; t++) CHECK(seq_in_scale(&s, s.track[t].step[i].note));
        }
        CHECK(s.track[0].step[0].on && s.track[0].step[0].note % 12 == s.root);
    }

    /* the first-run ambient set is exactly as before the techno/melodic work */
    {
        Seq s;
        seq_init(&s, NULL, NULL);
        style_apply(&s, STYLE_AMBIENT, 0);
        uint32_t h = 2166136261u;
        for (int t = 0; t < SEQ_BANK; t++)
            for (int i = 0; i < s.track[t].len; i++) {
                const SeqStep *st = &s.track[t].step[i];
                uint8_t v[5] = {st->on, st->note, st->vel, st->gate, st->prob};
                for (int j = 0; j < 5; j++) h = (h ^ v[j]) * 16777619u;
            }
        printf("ambient first pattern hash %08x\n", h);
        CHECK(h == AMBIENT_HASH);
    }
}

static void test_styles(void) {
    CHECK(style_count() == STYLE_COUNT && strcmp(style_name(STYLE_AMBIENT), "AMBIENT") == 0);
    CHECK(strcmp(style_name(STYLE_BLANK), "BLANK") == 0);
    int density[STYLE_COUNT] = {0};
    for (int st = 0; st < STYLE_BLANK; st++) {   /* the generative styles */
        Seq s;
        Count c;
        memset(&c, 0, sizeof c);
        seq_init(&s, count_notes, &c);
        style_apply(&s, st, 0);
        CHECK(s.style == st);
        for (int t = 0; t < SEQ_BANK; t++) {
            CHECK(s.track[t].gen.type != GEN_NONE);
            CHECK(s.track[t].len >= 1 && s.track[t].len <= SEQ_STEPS);
            for (int i = 0; i < s.track[t].len; i++) CHECK(seq_in_scale(&s, s.track[t].step[i].note));
            CHECK(!s.track[t].evo.pull || s.track[t].has_anchor);
        }
        CHECK(hits(&s, 0) + hits(&s, 1) + hits(&s, 2) + hits(&s, 3) > 0);
        seq_start(&s);
        for (int i = 0; i < 384 * 32; i++) seq_tick(&s);   /* 32 bars of evolution */
        for (int t = 0; t < SEQ_BANK; t++) {
            density[st] += c.on[t];
            for (int i = 0; i < s.track[t].len; i++) CHECK(seq_in_scale(&s, s.track[t].step[i].note));
        }
        CHECK(density[st] > 0);
    }
    CHECK(density[STYLE_AMBIENT] < density[STYLE_TECHNO]);   /* ambient is sparser */

    /* each track has its own generator, and MANUAL tracks with notes survive NEW FROM STYLE */
    {
        Seq m;
        seq_init(&m, NULL, NULL);
        gen_set_type(&m, 0, GEN_EUCLID);
        gen_set_type(&m, 1, GEN_ARP);
        gen_set_type(&m, 2, GEN_TURING);
        CHECK(m.track[0].gen.type == GEN_EUCLID && m.track[1].gen.type == GEN_ARP &&
              m.track[2].gen.type == GEN_TURING && m.track[3].gen.type == GEN_NONE);
        gen_set_type(&m, 0, GEN_NONE);                      /* back to MANUAL: notes stay, roll does nothing */
        m.track[0].step[3].on = 1; m.track[0].step[3].note = 47; m.track[0].len = 9;
        SeqStep mine[SEQ_STEPS];
        memcpy(mine, m.track[0].step, sizeof mine);
        gen_roll(&m, 0);
        CHECK(same_steps(mine, m.track[0].step, SEQ_STEPS));
        m.scale = 3; m.root = 4;
        int kept = style_apply(&m, STYLE_AMBIENT, 1);
        CHECK(kept == 1);
        CHECK(same_steps(mine, m.track[0].step, SEQ_STEPS) && m.track[0].len == 9 && m.track[0].gen.type == GEN_NONE);
        CHECK(m.scale == 3 && m.root == 4);                 /* key kept so new tracks fit the manual one */
        CHECK(m.track[1].gen.type != GEN_NONE && m.track[3].gen.type != GEN_NONE);
        for (int t = 1; t < SEQ_BANK; t++)
            for (int i = 0; i < m.track[t].len; i++) CHECK(seq_in_scale(&m, m.track[t].step[i].note));
        /* evolution is off on a manual track unless you turn it on */
        CHECK(m.track[0].evo.every == 0);
        for (int i = 0; i < 384 * 16; i++) { if (i == 0) seq_start(&m); seq_tick(&m); }
        CHECK(same_steps(mine, m.track[0].step, SEQ_STEPS));
        /* an empty manual track is filled; keep_manual 0 replaces everything */
        CHECK(style_apply(&m, STYLE_TECHNO, 0) == 0 && m.track[0].gen.type != GEN_NONE);
        /* CLEAR gives a blank track, leaving locks */
        m.track[0].step[2].lock = 1; m.track[0].step[2].on = 1;
        gen_transform(&m, 0, XF_CLEAR, 0);
        CHECK(hits(&m, 0) == 1 && m.track[0].step[2].on);
        CHECK(strcmp(gen_short_name(GEN_NONE), "MANUAL") == 0);
        for (int g = 0; g < GEN_COUNT; g++) CHECK(strlen(gen_short_name(g)) <= 6);
    }

    /* the style changes the defaults gen_set_type picks */
    Seq s;
    seq_init(&s, NULL, NULL);
    CHECK(s.style == STYLE_AMBIENT);
    gen_set_type(&s, 0, GEN_WALK);
    int amb = s.track[0].gen.p[2];
    s.track[0].style = STYLE_TECHNO;   /* each track's own style */
    gen_set_type(&s, 0, GEN_WALK);
    CHECK(amb < s.track[0].gen.p[2]);
    s.track[0].style = STYLE_MELODIC;
    gen_set_type(&s, 0, GEN_WALK);
    CHECK(s.track[0].gen.p[2] == 7);                  /* the table default */
}

/* BLANK: four empty MANUAL tracks; tempo, key, channels and stored slots stay. */
static void test_blank_style(void) {
    Seq s;
    seq_init(&s, NULL, NULL);
    style_apply(&s, STYLE_AMBIENT, 0);
    s.bpm = 84; s.swing = 3; seq_set_scale(&s, 3, 4, 0);
    s.track[2].channel = 9; s.track[1].mute = 1;
    s.track[0].chain_len = 2;
    seq_slot_store(&s, 0, 5);
    SeqSlot kept = s.track[0].slot[5];
    gen_set_anchor(&s, 0);
    CHECK(style_apply(&s, STYLE_BLANK, 1) == 0);   /* keep_manual is ignored: everything is cleared */
    CHECK(s.style == STYLE_BLANK && s.bpm == 84 && s.swing == 3 && s.scale == 3 && s.root == 4);
    CHECK(s.track[2].channel == 9);
    CHECK(memcmp(&s.track[0].slot[5], &kept, sizeof kept) == 0);
    for (int t = 0; t < SEQ_BANK; t++) {
        const SeqTrack *tr = &s.track[t];
        CHECK(tr->gen.type == GEN_NONE && tr->len == SEQ_DEFAULT_LEN && hits(&s, t) == 0);
        CHECK(tr->evo.every == 0 && !tr->has_anchor && tr->chain_len == 0 && !tr->mute && !tr->solo);
        for (int i = 0; i < SEQ_STEPS; i++) CHECK(!tr->step[i].lock && seq_in_scale(&s, tr->step[i].note));
    }
    /* rolling a MANUAL track does nothing, and nothing evolves */
    gen_roll(&s, 0);
    seq_start(&s);
    for (int i = 0; i < 384 * 8; i++) seq_tick(&s);
    for (int t = 0; t < SEQ_TRACKS; t++) CHECK(hits(&s, t) == 0);
    /* turning a step on gives an in-key note at the track's register */
    seq_step_toggle(&s, 1, 0);
    CHECK(s.track[1].step[0].on && s.track[1].step[0].note >= 44 && s.track[1].step[0].note < 60);
    /* with no style, a generator picks its table defaults (as MELODIC does) */
    gen_set_type(&s, 0, GEN_WALK);
    CHECK(s.track[0].gen.p[2] == 7);
    /* the choice is saved */
    FILE *f = tmpfile();
    seq_save(&s, f); rewind(f);
    Seq b;
    seq_init(&b, NULL, NULL);
    CHECK(seq_load(&b, f) == 0 && b.style == STYLE_BLANK);
    fclose(f);
}

/* Every slot on every track, chains, generators, evolution and mutes survive
 * a save and load (what seq4h writes to seq4h.pat at quit and while running),
 * and saving the loaded state gives the same file. */
static void test_save_all_slots(void) {
    Seq a, b;
    seq_init(&a, NULL, NULL);
    style_apply(&a, STYLE_AMBIENT, 0);
    for (int t = 0; t < SEQ_TRACKS; t++) {
        for (int k = 0; k < SEQ_SLOTS; k++) {
            gen_roll(&a, t);
            a.track[t].len = (uint8_t)(3 + t * 3 + k);       /* every slot a different length (3..31) */
            a.track[t].step[k].hold = (uint8_t)k;
            a.track[t].step[(k + 3) % SEQ_STEPS].lock = 1;
            seq_slot_store(&a, t, k);
        }
    }
    static const GenType gens[SEQ_TRACKS] = {GEN_EUCLID, GEN_TURING, GEN_NONE, GEN_MOTIF};
    for (int t = 0; t < SEQ_TRACKS; t++) gen_set_type(&a, t, gens[t]);
    uint8_t order[SEQ_SLOTS] = {7, 2, 5, 0, 1, 6, 3, 4};
    seq_chain_set(&a, 0, order, 8, 2, 0);
    seq_chain_set(&a, 1, order + 2, 3, 16, 35);
    a.track[1].chain_pos = 2;
    seq_slot_recall(&a, 3, 6);
    a.track[1].mute = 1; a.track[3].mute = 1;
    a.track[2].solo = 1;                                     /* solo is a live control: not saved */
    a.track[2].channel = 12;

    char *buf1 = NULL, *buf2 = NULL;
    size_t len1 = 0, len2 = 0;
    FILE *f = open_memstream(&buf1, &len1);
    seq_save(&a, f); fclose(f);
    f = fmemopen(buf1, len1, "r");
    seq_init(&b, NULL, NULL);
    CHECK(seq_load(&b, f) == 0);
    fclose(f);
    CHECK(seq_slots_used(&b) == SEQ_TRACKS * SEQ_SLOTS);
    for (int t = 0; t < SEQ_TRACKS; t++) {
        const SeqTrack *x = &a.track[t], *y = &b.track[t];
        for (int k = 0; k < SEQ_SLOTS; k++) {
            CHECK(y->slot[k].used && y->slot[k].len == x->slot[k].len);
            CHECK(memcmp(y->slot[k].step, x->slot[k].step, sizeof x->slot[k].step) == 0);
        }
        CHECK(y->gen.type == gens[t] && memcmp(y->gen.p, x->gen.p, sizeof x->gen.p) == 0);
        CHECK(y->gen.state == x->gen.state && y->gen.base == x->gen.base && y->gen.span == x->gen.span);
        CHECK(memcmp(&y->evo, &x->evo, sizeof x->evo) == 0);
        CHECK(y->cur_slot == x->cur_slot && y->chain_len == x->chain_len && y->chain_pos == x->chain_pos);
        CHECK(y->chain_bars == x->chain_bars && y->chain_morph == x->chain_morph);
        CHECK(memcmp(y->chain, x->chain, x->chain_len) == 0);
        CHECK(y->mute == x->mute && y->channel == x->channel && y->len == x->len);
        CHECK(memcmp(y->step, x->step, sizeof x->step) == 0);
        CHECK(y->has_anchor == x->has_anchor);
        CHECK(!y->solo);
    }
    CHECK(b.track[0].chain_len == 8 && b.track[0].chain[0] == 7 && b.track[0].chain_bars == 2);
    CHECK(b.track[1].chain_len == 3 && b.track[1].chain_pos == 2 && b.track[1].chain_morph == 35);
    CHECK(b.track[3].cur_slot == 6 && b.track[1].mute && !b.track[0].mute);
    f = open_memstream(&buf2, &len2);
    seq_save(&b, f); fclose(f);
    CHECK(len1 == len2 && memcmp(buf1, buf2, len1) == 0);
    free(buf1); free(buf2);

    /* seq_save_file writes the same, replacing the old file in one step */
    char path[] = "/tmp/seq4h-test-XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0);
    close(fd);
    CHECK(seq_save_file(&a, path) == 0);
    f = fopen(path, "r");
    seq_init(&b, NULL, NULL);
    CHECK(f && seq_load(&b, f) == 0);
    if (f) fclose(f);
    CHECK(seq_slots_used(&b) == SEQ_TRACKS * SEQ_SLOTS);
    char tmp[64];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    CHECK(access(tmp, F_OK) != 0);                          /* no temporary file left behind */
    remove(path);
    CHECK(seq_save_file(&a, "/nonexistent-dir/seq4h.pat") != 0);

    /* a save from before slots existed still loads, with every slot empty */
    f = tmpfile();
    fputs("seq4h 1\nbpm 90\nscale 8 2\nt 0 0 16 1\ng 0 1 4 0 0 0 36 1\ns 0 0 1 36 100 50 100 0\n", f);
    rewind(f);
    seq_init(&b, NULL, NULL);
    CHECK(seq_load(&b, f) == 0);
    fclose(f);
    CHECK(b.bpm == 90 && b.track[0].mute && b.track[0].gen.type == GEN_EUCLID && b.track[0].step[0].on);
    CHECK(seq_slots_used(&b) == 0 && b.track[0].chain_len == 0);
}

/* NEW FROM STYLE track by track: KEEP, one style per track, parts, kits. */
static void test_style_tracks(void) {
    Seq s;
    seq_init(&s, NULL, NULL);
    style_apply(&s, STYLE_AMBIENT, 0);
    s.bpm = 97;
    SeqTrack t0 = s.track[0];
    seq_track_type(&s, 3, TRACK_DRUMS);
    /* T1 kept, T2 a drone pad, T3 ambient's motif, T4 (a drum track) the hip hop kit */
    int st[SEQ_TRACKS] = {STYLE_KEEP, STYLE_DRONE, STYLE_AMBIENT, STYLE_HIPHOP, STYLE_KEEP, STYLE_KEEP, STYLE_KEEP, STYLE_KEEP};
    int pt[SEQ_TRACKS] = {0, 1, 2, 3};
    CHECK(style_apply_tracks(&s, STYLE_HIPHOP, st, pt) == 3);
    CHECK(same_steps(t0.step, s.track[0].step, SEQ_STEPS) && s.track[0].gen.type == t0.gen.type);
    CHECK(s.bpm == 97 && s.scale == 8 && s.root == 2);      /* a track kept: tempo and key stay */
    CHECK(s.track[1].gen.type == GEN_DRONE && s.track[1].chord == CHORD_TRIAD && s.track[1].style == STYLE_DRONE);
    CHECK(s.track[2].gen.type == GEN_MOTIF && s.track[2].len == 11 && s.track[2].part == 2);
    CHECK(s.track[3].type == TRACK_DRUMS && s.track[3].style == STYLE_HIPHOP);
    CHECK(s.track[3].drum.vel[1][4] && s.track[3].drum.vel[1][12]);   /* boom bap: snare on 2 and 4 */
    CHECK(s.track[3].drum.vel[0][0]);                                 /* kick on the one */
    /* a roll on the drum track keeps its own style's kit */
    gen_roll(&s, 3);
    CHECK(s.track[3].drum.vel[1][4] && s.track[3].drum.vel[1][12]);
    /* a part from another track's slot: TECHNO's kick (part 0) on track 3 */
    int st2[SEQ_TRACKS] = {STYLE_KEEP, STYLE_KEEP, STYLE_TECHNO, STYLE_KEEP, STYLE_KEEP, STYLE_KEEP, STYLE_KEEP, STYLE_KEEP};
    int pt2[SEQ_TRACKS] = {0, 0, 0, 0};
    CHECK(style_apply_tracks(&s, STYLE_TECHNO, st2, pt2) == 1);
    for (int i = 0; i < 16; i++) CHECK(s.track[2].step[i].on == (i % 4 == 0));
    /* nothing kept: the MUSIC STYLE sets tempo, swing and key */
    int st3[SEQ_TRACKS] = {STYLE_DNB, STYLE_DNB, STYLE_DNB, STYLE_DNB, STYLE_KEEP, STYLE_KEEP, STYLE_KEEP, STYLE_KEEP};
    int pt3[SEQ_TRACKS] = {0, 1, 2, 3};
    CHECK(style_apply_tracks(&s, STYLE_DNB, st3, pt3) == 4 && s.bpm == 172 && s.swing == 0);
    /* T5-T8: empty ones left as they are don't hold the key; they take any
     * style's parts, and a FOLLOW part follows its own page (T5, not T1) */
    {
        Seq e;
        seq_init(&e, NULL, NULL);
        CHECK(e.track[5].channel == 5 && e.track[7].channel == 7 && e.track[6].part == 2 && gen_hits(&e, 4) == 0);
        int s5[SEQ_TRACKS] = {STYLE_TECHNO, STYLE_TECHNO, STYLE_TECHNO, STYLE_TECHNO, STYLE_KEEP, STYLE_KEEP, STYLE_KEEP, STYLE_KEEP};
        int p5[SEQ_TRACKS] = {0, 1, 2, 3, 0, 1, 2, 3};
        CHECK(style_apply_tracks(&e, STYLE_TECHNO, s5, p5) == 4 && e.bpm == 128);   /* a fresh start: TECHNO's tempo */
        CHECK(gen_hits(&e, 4) == 0 && e.track[4].gen.type == GEN_NONE);
        int s6[SEQ_TRACKS] = {STYLE_KEEP, STYLE_KEEP, STYLE_KEEP, STYLE_KEEP, STYLE_TECHNO, STYLE_TECHNO, STYLE_TECHNO, STYLE_TECHNO};
        e.bpm = 101;
        CHECK(style_apply_tracks(&e, STYLE_TECHNO, s6, p5) == 4 && e.bpm == 101);   /* T1-T4 kept: tempo stays */
        CHECK(e.track[4].gen.type == GEN_EUCLID && e.track[6].gen.type == GEN_FOLLOW && e.track[6].gen.p[0] == 5);
        for (int i = 0; i < 16; i++) CHECK(e.track[4].step[i].on == e.track[0].step[i].on);   /* same kick */
        CHECK(e.track[6].style == STYLE_TECHNO && e.track[6].part == 2 && e.track[6].channel == 6);
        /* style_apply (MUSIC STYLE, first run) leaves T5-T8 alone */
        int h5 = gen_hits(&e, 4);
        CHECK(style_apply(&e, STYLE_AMBIENT, 0) == 0 && gen_hits(&e, 4) == h5 && e.track[4].style == STYLE_TECHNO);
        /* and they are saved and loaded */
        FILE *ef = tmpfile();
        seq_save(&e, ef); rewind(ef);
        static Seq eb;
        seq_init(&eb, NULL, NULL);
        CHECK(seq_load(&eb, ef) == 0 && same_steps(eb.track[6].step, e.track[6].step, SEQ_STEPS) && eb.track[6].gen.p[0] == 5);
        fclose(ef);
    }
    /* BLANK on one track empties only that one */
    int st4[SEQ_TRACKS] = {STYLE_KEEP, STYLE_BLANK, STYLE_KEEP, STYLE_KEEP, STYLE_KEEP, STYLE_KEEP, STYLE_KEEP, STYLE_KEEP};
    int h0 = hits(&s, 0);
    style_apply_tracks(&s, STYLE_DNB, st4, pt3);
    CHECK(hits(&s, 1) == 0 && s.track[1].gen.type == GEN_NONE && hits(&s, 0) == h0 && s.bpm == 172);
    /* style and part are saved */
    FILE *f = tmpfile();
    seq_save(&s, f); rewind(f);
    Seq b;
    seq_init(&b, NULL, NULL);
    CHECK(seq_load(&b, f) == 0);
    for (int t = 0; t < SEQ_TRACKS; t++) CHECK(b.track[t].style == s.track[t].style && b.track[t].part == s.track[t].part);
    fclose(f);
    /* a file from before per-track styles: every track takes the file's style */
    f = tmpfile();
    fputs("seq4h 1\nbpm 100\nstyle 1\nt 0 0 16 0\n", f); rewind(f);
    seq_init(&b, NULL, NULL);
    CHECK(seq_load(&b, f) == 0 && b.track[0].style == STYLE_TECHNO && b.track[3].style == STYLE_TECHNO && b.track[2].part == 2);
    fclose(f);
}

/* The newer styles: their own tempos, and a drum part on track 4 that plays
 * DRUM MAP notes on a note track. */
static void test_new_styles(void) {
    static const int sty[] = {STYLE_HIPHOP, STYLE_DNB, STYLE_HOUSE, STYLE_TRIPHOP, STYLE_FUNK};
    static const int bpm[] = {88, 172, 124, 80, 104};
    for (unsigned k = 0; k < 5; k++) {
        Seq s;
        seq_init(&s, NULL, NULL);
        style_apply(&s, sty[k], 0);
        CHECK(s.bpm == bpm[k] && strlen(style_name(sty[k])) <= 12);
        CHECK(style_part_is_drums(sty[k], 3) && !style_part_is_drums(sty[k], 0));
        const SeqTrack *d = &s.track[3];
        int n = 0, kicks = 0;
        for (int i = 0; i < d->len; i++) {
            if (!d->step[i].on) continue;
            n++;
            int lane = -1;
            for (int l = 0; l < SEQ_LANES; l++) if (s.lane_note[l] == d->step[i].note) lane = l;
            CHECK(lane >= 0);                         /* every hit is a DRUM MAP note */
            kicks += lane == 0;
        }
        CHECK(n >= 4 && kicks >= 1 && d->step[0].on && d->step[0].note == s.lane_note[0]);   /* the one is a kick */
        for (int t = 0; t < 3; t++) CHECK(hits(&s, t) > 0 && strlen(style_part_name(sty[k], t)) <= 6);
        /* a roll gives a new kit pattern, still drum notes */
        gen_roll(&s, 3);
        CHECK(s.track[3].step[0].on && s.track[3].step[0].note == s.lane_note[0]);
        for (int t = 0; t < SEQ_TRACKS; t++)
            for (int i = 0; i < s.track[t].len; i++)
                if (s.track[t].step[i].on && t < 3) CHECK(seq_in_scale(&s, s.track[t].step[i].note));
    }
}

/* Ambient's drum kit is as sparse as build #68's ambient track 4 (about two
 * notes a bar): averaged over many rolls, at most 3 hits a bar. */
static void test_ambient_kit_sparse(void) {
    Seq s;
    seq_init(&s, NULL, NULL);
    seq_track_type(&s, 3, TRACK_DRUMS);
    long total = 0, bars = 0;
    for (int r = 0; r < 200; r++) {
        style_apply(&s, STYLE_AMBIENT, 0);
        const SeqTrack *tr = &s.track[3];
        for (int l = 0; l < SEQ_LANES; l++)
            for (int i = 0; i < tr->len; i++) if (tr->drum.vel[l][i]) total += tr->drum.prob[l][i];
        bars += tr->len;
    }
    double per_bar = total / 100.0 / (bars / 16.0);   /* expected hits per 16 steps */
    CHECK(per_bar > 1.0 && per_bar < 3.0);
}

/* The genre-profile styles: tempo, four parts, and their rhythm templates. */
static void test_profile_genres(void) {
    static const int bpm[] = {122, 120, 138, 100, 80, 132, 75};
    for (int st = STYLE_FIRST_PROFILE; st < STYLE_COUNT; st++) {
        Seq s;
        seq_init(&s, NULL, NULL);
        style_apply(&s, st, 0);
        CHECK(s.bpm == bpm[st - STYLE_FIRST_PROFILE] && strlen(style_name(st)) <= 11);
        CHECK(style_part_is_drums(st, 3) && !style_part_is_drums(st, 0));
        for (int t = 0; t < 4; t++) CHECK(hits(&s, t) > 0 && strlen(style_part_name(st, t)) >= 3 && strlen(style_part_name(st, t)) <= 6);
        for (int t = 0; t < 3; t++)
            for (int i = 0; i < s.track[t].len; i++)
                if (s.track[t].step[i].on) CHECK(seq_in_scale(&s, s.track[t].step[i].note));
        CHECK(s.track[0].harm_mode == HARM_ROOT);   /* the bass follows the chords' roots */
    }
    /* Trance: the rolling offbeat bass leaves every beat to the kick. */
    for (int r = 0; r < 20; r++) {
        Seq s;
        seq_init(&s, NULL, NULL);
        style_apply(&s, STYLE_TRANCE, 0);
        const SeqTrack *b = &s.track[0];
        for (int i = 0; i < b->len; i++) {
            if (i % 4 == 0) CHECK(!b->step[i].on);
            else if (i % 4 != 3 || i % 16 != 15) CHECK(b->step[i].on);
        }
    }
    /* Reggae one drop: no kick on the one, kick on 3. */
    {
        Seq s;
        seq_init(&s, NULL, NULL);
        seq_track_type(&s, 3, TRACK_DRUMS);
        style_apply(&s, STYLE_REGGAE, 0);
        const SeqTrack *d = &s.track[3];
        CHECK(d->type == TRACK_DRUMS && !d->drum.vel[0][0] && d->drum.vel[0][8]);
    }
    /* House keys: chords off the beat, with a seventh stacked on. */
    {
        Seq s;
        seq_init(&s, NULL, NULL);
        style_role_apply(&s, 1, STYLE_HOUSE, ROLE_KEYS);
        CHECK(s.track[1].chord == CHORD_SEVENTH && hits(&s, 1) >= 4);
        for (int i = 0; i < s.track[1].len; i++) if (s.track[1].step[i].on) CHECK(i % 4 != 0);
    }
}

/* Every instrument in every genre makes a sensible track. */
static void test_roles(void) {
    CHECK(strcmp(style_role_name(ROLE_PERC), "PERC") == 0 && strcmp(style_role_name(ROLE_ASIS), "AS MADE") == 0);
    for (int st = 0; st < STYLE_COUNT; st++)
        for (int role = ROLE_DRUMS; role < ROLE_COUNT; role++) {
            Seq s;
            seq_init(&s, NULL, NULL);
            CHECK(style_role_apply(&s, 4, st, role) == 0);
            const SeqTrack *tr = &s.track[4];
            int drums = role == ROLE_DRUMS || role == ROLE_PERC;
            CHECK((tr->type == TRACK_DRUMS) == drums);
            if (drums) {
                CHECK(seq_drum_hits(tr) > 0);
                if (role == ROLE_PERC) for (int i = 0; i < tr->len; i++) CHECK(!tr->drum.vel[0][i] && !tr->drum.vel[1][i]);
                continue;
            }
            CHECK(hits(&s, 4) > 0);
            int lo = 127, hi = 0;
            for (int i = 0; i < tr->len; i++)
                if (tr->step[i].on) { CHECK(seq_in_scale(&s, tr->step[i].note)); if (tr->step[i].note < lo) lo = tr->step[i].note; if (tr->step[i].note > hi) hi = tr->step[i].note; }
            if (role == ROLE_BASS) CHECK(hi < 60);                 /* bass stays low */
            if (role == ROLE_LEAD || role == ROLE_TEXTURE) CHECK(lo >= 55);   /* leads and textures sit high */
            if (role == ROLE_PADS) CHECK(tr->poly);                 /* real chords */
        }
    /* a locked track is left alone */
    Seq s;
    seq_init(&s, NULL, NULL);
    s.track[2].locked = 1;
    CHECK(style_role_apply(&s, 2, STYLE_TECHNO, ROLE_BASS) == -1);
}

int main(void) {
    test_scale_helpers();
    test_follow();
    test_arp();
    test_turing();
    test_motif();
    test_all_generators_in_range();
    test_transforms();
    test_evolution();
    test_save_load();
    test_long_patterns();
    test_slots_and_chain();
    test_slot_names();
    test_styles();
    test_style_presets();
    test_hold();
    test_nudge();
    test_shuffle();
    test_blank_style();
    test_style_tracks();
    test_new_styles();
    test_profile_genres();
    test_roles();
    test_ambient_kit_sparse();
    test_save_all_slots();
    if (fails) { fprintf(stderr, "%d generator check(s) failed\n", fails); return 1; }
    puts("generator tests passed");
    return 0;
}
