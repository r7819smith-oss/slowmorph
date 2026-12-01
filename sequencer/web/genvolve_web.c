/* Genvolve in the browser: the glue between the handheld's C core (engine,
 * generators, evolve, harmony, drums, slots, undo) and web/app.js.
 *
 * Built to WebAssembly by web/build.sh. Everything the handheld's ui.c does
 * with SDL is replaced by small functions the page calls (all named gv_*).
 * MIDI goes out through a byte queue the page drains after each tick and
 * sends with Web MIDI.
 *
 * The STEP, TRACK and GENERATE row lists below follow ui.c's own
 * step_row_*, track_row_* and gen_row_* functions (same rows, same steps),
 * so the browser and the handheld behave the same. If you change a row in
 * ui.c, change it here too. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/drum.h"
#include "../src/engine.h"
#include "../src/gen.h"
#include "../src/history.h"
#include "../src/live.h"

#define EXPORT __attribute__((visibility("default")))

static Seq S;
static History H;

/* ---- MIDI out queue: each message is stored as [len, bytes...] ---- */
#define OUT_MAX 16384
static uint8_t OUT[OUT_MAX];
static int OUTN, OUT_LOST;

static void send_cb(void *ctx, const uint8_t *msg, int len) {
    (void)ctx;
    if (len <= 0 || len > 3) return;
    if (OUTN + 1 + len > OUT_MAX) { OUT_LOST++; return; }
    OUT[OUTN++] = (uint8_t)len;
    memcpy(OUT + OUTN, msg, (size_t)len);
    OUTN += len;
}

EXPORT uint8_t *gv_out(void) { return OUT; }
EXPORT int gv_outn(void) { return OUTN; }
EXPORT void gv_out_reset(void) { OUTN = 0; }
EXPORT int gv_out_lost(void) { return OUT_LOST; }

/* ---- UI state the rows need (a small part of ui.c's Ui) ---- */
static struct {
    int track, step, lane, slot;
    int xf_op, xf_amt;
    int snap;
    int lfo, dest;      /* MOD card: the LFO and the destination shown */
    char msg[64];
    HistSnap pre;
    char what[HIST_WHAT + 1];
    int skip;
} U;

static char LABEL[32], VAL[32], TXT[64];

/* INSTRUMENT + STYLE per track (see apply_role) */
static uint8_t ROLE[SEQ_TRACKS], RSTYLE[SEQ_TRACKS];
/* OWN GENERATOR: set when GENERATE settings are changed on an INSTRUMENT
 * track, so ROLL uses them instead of redoing the instrument's recipe (which
 * would put its own generator back). TRACK > NEW PATTERN, or picking an
 * INSTRUMENT or STYLE, goes back to the recipe. Saved as a 4th field of wr. */
static uint8_t GOWN[SEQ_TRACKS];


static void say(const char *m) { snprintf(U.msg, sizeof U.msg, "%s", m); }
static void say_locked(void) { snprintf(U.msg, sizeof U.msg, "T%d IS LOCKED (L ON ITS ROW)", U.track + 1); }
static void remember(const char *what) { snprintf(U.what, sizeof U.what, "%.18s T%d", what, U.track + 1); }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int is_drums(int t) { return S.track[t].type == TRACK_DRUMS; }

EXPORT const char *gv_msg(void) { return U.msg; }
EXPORT void gv_msg_clear(void) { U.msg[0] = 0; }
EXPORT const char *gv_label(void) { return LABEL; }
EXPORT const char *gv_val(void) { return VAL; }
EXPORT const char *gv_txt(void) { return TXT; }

/* ---- setup and playback ---- */
EXPORT void gv_init(void) {
    seq_init(&S, send_cb, NULL);
    style_apply(&S, STYLE_AMBIENT, 0);   /* first run: the handheld's evolving ambient set */
    seq_drum_map_preset(&S, DRUM_GM);    /* an Ableton Drum Rack is laid out in General MIDI */
    hist_clear(&H);
    memset(&U, 0, sizeof U);
    memset(ROLE, 0, sizeof ROLE);
    memset(GOWN, 0, sizeof GOWN);
    memset(RSTYLE, 0, sizeof RSTYLE);
    U.xf_amt = 1;
}

EXPORT void gv_tick(void) { seq_tick(&S); }
EXPORT void gv_start(void) { seq_start(&S); }
EXPORT void gv_stop(void) { seq_stop(&S); }
EXPORT void gv_panic(void) { seq_panic(&S); }
EXPORT int gv_playing(void) { return S.playing; }
EXPORT uint32_t gv_tickpos(void) { return S.tick; }
/* Song Position Pointer from Ableton: start playing from `step` 1/16s in. */
EXPORT void gv_start_at(int step) {
    seq_start(&S);
    S.tick = (uint32_t)(step > 0 ? step : 0) * SEQ_TICKS_PER_STEP;
    for (int t = 0; t < SEQ_TRACKS; t++) memset(S.track[t].played, 0, sizeof S.track[t].played);
}
EXPORT void gv_set_sync(int clock, int transport) { seq_set_sync(&S, clock, transport); }
EXPORT int gv_bpm(void) { return S.bpm; }
EXPORT void gv_set_bpm(int bpm) { S.bpm = clampi(bpm, 30, 300); }
EXPORT int gv_bar(void) { return S.playing ? (int)(S.tick / (SEQ_PPQN * 4)) + 1 : 0; }

/* ---- recording into Ableton ---- */
/* How many bars until everything lines up again from Start: the least common
 * multiple of each track's pattern (steps x step rate), its chain and the
 * HARMONY progression, in whole bars. A REALIGN every N bars caps it at N
 * (with the chains and harmony). 0 = longer than 999 bars. Rolls of chance,
 * rests, shuffle and evolution can still make one pass differ from the next:
 * gv_cycle_varies says so. */
static uint64_t gcd64(uint64_t a, uint64_t b) { while (b) { uint64_t r = a % b; a = b; b = r; } return a; }
static uint64_t lcm64(uint64_t a, uint64_t b) { return a && b ? a / gcd64(a, b) * b : (a ? a : b); }   /* never divides by 0 */
static int track_used(int t) {
    const SeqTrack *tr = &S.track[t];
    if (tr->mute) return 0;
    for (int i = 0; i < tr->len; i++) if (is_drums(t) ? seq_drum_column(tr, i) : tr->step[i].on) return 1;
    return 0;
}
EXPORT int gv_cycle_bars(void) {
    const uint64_t BAR = SEQ_PPQN * 4, CAP = 999 * BAR;
    uint64_t pat = BAR, fixed = BAR;   /* fixed: what REALIGN does not reset */
    for (int t = 0; t < SEQ_TRACKS; t++) {
        const SeqTrack *tr = &S.track[t];
        if (!track_used(t) && !tr->chain_len) continue;
        pat = lcm64(pat, (uint64_t)tr->len * (uint64_t)seq_rate_ticks(tr->rate));
        if (tr->chain_len) fixed = lcm64(fixed, (uint64_t)tr->chain_len * tr->chain_bars * BAR);
        if (pat > CAP) pat = CAP + 1;
    }
    if (S.harm && S.harm != HP_DRIFT) {
        int chords = 1;
        for (const char *c = gen_harm_name(S.harm); *c; c++) chords += *c == '-';
        fixed = lcm64(fixed, (uint64_t)chords * (uint64_t)(S.harm_bars > 0 ? S.harm_bars : 1) * BAR);
    }
    uint64_t all = S.realign > 0 ? lcm64((uint64_t)S.realign * BAR, fixed) : (pat > CAP ? CAP + 1 : lcm64(pat, fixed));
    return all > CAP ? 0 : (int)(all / BAR);
}
EXPORT int gv_cycle_varies(void) {
    if (S.harm == HP_DRIFT) return 1;
    for (int t = 0; t < SEQ_TRACKS; t++) {
        const SeqTrack *tr = &S.track[t];
        if (!track_used(t)) continue;
        if ((tr->evo.every && tr->evo.amount) || tr->rest || tr->shuffle || tr->chain_morph) return 1;
        for (int i = 0; i < tr->len; i++) {
            if (is_drums(t)) { for (int l = 0; l < SEQ_LANES; l++) if (tr->drum.vel[l][i] && tr->drum.prob[l][i] < 100) return 1; }
            else if (tr->step[i].on && tr->step[i].prob < 100) return 1;
        }
    }
    return 0;
}

/* ---- the grid ---- */
EXPORT int gv_len(int t) { return S.track[t].len; }
EXPORT int gv_type(int t) { return S.track[t].type; }
EXPORT int gv_channel(int t) { return S.track[t].channel; }
EXPORT int gv_mute(int t) { return S.track[t].mute; }
EXPORT int gv_solo(int t) { return S.track[t].solo; }
EXPORT int gv_audible(int t) { return seq_track_audible(&S, t); }
EXPORT int gv_locked(int t) { return S.track[t].locked; }
EXPORT int gv_resting(int t) { return S.track[t].rest_left; }
EXPORT int gv_playhead(int t) { return seq_playhead(&S, t); }
EXPORT int gv_evolving(int t) { return S.track[t].evo.every; }
EXPORT int gv_step_on(int t, int i) { return is_drums(t) ? seq_drum_column(&S.track[t], i) : S.track[t].step[i].on; }
EXPORT int gv_step_note(int t, int i) { return S.track[t].step[i].note; }
EXPORT int gv_step_vel(int t, int i) { return S.track[t].step[i].vel; }
EXPORT int gv_step_hold(int t, int i) { return is_drums(t) ? 0 : S.track[t].step[i].hold; }
/* bit 0 locked, 1 chance under 100%, 2 ratchet, 3 condition, 4 chord, 5 off the grid */
EXPORT int gv_step_flags(int t, int i) {
    const SeqStep *st = &S.track[t].step[i];
    if (is_drums(t)) return (S.track[t].drum_step_lock >> i & 1);
    return st->lock | (st->prob < 100) << 1 | (st->ratchet >= 2) << 2 | (st->cond != 0) << 3 |
           (seq_step_more_count(st) > 0) << 4 | (st->nudge != 0) << 5;
}
EXPORT const char *gv_note_name(int note) { seq_note_name(note, TXT); return TXT; }
EXPORT const char *gv_track_name(int t) {
    const SeqTrack *tr = &S.track[t];
    if (tr->type == TRACK_DRUMS) snprintf(TXT, sizeof TXT, "%s KIT", style_name(tr->style));
    else if (tr->gen.type == GEN_NONE) snprintf(TXT, sizeof TXT, "MANUAL");
    else snprintf(TXT, sizeof TXT, "%s", gen_short_name(tr->gen.type));
    return TXT;
}
EXPORT int gv_drum_vel(int t, int l, int i) { return S.track[t].drum.vel[l][i]; }
EXPORT int gv_lane_audible(int t, int l) { return seq_lane_audible(&S.track[t], l); }
EXPORT int gv_lane_mute(int t, int l) { return S.track[t].drum_mute >> l & 1; }
EXPORT int gv_lane_solo(int t, int l) { return S.track[t].drum_solo >> l & 1; }
EXPORT int gv_lane_lock(int t, int l) { return S.track[t].drum_lock >> l & 1; }
EXPORT const char *gv_lane_name(int l) { snprintf(TXT, sizeof TXT, "%s", S.lane_name[l][0] ? S.lane_name[l] : seq_lane_gm_name(l)); return TXT; }
EXPORT int gv_lane_note(int l) { return S.lane_note[l]; }

EXPORT int gv_drum_map(void) {   /* DRUM_* preset the map matches, or -1 (changed by hand) */
    for (int p = 0; p < DRUM_PRESETS; p++) if (seq_drum_map_is(&S, p)) return p;
    return -1;
}
EXPORT void gv_set_drum_map(int p) { seq_drum_map_preset(&S, clampi(p, 0, DRUM_PRESETS - 1)); }
EXPORT const char *gv_drum_map_name(int p) { return seq_drum_preset_name(p); }

/* ---- the cursor ---- */
EXPORT void gv_select(int t, int i, int lane) {
    U.track = clampi(t, 0, SEQ_TRACKS - 1);
    U.step = clampi(i, 0, SEQ_STEPS - 1);
    U.lane = clampi(lane, 0, SEQ_LANES - 1);
}
EXPORT int gv_sel_track(void) { return U.track; }
EXPORT int gv_sel_step(void) { return U.step; }
EXPORT int gv_sel_lane(void) { return U.lane; }

/* ---- undo: the page wraps every edit in gv_edit_begin / gv_edit_end ---- */
EXPORT void gv_edit_begin(void) { hist_capture(&S, &U.pre); U.what[0] = 0; U.skip = 0; }
EXPORT void gv_edit_end(int key, uint32_t now_ms) {
    if (U.skip) return;
    HistSnap now;
    hist_capture(&S, &now);
    if (!hist_changed(&U.pre, &now)) return;
    if (!U.what[0]) snprintf(U.what, sizeof U.what, "EDIT T%d", U.track + 1);
    hist_push(&H, &U.pre, U.what, (uint32_t)key, now_ms);
}
EXPORT int gv_undo(void) {
    char w[HIST_WHAT + 1];
    U.skip = 1;
    if (!hist_undo(&H, &S, w)) { say("NOTHING TO UNDO"); return 0; }
    snprintf(U.msg, sizeof U.msg, "UNDO %.24s (%d MORE)", w, H.nundo);
    return 1;
}
EXPORT int gv_redo(void) {
    char w[HIST_WHAT + 1];
    U.skip = 1;
    if (!hist_redo(&H, &S, w)) { say("NOTHING TO REDO"); return 0; }
    snprintf(U.msg, sizeof U.msg, "REDO %.24s (%d MORE)", w, H.nredo);
    return 1;
}
EXPORT int gv_undo_count(void) { return H.nundo; }
EXPORT int gv_redo_count(void) { return H.nredo; }
/* HISTORY panel: the label of undo entry k (0 = the next undo) and redo entry k. */
EXPORT const char *gv_undo_label(int k) { const HistSnap *e = hist_undo_entry(&H, k); return e ? e->what : ""; }
EXPORT const char *gv_redo_label(int k) { const HistSnap *e = hist_redo_entry(&H, k); return e ? e->what : ""; }

/* ---- grid edits ---- */
EXPORT void gv_toggle(int t, int i) { U.track = t; remember("GRID"); seq_step_toggle(&S, t, i); }
EXPORT void gv_drum_toggle(int t, int l, int i) {
    U.track = t;
    remember("DRUMS");
    seq_drum_toggle(&S, t, l, i);
    if (S.track[t].drum.vel[l][i] && !S.playing) seq_audition(&S, S.track[t].channel, S.lane_note[l], 100);
}
EXPORT void gv_mute_toggle(int t) { seq_track_mute_toggle(&S, t); }
EXPORT void gv_solo_toggle(int t) { seq_track_solo_toggle(&S, t); }
EXPORT void gv_lock_toggle(int t) {
    seq_track_lock_toggle(&S, t);
    snprintf(U.msg, sizeof U.msg, "T%d %s", t + 1, S.track[t].locked ? "LOCKED: ROLL AND EVOLVE LEAVE IT" : "UNLOCKED");
}
EXPORT void gv_lane_mute_toggle(int t, int l) { seq_lane_mute_toggle(&S, t, l); }
EXPORT void gv_lane_solo_toggle(int t, int l) { seq_lane_solo_toggle(&S, t, l); }
EXPORT void gv_lane_lock_toggle(int t, int l) { seq_drum_lock(&S, t, l); }
EXPORT void gv_audition_lane(int t, int l) { seq_audition(&S, S.track[t].channel, S.lane_note[l], 100); }

static void apply_role(int t);
static void roll(int t) {
    U.track = t;
    if (S.track[t].locked) { say_locked(); return; }
    if (ROLE[t] && !GOWN[t]) { apply_role(t); return; }   /* an INSTRUMENT track: a new pattern in its recipe */
    if (!is_drums(t) && S.track[t].gen.type == GEN_NONE) { say("NO GENERATOR: PICK ONE UNDER GENERATE"); return; }
    remember("ROLL");
    gen_roll(&S, t);
    snprintf(U.msg, sizeof U.msg, "T%d ROLLED", t + 1);
}
EXPORT void gv_roll(int t) { roll(t); }

/* ---- styles ---- */
EXPORT int gv_style_count(void) { return style_count(); }
EXPORT const char *gv_style_name(int k) { return style_name(k); }
EXPORT int gv_style(void) { return S.style; }
EXPORT void gv_set_style(int k) { S.style = clampi(k, 0, style_count() - 1); }
/* INSTRUMENT + STYLE per track (the page's TRACK card): 0 = as the track
 * was made (NEW FROM STYLE, a file, by hand), else a role whose pattern
 * comes from the chosen style. Saved as "wr TRACK ROLE STYLE" lines, which
 * the handheld skips. */

/* NEW FROM STYLE in the browser: a whole 8-track band, the style's four
 * parts plus the genre's other instruments (style_extra_role: e.g. DUB
 * TECHNO PADS, PERC, SYNTH, ARP), placed by style_band: drums on T1, PERC on
 * T5, the rest in order. Extras show on their TRACK card as INSTRUMENT +
 * STYLE. BLANK empties all 8. */
EXPORT void gv_new_from_style(void) {
    int st[SEQ_TRACKS], part[SEQ_TRACKS], extra[SEQ_TRACKS], k[SEQ_TRACKS];
    for (int t = 0; t < SEQ_TRACKS; t++) {
        extra[t] = S.style == STYLE_BLANK ? 0 : style_band(S.style, t, &k[t]);
        if (S.style == STYLE_BLANK) k[t] = t % STYLE_PARTS;
        st[t] = S.style;
        part[t] = extra[t] ? 0 : k[t];   /* an extra track is redone below */
    }
    snprintf(U.what, sizeof U.what, "NEW FROM STYLE");
    style_apply_tracks(&S, S.style, st, part);   /* all 8: tempo, key and swing come from the style */
    for (int t = 0; t < SEQ_TRACKS; t++) {
        if (S.track[t].locked) continue;
        ROLE[t] = ROLE_ASIS;
        GOWN[t] = 0;
        RSTYLE[t] = (uint8_t)S.style;
        if (!extra[t]) continue;
        int rs, role = style_extra_role(S.style, k[t], &rs);
        if (role == ROLE_ASIS) continue;
        style_role_apply(&S, t, rs, role);
        ROLE[t] = (uint8_t)role;
        RSTYLE[t] = (uint8_t)rs;
    }
    snprintf(U.msg, sizeof U.msg, "NEW %s PATTERNS", style_name(S.style));
}

/* NEW FROM SEED: NEW FROM STYLE with the randomness started from `seed`
 * (the page hashes a word or number), so the same seed and STYLE always
 * give the same set. */
EXPORT void gv_new_from_seed(uint32_t seed) {
    uint32_t x = seed ? seed : 0x9E3779B9u;
    /* unlocked tracks start from the defaults, so nothing from before leaks in */
    static Seq fresh;
    seq_init(&fresh, send_cb, NULL);
    for (int t = 0; t < SEQ_TRACKS; t++) {
        if (S.track[t].locked) continue;
        seq_track_release(&S, t);
        uint8_t ch = S.track[t].channel, mute = S.track[t].mute, solo = S.track[t].solo;
        memcpy(fresh.track[t].slot, S.track[t].slot, sizeof fresh.track[t].slot);   /* scenes stay */
        S.track[t] = fresh.track[t];
        S.track[t].channel = ch;
        S.track[t].mute = mute;
        S.track[t].solo = solo;
        ROLE[t] = ROLE_ASIS;
        GOWN[t] = 0;
    }
    S.rng = x;
    for (int t = 0; t < SEQ_TRACKS; t++) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        S.track[t].gen.state = x ? x : 1;
    }
    for (int i = 0; i < 4; i++) seq_rand(&S);
    gv_new_from_style();
    snprintf(U.what, sizeof U.what, "NEW FROM SEED");
}

/* A new pattern on track t for its role and style. */
static void apply_role(int t) {
    int role = ROLE[t], sty = RSTYLE[t] < STYLE_COUNT ? RSTYLE[t] : 0;
    if (role == ROLE_ASIS) return;
    if (S.track[t].locked) { say_locked(); return; }
    U.track = t;
    remember("INSTRUMENT");
    GOWN[t] = 0;
    style_role_apply(&S, t, sty, role);
    snprintf(U.msg, sizeof U.msg, "T%d: %s IN %s STYLE", t + 1, style_role_name(role), style_name(sty));
}
/* NEW PATTERN: another one for the role and style, back to its own generator
 * even after GENERATE changes (or a plain roll when AS MADE). */
EXPORT void gv_reapply_role(int t) {
    if (t < 0 || t >= SEQ_TRACKS) return;
    if (ROLE[t]) apply_role(t); else roll(t);
}
EXPORT int gv_role_own(int t) { return t >= 0 && t < SEQ_TRACKS && ROLE[t] && GOWN[t]; }
EXPORT void gv_audition_note(int t, int note) {
    if (t >= 0 && t < SEQ_TRACKS && note >= 0 && note < 128) seq_audition(&S, S.track[t].channel, note, 100);
}
EXPORT int gv_role(int t) { return ROLE[t]; }
EXPORT int gv_role_style(int t) { return RSTYLE[t]; }
EXPORT const char *gv_role_name(int r) { return style_role_name(r); }

/* ---- piano roll ---- */
EXPORT int gv_poly(int t) { return S.track[t].poly; }
EXPORT int gv_in_scale(int note) { return seq_in_scale(&S, note); }
/* CHORD LOCK in the piano roll: the chord now (HARMONY's, or I when it is
 * off) and whether a note is one of its tones (root, third, fifth). */
static int chord_now(void) { return S.harm ? gen_harm_degree(&S, S.tick) : 0; }
EXPORT int gv_chord_tone(int note) {
    if (note < 0 || note > 127 || !seq_in_scale(&S, note)) return 0;
    return gen_harm_note(&S, note, chord_now(), HARM_CHORD) == note;
}
EXPORT const char *gv_chord_roman(void) { return gen_harm_roman(chord_now()); }
EXPORT int gv_base(int t) { return S.track[t].gen.base; }
EXPORT int gv_span(int t) { return S.track[t].gen.span; }
/* 2 = the step's own note, 1 = one of its chord notes (POLY tracks), 0 = no */
EXPORT int gv_roll_has(int t, int i, int note) {
    const SeqStep *st = &S.track[t].step[i];
    if (!st->on) return 0;
    if (st->note == note) return 2;
    if (!S.track[t].poly) return 0;
    return seq_step_has_note(&S, st, note) ? 1 : 0;
}
/* A click on the roll: MONO moves the step to this note (or switches it off
 * if it is there already); POLY adds or removes the note in the step's chord. */
EXPORT void gv_roll_click(int t, int i, int note) {
    SeqStep *st = &S.track[t].step[i];
    U.track = t;
    U.step = i;
    remember("PIANO ROLL");
    if (!S.track[t].poly || !st->on) {
        if (st->on && st->note == note && !seq_step_more_count(st)) { st->on = 0; return; }
        if (st->on && st->note == note) { seq_step_remove_note(&S, t, i, note); return; }
        st->note = (uint8_t)note;
        st->on = 1;
        if (!S.playing) seq_audition(&S, S.track[t].channel, note, st->vel);
        return;
    }
    if (seq_step_has_note(&S, st, note)) { seq_step_remove_note(&S, t, i, note); return; }
    int rc = seq_step_add_note(&S, t, i, note);
    if (rc < 0) say(seq_in_scale(&S, note) ? "A STEP HOLDS UP TO 4 NOTES" : "CHORD NOTES MUST BE IN THE SCALE");
    else if (!S.playing) seq_audition(&S, S.track[t].channel, note, st->vel);
}

/* ---- lanes under the piano roll: VELOCITY, CHANCE, CC ---- */
EXPORT int gv_step_prob(int t, int i) { return S.track[t].step[i].prob; }
EXPORT void gv_set_step_vel(int t, int i, int v) {
    if (t < 0 || t >= SEQ_TRACKS || i < 0 || i >= SEQ_STEPS) return;
    U.track = t; remember("VELOCITY");
    S.track[t].step[i].vel = (uint8_t)clampi(v, 1, 127);
}
EXPORT void gv_set_step_prob(int t, int i, int v) {
    if (t < 0 || t >= SEQ_TRACKS || i < 0 || i >= SEQ_STEPS) return;
    U.track = t; remember("CHANCE");
    S.track[t].step[i].prob = (uint8_t)clampi(v, 0, 100);
}
EXPORT int gv_cc_on(int t) { return S.track[t].cc_on; }
EXPORT int gv_cc_num(int t) { return S.track[t].cc_num; }
EXPORT int gv_cc_val(int t, int i) { int v = S.track[t].cc_val[i]; return v <= 127 ? v : -1; }
EXPORT void gv_set_cc(int t, int on, int num) {
    if (t < 0 || t >= SEQ_TRACKS) return;
    snprintf(U.what, sizeof U.what, "CC LANE");
    S.track[t].cc_on = on != 0;
    S.track[t].cc_num = (uint8_t)clampi(num, 0, 127);
    S.track[t].cc_last = SEQ_CC_NONE;
}
EXPORT void gv_set_cc_val(int t, int i, int v) {
    if (t < 0 || t >= SEQ_TRACKS || i < 0 || i >= SEQ_STEPS) return;
    U.track = t; remember("CC LANE");
    S.track[t].cc_val[i] = v < 0 ? SEQ_CC_NONE : (uint8_t)clampi(v, 0, 127);
    S.track[t].cc_last = SEQ_CC_NONE;
}

/* ---- CALL AND RESPONSE (LIVE tab) ----
 * gv_respond(src, dst, how, after): track dst answers track src. dst gets
 * src's length and step rate, and plays src's phrase `after` later (0 = half
 * the pattern, 1 = a bar, 2 = two beats, 3 = a beat), only in src's gaps, so
 * the two take turns. how: 0 ECHO (the same notes), 1 UP A THIRD, 2 DOWN A
 * THIRD, 3 UPSIDE DOWN (mirrored round the call's first note), 4 OCTAVE UP.
 * Locked steps of dst stay. Returns the notes written, or -1. */
EXPORT int gv_respond(int src, int dst, int how, int after) {
    if (src < 0 || src >= SEQ_TRACKS || dst < 0 || dst >= SEQ_TRACKS || src == dst) return -1;
    SeqTrack *a = &S.track[src], *b = &S.track[dst];
    if (is_drums(src) || is_drums(dst)) { say("CALL AND RESPONSE IS FOR NOTE TRACKS"); return -1; }
    if (b->locked) { U.track = dst; say_locked(); return -1; }
    U.track = dst;
    remember("ANSWER");
    int len = a->len ? a->len : 16;
    int per_bar = (SEQ_PPQN * 4) / seq_rate_ticks(a->rate);
    if (per_bar < 1) per_bar = 1;
    int shift = after == 1 ? per_bar : after == 2 ? per_bar / 2 : after == 3 ? per_bar / 4 : len / 2;
    if (shift < 1) shift = 1;
    shift %= len;
    if (!shift) shift = len > 1 ? len / 2 : 0;
    int first = -1;
    for (int i = 0; i < len && first < 0; i++) if (a->step[i].on) first = a->step[i].note;
    int d0 = first >= 0 ? gen_note_degree(&S, first) : 0;
    seq_track_release(&S, dst);
    b->len = (uint8_t)len;
    b->rate = a->rate;
    b->poly = 0;
    int n = 0;
    for (int i = 0; i < len; i++) {
        SeqStep *st = &b->step[i];
        if (st->lock) continue;
        const SeqStep *call = &a->step[(i - shift + len) % len];
        st->on = 0;
        memset(st->more, 0, sizeof st->more);
        if (!call->on || a->step[i].on) continue;   /* only in the call's gaps */
        int note = call->note;
        switch (how) {
        case 1: note = gen_step_note(&S, note, 2); break;
        case 2: note = gen_step_note(&S, note, -2); break;
        case 3: note = gen_degree_note(&S, clampi(2 * d0 - gen_note_degree(&S, note), 0, 127)); break;
        case 4: note = note + 12 <= 127 ? note + 12 : note; break;
        default: break;
        }
        *st = *call;
        st->note = (uint8_t)clampi(note, 0, 127);
        st->vel = (uint8_t)clampi(call->vel * 9 / 10, 1, 127);
        st->hold = 0;
        st->lock = 0;
        memset(st->more, 0, sizeof st->more);
        n++;
    }
    snprintf(U.msg, sizeof U.msg, "T%d ANSWERS T%d: %d NOTES", dst + 1, src + 1, n);
    return n;
}

/* ---- GROOVE (LIVE tab): timing and velocity feels written into a track ----
 * tmpl: 0 MPC 54%, 1 MPC 58%, 2 MPC 62%, 3 MPC 66% (every second step late,
 * as the MPC's swing), 4 LAID BACK, 5 PUSHED, 6 HUMAN (a little of both at
 * random), 7 DRUNK (a lot), 8 ACCENTS (strong beats, soft off-beats), 9 FLAT
 * (all offsets 0, velocities kept). amount 0..100 scales it. Note steps get
 * OFFSET and velocity; drum hits only velocity (they have no offset).
 * t < 0: every track in use. Locked tracks and steps stay. */
static int rnd(int n) { return n > 0 ? (int)(seq_rand(&S) % (uint32_t)(2 * n + 1)) - n : 0; }
static void groove_track(int t, int tmpl, int amount) {
    SeqTrack *tr = &S.track[t];
    int len = tr->len;
    for (int i = 0; i < len; i++) {
        int odd = i & 1, beat = i % 4 == 0;
        int dn = 0, dv = 0;
        switch (tmpl) {
        case 0: case 1: case 2: case 3: { static const int late[4] = {2, 4, 6, 8}; dn = odd ? late[tmpl] : 0; break; }
        case 4: dn = odd ? 5 : 3; break;
        case 5: dn = odd ? -4 : -2; break;
        case 6: dn = rnd(2); dv = rnd(8); break;
        case 7: dn = rnd(8); dv = rnd(20); break;
        case 8: dv = beat ? 18 : odd ? -14 : 0; break;
        default: break;
        }
        dn = dn * amount / 100;
        dv = dv * amount / 100;
        if (tr->type == TRACK_DRUMS) {
            for (int l = 0; l < SEQ_LANES; l++) {
                uint8_t *v = &tr->drum.vel[l][i];
                if (*v && tmpl != 9 && !(tr->drum_step_lock & (1u << i))) *v = (uint8_t)clampi(*v + dv, 1, 127);
            }
            continue;
        }
        SeqStep *st = &tr->step[i];
        if (st->lock) continue;
        st->nudge = (int8_t)(tmpl == 9 ? 0 : clampi(dn, -SEQ_MAX_NUDGE, SEQ_MAX_NUDGE));
        if (st->on && dv) st->vel = (uint8_t)clampi(st->vel + dv, 1, 127);
    }
}
EXPORT void gv_groove(int t, int tmpl, int amount) {
    remember("GROOVE");
    amount = clampi(amount, 0, 100);
    for (int k = t < 0 ? 0 : t; k < (t < 0 ? SEQ_TRACKS : t + 1) && k < SEQ_TRACKS; k++) {
        if (S.track[k].locked || (t < 0 && !track_used(k))) continue;
        groove_track(k, tmpl, amount);
    }
}

/* ---- MORPH and TEMPO GLIDE (LIVE tab) ----
 * gv_morph_to(t, k, bars): t < 0 = every track that has slot k (a scene). */
EXPORT int gv_morph_to(int t, int k, int bars) {
    int n = 0;
    for (int i = t < 0 ? 0 : t; i < (t < 0 ? SEQ_TRACKS : t + 1) && i < SEQ_TRACKS; i++) {
        if (S.track[i].locked || (k >= 0 && k < SEQ_SLOTS && !S.track[i].slot[k].used)) continue;
        seq_morph_to(&S, i, k, bars);
        n += S.track[i].morph_left > 0;
    }
    return n;
}
EXPORT int gv_morph_left(int t) { return S.track[t].morph_left; }
EXPORT int gv_morph_slot(int t) { return S.track[t].morph_slot; }
EXPORT void gv_bpm_glide(int bpm, int bars) { seq_bpm_glide(&S, bpm, bars); }
EXPORT int gv_bpm_glide_left(void) { return S.bpm_left; }
EXPORT int gv_bpm_glide_to(void) { return S.bpm_to; }

/* ---- variation (LIVE tab) ----
 * MUTATE: one pass of evolution at `amount` % on track t (or every track,
 * t < 0), with the track's EVOLVE kinds (pitch, rhythm and velocity if none
 * are ticked; never REGENERATE or the pull back). Locked tracks and locked
 * steps stay. AUTO FILL: live_set_auto_fill. */
EXPORT void gv_mutate(int t, int amount) {
    remember("MUTATE");
    for (int k = t < 0 ? 0 : t; k < (t < 0 ? SEQ_TRACKS : t + 1) && k < SEQ_TRACKS; k++) {
        SeqTrack *tr = &S.track[k];
        if (tr->locked || (t < 0 && !track_used(k))) continue;
        EvolveSettings keep = tr->evo;
        tr->evo.amount = (uint8_t)clampi(amount, 1, 100);
        tr->evo.kinds &= (uint8_t)~EVO_REGEN;
        if (!(tr->evo.kinds & (EVO_PITCH | EVO_RHYTHM | EVO_VEL | EVO_ROTATE | EVO_PROB | EVO_OFFSET))) tr->evo.kinds |= EVO_PITCH | EVO_RHYTHM | EVO_VEL;
        tr->evo.pull = 0;
        gen_evolve_bar(&S, k);
        tr->evo = keep;
    }
}
EXPORT int gv_auto_fill(void) { return S.live.fill_every; }
EXPORT int gv_auto_fill_all(void) { return S.live.fill_all; }
EXPORT void gv_set_auto_fill(int every, int all) { live_set_auto_fill(&S, every, all); }
/* SCENE LAUNCH (ARRANGE tab): live_set_launch; gv_launch_note sends scene k's note now. */
EXPORT int gv_launch_ch(void) { return S.live.launch_ch; }
EXPORT int gv_launch_base(void) { return S.live.launch_base; }
EXPORT void gv_set_launch(int ch, int base) { live_set_launch(&S, ch, base); }
EXPORT void gv_launch_note(int k) { live_launch_note(&S, k); }

/* ---- a MIDI keyboard into the pattern (browser only) ----
 * gv_rec_note writes a played note into track t. Playing: on the step nearest
 * to when it was played (`ahead` = how many ticks the engine has already run
 * past that moment, as the page works ahead of time). Stopped: on the
 * selected step, which then moves on one (step record). `chord` = another
 * key is still held: the note joins the step written last (POLY tracks), or
 * replaces it. Drum tracks: the note picks the lane with that DRUM MAP note.
 * Returns the step written, or -1. */
static int rec_last = -1;
EXPORT int gv_rec_note(int t, int note, int vel, int ahead, int chord) {
    if (t < 0 || t >= SEQ_TRACKS || note < 0 || note > 127) return -1;
    SeqTrack *tr = &S.track[t];
    int len = tr->len ? tr->len : 1;
    int i;
    U.track = t;
    if (chord && rec_last >= 0 && rec_last < len) i = rec_last;
    else if (S.playing && !S.live.count_left) {
        int64_t at = (int64_t)S.tick - 1 - (ahead > 0 ? ahead : 0) - (int64_t)tr->origin;
        int tps = seq_track_tps(tr);
        if (at < 0) at = 0;
        i = (int)(((at + tps / 2) / tps) % len);
    } else {
        i = U.step % len;
        U.step = (i + 1) % len;
    }
    vel = clampi(vel, 1, 127);
    if (is_drums(t)) {
        int l = -1;
        for (int k = 0; k < SEQ_LANES; k++) if (S.lane_note[k] == note) { l = k; break; }
        if (l < 0) { snprintf(U.msg, sizeof U.msg, "NOTE %d IS NOT IN THE DRUM MAP", note); if (!S.playing) U.step = i; return -1; }
        remember("RECORD");
        SeqDrums *d = &tr->drum;
        d->vel[l][i] = (uint8_t)vel;
        d->prob[l][i] = 100;
        d->rat[l][i] = d->cond[l][i] = 0;
        U.lane = l;
    } else {
        SeqStep *st = &tr->step[i];
        remember("RECORD");
        if (chord && i == rec_last && st->on && tr->poly) {
            if (!seq_step_has_note(&S, st, note) && seq_step_add_note(&S, t, i, note) < 0) say("A STEP HOLDS UP TO 4 NOTES, IN THE SCALE");
        } else {
            st->on = 1;
            st->note = (uint8_t)note;
            st->vel = (uint8_t)vel;
            if (!st->prob) st->prob = 100;
            memset(st->more, 0, sizeof st->more);
        }
    }
    rec_last = i;
    return i;
}
EXPORT void gv_rec_reset(void) { rec_last = -1; }
/* ---- settings for the page's menus, number boxes and faders ----
 *
 * Every setting has an id (P_*). The page asks for its kind, range, name and
 * value (gv_param), and sets it straight to a number (gv_set). Where the
 * handheld changes a value with an engine function that takes a step (+1/-1),
 * the setter passes the difference, so the engine's own rules still apply. */
enum { K_NUM, K_CHOICE, K_TOGGLE };
enum { G_SONG, G_TRACK, G_GEN, G_EVOLVE, G_STEP, G_MOD };
enum {
    /* song */
    P_BPM, P_SWING, P_SCALE, P_ROOT, P_KEYMODE, P_HARM, P_HARM_BARS, P_REALIGN,
    /* track */
    P_TYPE, P_CHANNEL, P_LENGTH, P_RATE, P_VOICES, P_FOLLOW, P_CHORD, P_SWELL, P_SWELL_DEPTH, P_REST, P_SHUFFLE, P_OFFGRID,
    P_CHAIN, P_CHAIN_BARS, P_MORPH,
    /* generate */
    P_GEN, P_P0, P_P1, P_P2, P_P3, P_BASE, P_SPAN,
    P_BUSY, P_ELANE, P_EHITS, P_EROT,
    P_XFORM, P_XAMT,
    /* evolve */
    P_EVERY, P_AMOUNT, P_EVO0, P_EVO_LAST = P_EVO0 + 7, P_MINHITS, P_MAXHITS, P_PULL,
    /* step (note track) */
    P_ON, P_NOTE, P_VEL, P_GATE, P_HOLD, P_NUDGE, P_PROB, P_LOCK, P_SCHORD, P_RATCHET, P_COND,
    /* step (drum track: the selected lane's hit) */
    P_DLANE, P_DVEL, P_DPROB, P_DRAT, P_DCOND,
    /* track: instrument and style */
    P_ROLE, P_RSTYLE,
    /* MOD card: the handheld's modulation (mod.h), LFOs sending MIDI CC */
    P_MOD_ON, P_LFO, P_LWAVE, P_LSYNC, P_LRATE, P_LPHASE, P_LHOLD, P_LSTOPHOLD,
    P_DEST, P_DON, P_DLFO, P_DTO, P_DCC, P_DLO, P_DHI, P_DINV,
    P_COUNT
};
static const int SWELL_BARS[6] = {0, 2, 4, 8, 16, 32};
static const int CHAIN_BARS[5] = {1, 2, 4, 8, 16};
static const int EVERY[8] = {0, 1, 2, 4, 8, 16, 32, 64};
static const int REALIGN_BARS[8] = {0, 1, 2, 4, 8, 16, 32, 64};
static const int HARM_BARS[4] = {1, 2, 4, 8};
static const uint8_t EVO_BITS[8] = {EVO_PITCH, EVO_RHYTHM, EVO_VEL, EVO_ROTATE, EVO_REGEN, EVO_PROB, EVO_OFFSET, EVO_TRIG};
static const char *EVO_NAMES[8] = {"PITCH", "RHYTHM", "VELOCITY", "ROTATE", "REGENERATE", "CHANCE", "OFFSET", "RATCHET + COND"};
static const char *ROOTS[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

static int index_of(const int *list, int n, int v) {
    for (int i = 0; i < n; i++) if (list[i] >= v) return i;
    return n - 1;
}

static int P_KIND, P_MIN, P_MAX, P_GROUP, P_SHOW;

/* Fills the kind, range, group and whether it applies now; LABEL gets the name. */
static void meta(int id) {
    const SeqTrack *tr = &S.track[U.track];
    const GenSettings *g = &tr->gen;
    int drums = tr->type == TRACK_DRUMS;
    P_KIND = K_NUM; P_MIN = 0; P_MAX = 100; P_SHOW = 1;
    const char *n = "";
    if (id >= P_MOD_ON) P_GROUP = G_MOD;
    else if (id == P_ROLE || id == P_RSTYLE) P_GROUP = G_TRACK;
    else if (id <= P_REALIGN) P_GROUP = G_SONG;
    else if (id <= P_MORPH) P_GROUP = G_TRACK;
    else if (id <= P_XAMT) P_GROUP = G_GEN;
    else if (id <= P_PULL) P_GROUP = G_EVOLVE;
    else P_GROUP = G_STEP;
    switch (id) {
    case P_BPM: n = "TEMPO (BPM)"; P_MIN = 30; P_MAX = 300; break;
    case P_SWING: n = "SWING"; P_MAX = SEQ_MAX_SWING; break;
    case P_SCALE: n = "SCALE"; P_KIND = K_CHOICE; P_MAX = scale_count() - 1; break;
    case P_ROOT: n = "KEY"; P_KIND = K_CHOICE; P_MAX = 11; break;
    case P_KEYMODE: n = "KEY CHANGE"; P_KIND = K_CHOICE; P_MAX = 2; break;
    case P_HARM: n = "HARMONY"; P_KIND = K_CHOICE; P_MAX = HP_COUNT - 1; break;
    case P_HARM_BARS: n = "BARS PER CHORD"; P_KIND = K_CHOICE; P_MAX = 3; P_SHOW = S.harm != 0; break;
    case P_REALIGN: n = "REALIGN ALL TRACKS"; P_KIND = K_CHOICE; P_MAX = 7; break;
    case P_TYPE: n = "TYPE"; P_KIND = K_CHOICE; P_MAX = 1; break;
    case P_CHANNEL: n = "MIDI CHANNEL"; P_MIN = 1; P_MAX = 16; break;
    case P_LENGTH: n = "LENGTH (STEPS)"; P_MIN = 1; P_MAX = SEQ_STEPS; break;
    case P_RATE: n = "STEP RATE"; P_KIND = K_CHOICE; P_MAX = SEQ_RATES - 1; break;
    case P_VOICES: n = "VOICES"; P_KIND = K_CHOICE; P_MAX = 1; P_SHOW = !drums; break;
    case P_FOLLOW: n = "FOLLOWS HARMONY"; P_KIND = K_CHOICE; P_MAX = HARM_COUNT - 1;
        P_SHOW = !drums && !style_part_is_drums(tr->style, tr->part); break;
    case P_CHORD: n = "CHORD ON EVERY NOTE"; P_KIND = K_CHOICE; P_MAX = CHORD_COUNT - 1; P_SHOW = !drums; break;
    case P_SWELL: n = "SWELL"; P_KIND = K_CHOICE; P_MAX = 5; break;
    case P_SWELL_DEPTH: n = "SWELL DEPTH %"; P_SHOW = tr->swell != 0; break;
    case P_REST: n = "RESTS (% A BAR)"; break;
    case P_SHUFFLE: n = "SHUFFLE (TICKS)"; P_MAX = SEQ_MAX_NUDGE; break;
    case P_OFFGRID: n = "NEVER ON GRID"; P_KIND = K_TOGGLE; P_MAX = 1; break;
    case P_CHAIN: n = "CHAIN SLOTS"; P_KIND = K_CHOICE; P_MIN = 1; P_MAX = SEQ_SLOTS; break;
    case P_CHAIN_BARS: n = "BARS PER SLOT"; P_KIND = K_CHOICE; P_MAX = 4; P_SHOW = tr->chain_len > 1; break;
    case P_MORPH: n = "CHANGE BY (0 = JUMP)"; P_SHOW = tr->chain_len > 1; break;
    case P_GEN: n = "GENERATOR"; P_KIND = K_CHOICE; P_MAX = GEN_COUNT - 1; P_SHOW = !drums; break;
    case P_P0: case P_P1: case P_P2: case P_P3: {
        int k = id - P_P0;
        P_SHOW = !drums && k < gen_param_count(g->type);
        if (P_SHOW) { n = gen_param_name(g->type, k); P_MIN = gen_param_min(g->type, k); P_MAX = gen_param_max(g->type, k); }
        break;
    }
    case P_BASE: n = "LOWEST NOTE"; P_MAX = 115; P_SHOW = !drums; break;
    case P_SPAN: n = "RANGE (OCTAVES)"; P_MIN = 1; P_MAX = 4; P_SHOW = !drums; break;
    case P_BUSY: n = "BUSY %"; P_SHOW = drums; break;
    case P_ELANE: n = "EUCLID LANE"; P_KIND = K_CHOICE; P_MAX = SEQ_LANES - 1; P_SHOW = drums; break;
    case P_EHITS: n = "EUCLID HITS (0 = KIT)"; P_MAX = tr->len; P_SHOW = drums; break;
    case P_EROT: n = "EUCLID ROTATE"; P_MAX = tr->len - 1; P_SHOW = drums && tr->euc_hits[U.lane]; break;
    case P_XFORM: n = "TRANSFORM"; P_KIND = K_CHOICE; P_MAX = XF_COUNT - 1; break;
    case P_XAMT: n = "BY"; P_MIN = -16; P_MAX = 16;
        P_SHOW = !(U.xf_op == XF_REVERSE || U.xf_op == XF_INVERT || U.xf_op == XF_CLEAR || U.xf_op == XF_GRID || U.xf_op == XF_CHORD); break;
    case P_EVERY: n = "EVOLVE"; P_KIND = K_CHOICE; P_MAX = 7; break;
    case P_AMOUNT: n = "AMOUNT %"; break;
    case P_MINHITS: n = "MIN HITS"; P_MAX = SEQ_STEPS; break;
    case P_MAXHITS: n = "MAX HITS (0 = ANY)"; P_MAX = SEQ_STEPS; break;
    case P_PULL: n = "PULL TO ANCHOR %"; P_SHOW = tr->has_anchor; break;
    case P_ON: n = "ON"; P_KIND = K_TOGGLE; P_MAX = 1; P_SHOW = !drums; break;
    case P_NOTE: n = "NOTE"; P_MAX = 127; P_SHOW = !drums; break;
    case P_VEL: n = "VELOCITY"; P_MIN = 1; P_MAX = 127; P_SHOW = !drums; break;
    case P_GATE: n = "GATE %"; P_MIN = 5; P_MAX = 100; P_SHOW = !drums; break;
    case P_HOLD: n = "HOLD (EXTRA STEPS)"; P_MAX = SEQ_MAX_HOLD; P_SHOW = !drums; break;
    case P_NUDGE: n = "OFFSET (TICKS)"; P_MIN = -SEQ_MAX_NUDGE; P_MAX = SEQ_MAX_NUDGE; P_SHOW = !drums; break;
    case P_PROB: n = "CHANCE %"; P_SHOW = !drums; break;
    case P_LOCK: n = "LOCK"; P_KIND = K_TOGGLE; P_MAX = 1; P_SHOW = !drums; break;
    case P_SCHORD: n = "CHORD"; P_KIND = K_CHOICE; P_MAX = CHORD_COUNT - 1; P_SHOW = !drums; break;
    case P_RATCHET: n = "RATCHET"; P_MIN = 1; P_MAX = SEQ_MAX_RATCHET; P_SHOW = !drums; break;
    case P_COND: n = "CONDITION"; P_KIND = K_CHOICE; P_MAX = COND_COUNT - 1; P_SHOW = !drums; break;
    case P_ROLE: n = "INSTRUMENT"; P_KIND = K_CHOICE; P_MAX = ROLE_COUNT - 1; break;
    case P_RSTYLE: n = "INSTRUMENT STYLE"; P_KIND = K_CHOICE; P_MAX = style_count() - 1; P_SHOW = ROLE[U.track] != ROLE_ASIS; break;
    case P_DLANE: n = "LANE"; P_KIND = K_CHOICE; P_MAX = SEQ_LANES - 1; P_SHOW = drums; break;
    case P_MOD_ON: n = "MODULATION ON"; P_KIND = K_TOGGLE; P_MAX = 1; break;
    case P_LFO: n = "LFO"; P_KIND = K_CHOICE; P_MAX = MOD_LFOS - 1; break;
    case P_LWAVE: n = "WAVE"; P_KIND = K_CHOICE; P_MAX = WAVE_COUNT - 1; break;
    case P_LSYNC: n = "SYNC TO TEMPO"; P_KIND = K_TOGGLE; P_MAX = 1; break;
    case P_LRATE: n = "CYCLE"; P_KIND = K_CHOICE; P_MAX = mod_rate_count(S.mod.lfo[U.lfo].sync) - 1; break;
    case P_LPHASE: n = "START PHASE %"; P_MAX = 95; break;
    case P_LHOLD: n = "PAUSED"; P_KIND = K_TOGGLE; P_MAX = 1; break;
    case P_LSTOPHOLD: n = "PAUSE WHILE STOPPED"; P_KIND = K_TOGGLE; P_MAX = 1; break;
    case P_DEST: n = "DESTINATION"; P_KIND = K_CHOICE; P_MAX = MOD_DESTS - 1; break;
    case P_DON: n = "SENDING"; P_KIND = K_TOGGLE; P_MAX = 1; break;
    case P_DLFO: n = "FROM LFO"; P_KIND = K_CHOICE; P_MAX = MOD_LFOS - 1; break;
    case P_DTO: n = "SENDS TO"; P_KIND = K_CHOICE; P_MAX = TO_COUNT - 1; break;
    case P_DCC: n = "CC NUMBER"; P_MAX = 119; break;
    case P_DLO: n = "LOW"; P_MAX = 127; break;
    case P_DHI: n = "HIGH"; P_MAX = 127; break;
    case P_DINV: n = "UPSIDE DOWN"; P_KIND = K_TOGGLE; P_MAX = 1; break;
    case P_DVEL: n = "VELOCITY (0 = NO HIT)"; P_MAX = 127; P_SHOW = drums; break;
    case P_DPROB: n = "CHANCE %"; P_SHOW = drums && tr->drum.vel[U.lane][U.step]; break;
    case P_DRAT: n = "RATCHET"; P_MIN = 1; P_MAX = SEQ_MAX_RATCHET; P_SHOW = drums && tr->drum.vel[U.lane][U.step]; break;
    case P_DCOND: n = "CONDITION"; P_KIND = K_CHOICE; P_MAX = COND_COUNT - 1; P_SHOW = drums && tr->drum.vel[U.lane][U.step]; break;
    default: if (id >= P_EVO0 && id <= P_EVO_LAST) { n = EVO_NAMES[id - P_EVO0]; P_KIND = K_TOGGLE; P_MAX = 1; } break;
    }
    snprintf(LABEL, sizeof LABEL, "%s", n);
}

static int get(int id) {
    const SeqTrack *tr = &S.track[U.track];
    const SeqStep *st = &tr->step[U.step];
    const SeqDrums *d = &tr->drum;
    switch (id) {
    case P_BPM: return S.bpm;
    case P_SWING: return S.swing;
    case P_SCALE: return S.scale;
    case P_ROOT: return S.key_next >= 0 ? S.key_next : S.root;
    case P_KEYMODE: return U.snap;
    case P_HARM: return S.harm;
    case P_HARM_BARS: return index_of(HARM_BARS, 4, S.harm_bars);
    case P_REALIGN: return index_of(REALIGN_BARS, 8, S.realign);
    case P_TYPE: return tr->type;
    case P_CHANNEL: return tr->channel + 1;
    case P_LENGTH: return tr->len;
    case P_RATE: return tr->rate;
    case P_VOICES: return tr->poly;
    case P_FOLLOW: return tr->harm_mode;
    case P_CHORD: return tr->chord;
    case P_SWELL: return index_of(SWELL_BARS, 6, tr->swell);
    case P_SWELL_DEPTH: return tr->swell_depth;
    case P_REST: return tr->rest;
    case P_SHUFFLE: return tr->shuffle;
    case P_OFFGRID: return tr->offgrid;
    case P_CHAIN: return tr->chain_len > 1 ? tr->chain_len : 1;
    case P_CHAIN_BARS: return index_of(CHAIN_BARS, 5, tr->chain_bars);
    case P_MORPH: return tr->chain_morph;
    case P_GEN: return tr->gen.type;
    case P_P0: case P_P1: case P_P2: case P_P3: return tr->gen.p[id - P_P0];
    case P_BASE: return tr->gen.base;
    case P_SPAN: return tr->gen.span;
    case P_BUSY: return tr->drum_busy;
    case P_ELANE: return U.lane;
    case P_EHITS: return tr->euc_hits[U.lane];
    case P_EROT: return tr->euc_rot[U.lane];
    case P_XFORM: return U.xf_op;
    case P_XAMT: return U.xf_amt;
    case P_EVERY: return index_of(EVERY, 8, tr->evo.every);
    case P_AMOUNT: return tr->evo.amount;
    case P_MINHITS: return tr->evo.min_hits;
    case P_MAXHITS: return tr->evo.max_hits;
    case P_PULL: return tr->evo.pull;
    case P_ON: return st->on;
    case P_NOTE: return st->note;
    case P_VEL: return st->vel;
    case P_GATE: return st->gate;
    case P_HOLD: return st->hold;
    case P_NUDGE: return st->nudge;
    case P_PROB: return st->prob;
    case P_LOCK: return st->lock;
    case P_SCHORD: { int sh = seq_step_chord_shape(&S, st); return sh < 0 ? 0 : sh; }
    case P_RATCHET: return st->ratchet < 1 ? 1 : st->ratchet;
    case P_COND: return st->cond;
    case P_ROLE: return ROLE[U.track];
    case P_RSTYLE: return RSTYLE[U.track];
    case P_DLANE: return U.lane;
    case P_DVEL: return d->vel[U.lane][U.step];
    case P_DPROB: return d->prob[U.lane][U.step];
    case P_DRAT: return d->rat[U.lane][U.step] < 1 ? 1 : d->rat[U.lane][U.step];
    case P_DCOND: return d->cond[U.lane][U.step];
    case P_MOD_ON: return S.mod.on;
    case P_LFO: return U.lfo;
    case P_LWAVE: return S.mod.lfo[U.lfo].wave;
    case P_LSYNC: return S.mod.lfo[U.lfo].sync;
    case P_LRATE: return S.mod.lfo[U.lfo].rate;
    case P_LPHASE: return S.mod.lfo[U.lfo].phase;
    case P_LHOLD: return S.mod.lfo[U.lfo].hold;
    case P_LSTOPHOLD: return S.mod.lfo[U.lfo].stop_hold;
    case P_DEST: return U.dest;
    case P_DON: return S.mod.dest[U.dest].on;
    case P_DLFO: return S.mod.dest[U.dest].lfo;
    case P_DTO: return S.mod.dest[U.dest].to;
    case P_DCC: return S.mod.dest[U.dest].cc;
    case P_DLO: return S.mod.dest[U.dest].lo;
    case P_DHI: return S.mod.dest[U.dest].hi;
    case P_DINV: return S.mod.dest[U.dest].inv;
    default: if (id >= P_EVO0 && id <= P_EVO_LAST) return (tr->evo.kinds & EVO_BITS[id - P_EVO0]) != 0;
    }
    return 0;
}

static void set(int id, int v) {
    Seq *s = &S;
    int t = U.track, i = U.step, l = U.lane;
    SeqTrack *tr = &s->track[t];
    SeqStep *st = &tr->step[i];
    meta(id);
    v = clampi(v, P_MIN, P_MAX);
    int d = v - get(id);
    if (d && ROLE[t] && !GOWN[t] && !tr->locked &&
        ((id >= P_GEN && id <= P_SPAN) || id == P_BUSY || id == P_EHITS || id == P_EROT)) {
        GOWN[t] = 1;   /* ROLL now uses these GENERATE settings */
        snprintf(U.msg, sizeof U.msg, "T%d OWN GENERATOR: TRACK > NEW PATTERN GOES BACK", t + 1);
    }
    switch (id) {
    case P_BPM: s->bpm = v; break;
    case P_SWING: s->swing = v; break;
    case P_SCALE: remember("SCALE"); seq_set_scale(s, v, s->root, U.snap != 0); break;
    case P_ROOT:
        remember("KEY");
        if (U.snap == 2) { gen_key_move_at_bar(s, v); if (s->key_next == s->root) s->key_next = -1; }
        else seq_set_scale(s, s->scale, v, U.snap);
        break;
    case P_KEYMODE: U.snap = v; break;
    case P_HARM: s->harm = v; if (v == HP_DRIFT) s->harm_drift = 0; break;
    case P_HARM_BARS: s->harm_bars = HARM_BARS[v]; break;
    case P_REALIGN: s->realign = REALIGN_BARS[v]; break;
    case P_TYPE: if (d) seq_track_type(s, t, v); break;
    case P_CHANNEL: seq_track_channel(s, t, d); break;
    case P_LENGTH: seq_track_len(s, t, d); if (U.step >= tr->len) U.step = tr->len - 1; break;
    case P_RATE: seq_track_rate(s, t, d); break;
    case P_VOICES: if (d) seq_track_poly(s, t, v); break;
    case P_FOLLOW: seq_track_release(s, t); tr->harm_mode = (uint8_t)v; break;
    case P_CHORD: tr->chord = (uint8_t)v; break;
    case P_SWELL: tr->swell = (uint8_t)SWELL_BARS[v]; if (tr->swell && !tr->swell_depth) tr->swell_depth = 30; break;
    case P_SWELL_DEPTH: tr->swell_depth = (uint8_t)v; break;
    case P_REST: tr->rest = (uint8_t)v; break;
    case P_SHUFFLE: seq_track_shuffle(s, t, d); break;
    case P_OFFGRID: seq_track_offgrid(s, t, v); break;
    case P_CHAIN:
        for (int k = 0; k < SEQ_SLOTS; k++) tr->chain[k] = (uint8_t)k;
        tr->chain_len = (uint8_t)(v > 1 ? v : 0);
        if (tr->chain_pos >= v) tr->chain_pos = 0;
        break;
    case P_CHAIN_BARS: tr->chain_bars = (uint8_t)CHAIN_BARS[v]; break;
    case P_MORPH: tr->chain_morph = (uint8_t)v; break;
    case P_GEN: if (d) gen_set_type(s, t, v); break;
    case P_P0: case P_P1: case P_P2: case P_P3: tr->gen.p[id - P_P0] = (uint8_t)v; break;
    case P_BASE: tr->gen.base = (uint8_t)v; break;
    case P_SPAN: tr->gen.span = (uint8_t)v; break;
    case P_BUSY: tr->drum_busy = (uint8_t)v; break;
    case P_ELANE: case P_DLANE: U.lane = v; break;
    case P_EHITS: case P_EROT:
        if (tr->drum_lock & (1 << l)) { say("LANE LOCKED"); break; }
        if (tr->locked) { say_locked(); break; }
        remember("EUCLID LANE");
        if (id == P_EHITS) tr->euc_hits[l] = (uint8_t)v; else tr->euc_rot[l] = (uint8_t)v;
        gen_drum_euclid_lane(s, t, l);
        break;
    case P_XFORM: U.xf_op = v; break;
    case P_XAMT: U.xf_amt = v; break;
    case P_EVERY: tr->evo.every = (uint8_t)EVERY[v]; break;
    case P_AMOUNT: tr->evo.amount = (uint8_t)v; break;
    case P_MINHITS: tr->evo.min_hits = (uint8_t)v; if (tr->evo.max_hits && tr->evo.max_hits < v) tr->evo.max_hits = (uint8_t)v; break;
    case P_MAXHITS: tr->evo.max_hits = (uint8_t)(v && v < tr->evo.min_hits ? tr->evo.min_hits : v); break;
    case P_PULL: tr->evo.pull = (uint8_t)v; break;
    case P_ON: if (d) { remember("STEP"); seq_step_toggle(s, t, i); } break;
    case P_NOTE: remember("NOTE"); st->note = (uint8_t)v; st->on = 1; break;
    case P_VEL: st->vel = (uint8_t)v; break;
    case P_GATE: st->gate = (uint8_t)v; break;
    case P_HOLD: seq_step_hold(s, t, i, d); break;
    case P_NUDGE: seq_step_nudge(s, t, i, d); break;
    case P_PROB: st->prob = (uint8_t)v; break;
    case P_LOCK: st->lock = (uint8_t)v; break;
    case P_SCHORD:
        seq_step_set_chord(s, t, i, v);
        if (!tr->poly && seq_step_more_count(st)) { seq_track_poly(s, t, 1); say("TRACK SET TO POLY TO PLAY CHORDS"); }
        break;
    case P_RATCHET: seq_step_ratchet(s, t, i, d); break;
    case P_COND: st->cond = (uint8_t)v; break;
    case P_DVEL: {
        uint8_t *dv = &tr->drum.vel[l][i];
        if (!v) *dv = 0;
        else if (!*dv) { seq_drum_toggle(s, t, l, i); *dv = (uint8_t)v; }
        else *dv = (uint8_t)v;
        break;
    }
    case P_DPROB: if (tr->drum.vel[l][i]) tr->drum.prob[l][i] = (uint8_t)v; break;
    case P_ROLE: if (d || v) { if (ROLE[t] == ROLE_ASIS && v) RSTYLE[t] = (uint8_t)S.style; ROLE[t] = (uint8_t)v; apply_role(t); } break;
    case P_RSTYLE: if (d) { RSTYLE[t] = (uint8_t)v; apply_role(t); } break;
    case P_DRAT: seq_drum_ratchet(s, t, l, i, d); break;
    case P_DCOND: if (tr->drum.vel[l][i]) tr->drum.cond[l][i] = (uint8_t)v; break;
    case P_MOD_ON: s->mod.on = (uint8_t)v; for (int k = 0; k < MOD_DESTS; k++) mod_touch(&s->mod, k); break;
    case P_LFO: U.lfo = v; break;
    case P_LWAVE: s->mod.lfo[U.lfo].wave = (uint8_t)v; break;
    case P_LSYNC: {
        ModLfo *lf = &s->mod.lfo[U.lfo];
        if (d) { lf->sync = (uint8_t)v; lf->rate = (uint8_t)clampi(lf->rate, 0, mod_rate_count(v) - 1); }
        break;
    }
    case P_LRATE: s->mod.lfo[U.lfo].rate = (uint8_t)v; break;
    case P_LPHASE: s->mod.lfo[U.lfo].phase = (uint8_t)v; break;
    case P_LHOLD: s->mod.lfo[U.lfo].hold = (uint8_t)v; break;
    case P_LSTOPHOLD: s->mod.lfo[U.lfo].stop_hold = (uint8_t)v; break;
    case P_DEST: U.dest = v; break;
    case P_DON: case P_DLFO: case P_DTO: case P_DCC: case P_DINV: {
        ModDest *md = &s->mod.dest[U.dest];
        if (id == P_DON) md->on = (uint8_t)v;
        else if (id == P_DLFO) md->lfo = (uint8_t)v;
        else if (id == P_DTO) md->to = (uint8_t)v;
        else if (id == P_DCC) { if (mod_cc_reserved(v)) { say("THAT CC IS RESERVED: PICK ANOTHER"); break; } md->cc = (uint8_t)v; }
        else md->inv = (uint8_t)v;
        mod_touch(&s->mod, U.dest);
        break;
    }
    case P_DLO: mod_set_lo(&s->mod, U.dest, v); mod_touch(&s->mod, U.dest); break;
    case P_DHI: mod_set_hi(&s->mod, U.dest, v); mod_touch(&s->mod, U.dest); break;
    default: if (id >= P_EVO0 && id <= P_EVO_LAST) { if (v) tr->evo.kinds |= EVO_BITS[id - P_EVO0]; else tr->evo.kinds &= (uint8_t)~EVO_BITS[id - P_EVO0]; } break;
    }
}

/* The text of value v of setting id (a menu entry, or a number with its unit). */
static void text(int id, int v, char *out) {
    const SeqTrack *tr = &S.track[U.track];
    char tmp[16];
    out[0] = 0;
    switch (id) {
    case P_SCALE: snprintf(out, 24, "%s", scale_name(v)); break;
    case P_ROLE: snprintf(out, 24, "%s", style_role_name(v)); break;
    case P_RSTYLE: snprintf(out, 24, "%s", style_name(v)); break;
    case P_ROOT: snprintf(out, 24, "%s", ROOTS[v % 12]); break;
    case P_KEYMODE: { static const char *K[3] = {"KEEP NOTES", "SNAP NOTES INTO KEY", "MOVE ALL NOTES (AT BAR)"}; snprintf(out, 24, "%s", K[v % 3]); break; }
    case P_HARM: snprintf(out, 24, "%s", gen_harm_name(v)); break;
    case P_HARM_BARS: snprintf(out, 24, "%d", HARM_BARS[v]); break;
    case P_REALIGN: if (v) snprintf(out, 24, "EVERY %d BAR%s", REALIGN_BARS[v], v > 1 ? "S" : ""); else snprintf(out, 24, "NEVER"); break;
    case P_TYPE: snprintf(out, 24, "%s", v ? "DRUMS (8 LANES)" : "NOTES"); break;
    case P_RATE: snprintf(out, 24, "%s%s", seq_rate_name(v), v == SEQ_RATE_16 ? " (NORMAL)" : ""); break;
    case P_VOICES: snprintf(out, 24, "%s", v ? "POLY" : "MONO"); break;
    case P_FOLLOW: snprintf(out, 24, "%s", gen_harm_mode_name(v)); break;
    case P_CHORD: case P_SCHORD: snprintf(out, 24, "%s", gen_chord_name(v)); break;
    case P_SWELL: if (v) snprintf(out, 24, "OVER %d BARS", SWELL_BARS[v]); else snprintf(out, 24, "OFF"); break;
    case P_SHUFFLE: case P_NUDGE: snprintf(out, 24, "%d%% OF A STEP", (abs(v) * 100 + 12) / SEQ_TICKS_PER_STEP); break;
    case P_CHAIN: if (v > 1) snprintf(out, 24, "1 TO %d", v); else snprintf(out, 24, "OFF"); break;
    case P_CHAIN_BARS: snprintf(out, 24, "%d", CHAIN_BARS[v]); break;
    case P_GEN: snprintf(out, 24, "%s", gen_name(v)); break;
    case P_P0: case P_P1: case P_P2: case P_P3: gen_param_text(tr->gen.type, id - P_P0, v, tmp); snprintf(out, 24, "%s", tmp); break;
    case P_BASE: case P_NOTE: seq_note_name(v, tmp); snprintf(out, 24, "%s", tmp); break;
    case P_ELANE: case P_DLANE: snprintf(out, 24, "%s", gv_lane_name(v)); break;
    case P_XFORM: snprintf(out, 24, "%s", gen_xform_name(v)); break;
    case P_EVERY: if (v) snprintf(out, 24, "EVERY %d BAR%s", EVERY[v], v > 1 ? "S" : ""); else snprintf(out, 24, "OFF"); break;
    case P_HOLD: if (v) snprintf(out, 24, "+%d STEP%s", v, v > 1 ? "S" : ""); else snprintf(out, 24, "OFF"); break;
    case P_RATCHET: case P_DRAT: if (v > 1) snprintf(out, 24, "x%d", v); else snprintf(out, 24, "OFF"); break;
    case P_COND: case P_DCOND: seq_cond_name(v, tmp); snprintf(out, 24, "%s", tmp); break;
    case P_LFO: case P_DLFO: snprintf(out, 24, "LFO %d", v + 1); break;
    case P_LWAVE: snprintf(out, 24, "%s", mod_wave_name(v)); break;
    case P_LRATE: mod_rate_name(S.mod.lfo[U.lfo].sync, v, tmp, sizeof tmp); snprintf(out, 24, "%s", tmp); break;
    case P_DEST: {
        const ModDest *md = &S.mod.dest[v];
        snprintf(out, 32, "%d: CC %d%s", v + 1, md->cc, md->on ? " (ON)" : "");
        break;
    }
    case P_DTO: mod_to_name(v, tmp, sizeof tmp); snprintf(out, 24, "%s", tmp); break;
    case P_DCC: { const char *g = mod_gm_cc(v); snprintf(out, 24, "%s", g ? g : ""); break; }
    default: break;
    }
}

EXPORT int gv_param_count(void) { return P_COUNT; }
/* Fills gv_label() with the name; returns the value. */
EXPORT int gv_param(int id) { meta(id); return get(id); }
EXPORT int gv_param_kind(void) { return P_KIND; }
EXPORT int gv_param_min(void) { return P_MIN; }
EXPORT int gv_param_max(void) { return P_MAX; }
EXPORT int gv_param_group(void) { return P_GROUP; }
EXPORT int gv_param_shown(void) { return P_SHOW; }
EXPORT const char *gv_param_text(int id, int v) { text(id, v, VAL); return VAL; }
EXPORT void gv_set(int id, int v) { if (id >= 0 && id < P_COUNT) set(id, v); }
/* KEYS > TRANSPOSE / SET KEY: a key's note sets KEY. move = 1 moves every
 * note there at the next bar line (MOVE ALL NOTES); 0 uses KEY CHANGE. */
EXPORT void gv_key_from_note(int note, int move) {
    int keep = U.snap;
    if (move) U.snap = 2;
    set(P_ROOT, ((note % 12) + 12) % 12);
    U.snap = keep;
}


/* ---- LIVE and ARRANGE (the handheld's M > LIVE pages, live.c) ----
 * LIVE: per-track DENSITY (-100 thinner .. +100 busier, the pattern is not
 * changed) and FILL while held; scenes = pattern slot k of every track,
 * stored at once and queued to the next switch bar (QUANT bars). ARRANGE:
 * up to 16 sections (scene, bars, fill on the last bar), played from Start. */
EXPORT int gv_density(int t) { return S.live.density[clampi(t, 0, SEQ_TRACKS - 1)]; }
EXPORT void gv_set_density(int t, int v) { t = clampi(t, 0, SEQ_TRACKS - 1); live_density(&S, t, clampi(v, -100, 100) - S.live.density[t]); }
EXPORT void gv_fill(int t, int on) { live_fill(&S, t, on); }
EXPORT int gv_filling(int t) { return ((S.live.fill | S.live.fill_auto) >> clampi(t, 0, SEQ_TRACKS - 1)) & 1; }
EXPORT int gv_scene_tracks(int k) { return live_scene_tracks(&S, k); }
EXPORT void gv_scene_store(int k) {
    snprintf(U.what, sizeof U.what, "STORE SCENE %d", k + 1);
    live_scene_store(&S, k);
    if (S.arr.scene[k].custom) snprintf(U.msg, sizeof U.msg, "SCENE %d STORED: EACH PLAYING TRACK INTO ITS SLOT", k + 1);
    else snprintf(U.msg, sizeof U.msg, "SCENE %d STORED: SLOT %d OF EVERY TRACK", k + 1, k + 1);
}
EXPORT int gv_scene_queue(int k) {
    snprintf(U.what, sizeof U.what, "SCENE %d", k + 1);
    return live_queue_scene(&S, k);
}
/* The scene table on the ARRANGE tab: which tracks play in scene k, and
 * which of their slots (live.h). */
EXPORT int gv_scene_custom(int k) { return k >= 0 && k < LIVE_SCENES && S.arr.scene[k].custom; }
EXPORT int gv_scene_on(int k, int t) { return live_scene_on(&S, k, t); }
EXPORT int gv_scene_slot(int k, int t) { return live_scene_slot(&S, k, t); }
EXPORT void gv_scene_set(int k, int t, int on, int slot) {
    snprintf(U.what, sizeof U.what, "SCENE %d TABLE", k + 1);
    live_scene_set(&S, k, t, on, slot);
}
EXPORT void gv_scene_reset(int k) {
    snprintf(U.what, sizeof U.what, "SCENE %d TABLE", k + 1);
    live_scene_reset(&S, k);
    snprintf(U.msg, sizeof U.msg, "SCENE %d: SLOT %d OF EVERY TRACK AGAIN", k + 1, k + 1);
}
EXPORT int gv_track_slot_used(int t, int k) { return t >= 0 && t < SEQ_TRACKS && k >= 0 && k < SEQ_SLOTS && S.track[t].slot[k].used; }
EXPORT const char *gv_track_slot_name(int t, int k) { TXT[0] = 0; if (t >= 0 && t < SEQ_TRACKS && k >= 0 && k < SEQ_SLOTS) seq_slot_name(&S, t, k, TXT); return TXT; }
EXPORT int gv_scene_now(void) { return S.live.scene; }
EXPORT int gv_scene_queued(void) { return S.live.scene_q; }
/* Bars and beats until the next switch bar, as bars * 16 + beats; 0 if none. */
EXPORT int gv_switch_in(void) { int b = 0, bt = 0; return live_switch_in(&S, &b, &bt) ? b * 16 + bt : 0; }
EXPORT int gv_quant(void) { return S.live.quant ? S.live.quant : 1; }
EXPORT void gv_set_quant(int bars) { live_set_quant(&S, bars); }

EXPORT int gv_arr_on(void) { return S.arr.on; }
EXPORT void gv_arr_set_on(int on) { snprintf(U.what, sizeof U.what, "ARRANGE"); S.arr.on = on != 0; }
EXPORT int gv_arr_end(void) { return S.arr.end; }
EXPORT void gv_arr_set_end(int e) { snprintf(U.what, sizeof U.what, "ARRANGE"); S.arr.end = e ? ARR_STOP : ARR_LOOP; }
EXPORT int gv_arr_n(void) { return S.arr.n; }
EXPORT int gv_sweep_cc(void) { return live_sweep_cc(&S); }
EXPORT void gv_set_sweep_cc(int cc) { snprintf(U.what, sizeof U.what, "ARRANGE"); S.arr.sweep_cc = (uint8_t)clampi(cc, 1, 127); }
/* CAPTURE: what plays now becomes a new scene; add_section also puts it at
 * the end of the arrangement. The scene, or -1 when no scene is free. */
EXPORT int gv_scene_capture(int add_section) {
    snprintf(U.what, sizeof U.what, "CAPTURE SCENE");
    int k = live_scene_capture(&S);
    if (k < 0) { snprintf(U.msg, sizeof U.msg, "NO FREE SCENE: RESET ONE IN THE SCENES TABLE"); return -1; }
    if (add_section) live_arr_insert(&S, S.arr.n, (ArrSection){(uint8_t)k, 4, ARR_FILL_OFF, 1});
    snprintf(U.msg, sizeof U.msg, add_section ? "CAPTURED AS SCENE %d, ADDED AS THE LAST SECTION" : "CAPTURED AS SCENE %d", k + 1);
    return k;
}
EXPORT int gv_arr_total(void) { return live_arr_total(&S); }
/* field 0 scene (0..7), 1 bars (1..64), 2 transition (ARR_FILL_*), 3 repeats (1..16), 4 bars x repeats */
EXPORT int gv_arr_get(int i, int field) {
    if (i < 0 || i >= S.arr.n) return 0;
    const ArrSection *a = &S.arr.sec[i];
    return field == 0 ? a->scene : field == 1 ? a->bars : field == 2 ? a->fill : field == 3 ? (a->reps > 1 ? a->reps : 1) : live_arr_len(a);
}
EXPORT void gv_arr_set(int i, int field, int v) {
    if (i < 0 || i >= S.arr.n) return;
    snprintf(U.what, sizeof U.what, "ARRANGE");
    ArrSection *a = &S.arr.sec[i];
    if (field == 0) a->scene = (uint8_t)clampi(v, 0, LIVE_SCENES - 1);
    else if (field == 1) a->bars = (uint8_t)clampi(v, 1, 64);
    else if (field == 2) a->fill = (uint8_t)clampi(v, ARR_FILL_OFF, ARR_FILL_SWEEP);
    else if (field == 3) a->reps = (uint8_t)clampi(v, 1, 16);
}
EXPORT void gv_arr_insert(int i) {
    snprintf(U.what, sizeof U.what, "ARRANGE");
    ArrSection sec = {0, 4, ARR_FILL_OFF, 1};
    if (S.arr.n && i > 0) { sec = S.arr.sec[clampi(i - 1, 0, S.arr.n - 1)]; sec.scene = (uint8_t)((sec.scene + 1) % LIVE_SCENES); }
    live_arr_insert(&S, i, sec);
}
EXPORT void gv_arr_delete(int i) { snprintf(U.what, sizeof U.what, "ARRANGE"); live_arr_delete(&S, i); }
/* Where it plays: section * 1000 + bar in it, or -1. */
EXPORT int gv_arr_where(void) { int bar = 0, i = live_arr_where(&S, &bar); return i < 0 ? -1 : i * 1000 + bar; }

/* ---- MOD card: what moves now, for the meters ---- */
EXPORT int gv_mod_lfo_out(int l) { return (int)(mod_lfo_out(&S.mod, clampi(l, 0, MOD_LFOS - 1)) * 1000); }   /* 0..1000 */
EXPORT int gv_mod_value(int d) { return mod_value(&S.mod, clampi(d, 0, MOD_DESTS - 1)); }
EXPORT int gv_mod_dest_on(int d) { return S.mod.dest[clampi(d, 0, MOD_DESTS - 1)].on; }
EXPORT int gv_mod_dest_lfo(int d) { return S.mod.dest[clampi(d, 0, MOD_DESTS - 1)].lfo; }
EXPORT int gv_mod_dest_cc(int d) { return S.mod.dest[clampi(d, 0, MOD_DESTS - 1)].cc; }
EXPORT const char *gv_mod_dest_to(int d) { mod_to_name(S.mod.dest[clampi(d, 0, MOD_DESTS - 1)].to, TXT, sizeof TXT); return TXT; }
EXPORT int gv_mod_sent(void) { return (int)S.mod.sent; }
EXPORT int gv_mod_on(void) { return S.mod.on; }
/* SEND ONCE: the destination's value now, whether or not it is on, so
 * Ableton's MIDI Map mode can learn it. */
EXPORT int gv_mod_send_once(void) { return seq_mod_send_once(&S, U.dest); }

/* ---- buttons ---- */
EXPORT void gv_anchor(int on) {
    if (on) { gen_set_anchor(&S, U.track); say("ANCHOR SET: EVOLVE PULLS BACK TO THIS"); }
    else { gen_clear_anchor(&S, U.track); say("ANCHOR CLEARED"); }
}
EXPORT int gv_has_anchor(void) { return S.track[U.track].has_anchor; }
EXPORT void gv_transform(void) {
    SeqTrack *tr = &S.track[U.track];
    if (tr->locked) { say_locked(); return; }
    if (is_drums(U.track) && (U.xf_op == XF_INVERT || U.xf_op == XF_TRANSPOSE || U.xf_op == XF_SPREAD || U.xf_op == XF_GRID ||
                              U.xf_op == XF_CHORD)) { say("NOT FOR DRUM TRACKS"); return; }
    remember(gen_xform_name(U.xf_op));
    gen_transform(&S, U.track, U.xf_op, U.xf_amt);
    say(gen_xform_name(U.xf_op));
}
EXPORT void gv_snap_now(void) { remember("SNAP TO SCALE"); seq_set_scale(&S, S.scale, S.root, 1); say("NOTES SNAPPED INTO THE KEY"); }
EXPORT void gv_realign_now(void) { seq_realign_now(&S); say("ALL TRACKS BACK TO STEP 1"); }
EXPORT int gv_slot_used(int k) { return S.track[U.track].slot[k].used; }
EXPORT int gv_slot_current(void) { return S.track[U.track].cur_slot; }
EXPORT const char *gv_slot_name(int k) { seq_slot_name(&S, U.track, k, TXT); return TXT; }
EXPORT void gv_slot_save(int k) { seq_slot_store(&S, U.track, k); snprintf(U.msg, sizeof U.msg, "T%d SAVED TO SLOT %d", U.track + 1, k + 1); }
EXPORT void gv_slot_load(int k) {
    if (!S.track[U.track].slot[k].used) { say("SLOT IS EMPTY"); return; }
    remember("SLOT LOAD");
    seq_slot_recall(&S, U.track, k);
    snprintf(U.msg, sizeof U.msg, "T%d LOADED SLOT %d", U.track + 1, k + 1);
}
EXPORT void gv_slot_clear(int k) { seq_slot_clear(&S, U.track, k); }
EXPORT const char *gv_harm_now(void) {
    snprintf(TXT, sizeof TXT, "%s", S.harm ? gen_harm_roman(gen_harm_degree(&S, S.tick)) : "");
    return TXT;
}

/* ---- the pattern file (the handheld's seq4h.pat format) ---- */
static char *SAVED;
static size_t SAVED_N;
EXPORT const char *gv_save(void) {
    free(SAVED);
    SAVED = NULL;
    SAVED_N = 0;
    FILE *f = open_memstream(&SAVED, &SAVED_N);
    if (!f) return "";
    seq_save(&S, f);
    for (int t = 0; t < SEQ_TRACKS; t++) if (ROLE[t]) fprintf(f, GOWN[t] ? "wr %d %d %d 1\n" : "wr %d %d %d\n", t, ROLE[t], RSTYLE[t]);
    fclose(f);
    return SAVED;
}
EXPORT int gv_save_len(void) { return (int)SAVED_N; }

static char *INBUF;
EXPORT char *gv_inbuf(int n) {
    free(INBUF);
    INBUF = malloc((size_t)n + 1);
    if (INBUF) INBUF[n] = 0;
    return INBUF;
}
/* Load what the page put in gv_inbuf. Keeps playing in place. 0 = loaded. */
static int load_text(int n, int keep_hist) {
    if (!INBUF) return -1;
    static Seq tmp;
    seq_init(&tmp, send_cb, NULL);
    FILE *f = fmemopen(INBUF, (size_t)n, "r");
    if (!f) return -1;
    int rc = seq_load(&tmp, f);
    fclose(f);
    if (rc) return rc;
    int playing = S.playing, clock = S.clock_out, transport = S.transport_out;
    uint32_t tick = S.tick;
    seq_panic(&S);
    S = tmp;
    S.clock_out = clock;           /* clock and Start/Stop belong to the page's clock setting */
    S.transport_out = transport;
    S.playing = playing;
    S.tick = tick;
    if (!keep_hist) hist_clear(&H);
    else snprintf(U.what, sizeof U.what, "A/B");
    memset(ROLE, 0, sizeof ROLE);
    memset(GOWN, 0, sizeof GOWN);
    for (int t = 0; t < SEQ_TRACKS; t++) RSTYLE[t] = (uint8_t)S.style;
    for (const char *p = INBUF; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
        int t, r, st, own = 0;
        if (sscanf(p, "wr %d %d %d %d", &t, &r, &st, &own) >= 3 && t >= 0 && t < SEQ_TRACKS && r >= 0 && r < ROLE_COUNT && st >= 0 && st < STYLE_COUNT) {
            ROLE[t] = (uint8_t)r;
            RSTYLE[t] = (uint8_t)st;
            GOWN[t] = r && own == 1;
        }
    }
    return 0;
}
EXPORT int gv_load(int n) { return load_text(n, 0); }
/* The same, as one change UNDO can take back (A/B). */
EXPORT int gv_load_keep(int n) { return load_text(n, 1); }
