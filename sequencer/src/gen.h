/* Pattern generators, scales and evolution. Generators write into a track's
 * step grid (leaving locked steps alone), so results stay editable. */
#ifndef SEQ4H_GEN_H
#define SEQ4H_GEN_H

#include "engine.h"

typedef enum {
    GEN_NONE,       /* manual: nothing is generated */
    GEN_EUCLID,     /* evenly spaced hits */
    GEN_WALK,       /* random walk through the scale */
    GEN_MARKOV,     /* learns note transitions from the track's own phrase */
    GEN_CHAOS,      /* logistic map */
    GEN_CELLULAR,   /* 1-D cellular automaton; advances a generation per roll */
    GEN_WEIGHTED,   /* chance of each scale note, like SEQ-4's stochastic mode */
    GEN_FOLLOW,     /* takes another track's rhythm (and optionally its pitch plus an interval) */
    GEN_ARP,        /* arpeggiates a chord built from the scale */
    GEN_TURING,     /* looping shift register; CHANGE sets how often bits flip per roll */
    GEN_MOTIF,      /* invents a short phrase and develops it (repeat, transpose, invert, reverse) */
    GEN_DRONE,      /* one to four long held notes on a steady tone that moves rarely */
    GEN_DRIFT,      /* a few long notes, each a small step from the last, carried on across rolls */
    GEN_BELL,       /* sparse, soft, chance-played notes on the scale's most stable tones */
    GEN_CHORDS,     /* a chord progression written as real chords (step chord notes); sets the track to POLY */
    GEN_COUNT
} GenType;

enum { EVO_PITCH = 1, EVO_RHYTHM = 2, EVO_VEL = 4, EVO_ROTATE = 8, EVO_REGEN = 16, EVO_PROB = 32,
       EVO_OFFSET = 64,   /* drift step offsets a little */
       EVO_TRIG = 128,    /* now and then add or take away a ratchet or a trig condition */
       EVO_ALL = 255 };

/* Hand-editing transforms; all leave locked steps where they are. */
typedef enum {
    XF_REVERSE,     /* play the unlocked steps backwards */
    XF_INVERT,      /* mirror pitches around the first sounding note, in scale degrees */
    XF_TRANSPOSE,   /* move every note by `amount` scale degrees */
    XF_SHIFT,       /* rotate the unlocked steps by `amount` (positive = later) */
    XF_THIN,        /* switch off `amount` sounding steps, quietest and offbeat first */
    XF_FILL,        /* switch on `amount` silent steps with notes borrowed from neighbours */
    XF_HUMANIZE,    /* nudge velocities by up to +/- `amount` */
    XF_CLEAR,       /* switch every unlocked step off: a blank track to write on */
    XF_SPREAD,      /* give every unlocked note a different offset, none on the grid, up to `amount` ticks (0 = the most) */
    XF_GRID,        /* put every unlocked note back on the grid (offset 0) */
    XF_CHORD,       /* write the CHORD row's chord into every unlocked note (OFF: single notes again); sets POLY */
    XF_EUCLID,      /* space the unlocked notes (drums: each lane's hits) evenly, keeping how many there are and their order;
                       `amount` turns the result by that many steps */
    XF_RATCHET,     /* give `amount` notes a ratchet (2-4 repeats); negative takes that many away; 0 clears them all */
    XF_VARY,        /* give `amount` notes a trig condition (1:2, 2:2, 1:4 ...) so passes differ; negative / 0 as RATCHET */
    XF_COUNT
} XformType;
/* The ratchets and conditions RATCHET, VARY and EVO TRIG hand out. */
int gen_pick_ratchet(Seq *s);
int gen_pick_cond(Seq *s);

enum { SCALE_CHROMATIC = 0, SCALE_MIN_PENT = 9 };

int         scale_count(void);
const char *scale_name(int scale);
int         seq_in_scale(const Seq *s, int note);

/* Notes in the track's scale from gen.base up gen.span octaves. Returns the
 * count (always >= 1). */
int gen_pool(const Seq *s, int t, uint8_t pool[64]);
/* Move `note` by `steps` scale degrees (negative = down), clamped to 0..127. */
int gen_step_note(const Seq *s, int note, int steps);
/* Nearest in-scale note (ties go down). */
int gen_snap_note(const Seq *s, int note);
/* Scale degree of a note counted from MIDI 0, and back. Notes outside the
 * scale take the degree of the in-scale note below them. */
int gen_note_degree(const Seq *s, int note);
int gen_degree_note(const Seq *s, int degree);
/* Number of steps switched on within the track's length. */
int gen_hits(const Seq *s, int t);

const char *gen_name(int type);
int         gen_param_count(int type);
const char *gen_param_name(int type, int k);
int         gen_param_min(int type, int k);
int         gen_param_max(int type, int k);
void        gen_param_text(int type, int k, int value, char out[16]);
void        gen_set_type(Seq *s, int t, int type);          /* resets params to defaults */
void        gen_load_settings(GenSettings *g, int type, int p0, int p1, int p2, int p3, int base, int span);

/* Write a new pattern into track t (unlocked steps only). */
void gen_apply(Seq *s, int t);
/* Step the generator's own state forward (cellular: next generation), then apply. */
void gen_roll(Seq *s, int t);
/* One evolution tick, called at bar boundaries. */
void gen_evolve_bar(Seq *s, int t);

/* Remember the track's current pattern as the anchor evolution returns to. */
void gen_set_anchor(Seq *s, int t);
void gen_clear_anchor(Seq *s, int t);

/* Each unlocked step that differs from target[] becomes target[i] with chance
 * pct (its lock flag is kept). Used by the anchor pull and by chain morphing. */
void gen_morph(Seq *s, int t, const SeqStep *target, int pct);

/* Styles set generator defaults and can lay out a whole starting project. */
/* STYLE_BLANK is "no style": table generator defaults, and NEW FROM STYLE
 * gives four empty MANUAL tracks to build from scratch. */
typedef enum { STYLE_AMBIENT, STYLE_TECHNO, STYLE_MELODIC, STYLE_BLANK, STYLE_DRONE,
               STYLE_HIPHOP, STYLE_DNB, STYLE_HOUSE, STYLE_TRIPHOP, STYLE_FUNK,
               STYLE_DEEPHOUSE, STYLE_DUBTECHNO, STYLE_TRANCE, STYLE_SYNTHWAVE, STYLE_LOFI, STYLE_GARAGE, STYLE_REGGAE,
               STYLE_COUNT } Style;
/* The genres from DEEP HOUSE on are built from a genre profile (gen.c,
 * PROFILE): tempo, key, swing, a drum kit, and a rhythm template for the bass,
 * keys and stabs, so their parts sound like the genre (offbeat bass in house,
 * rolling 16ths in trance, one-drop and skank in reggae ...). */
#define STYLE_FIRST_PROFILE STYLE_DEEPHOUSE
/* HIP HOP (88 BPM, swung boom bap), DRUM N BASS (172, two-step), HOUSE (124,
 * four on the floor), TRIP HOP (80, slow half-time) and FUNK (104, syncopated
 * 16ths, E dorian) each have a bass, a
 * chord or pad part, a lead, and a drum part on track 4. Each style has its
 * own drum kit, used by any drum track whose style it is. */
#define STYLE_KEEP (-1)   /* in style_apply_tracks: leave this track as it is */
#define STYLE_PARTS 4   /* every style has four parts, one for each of T1-T4 (T5-T8 pick any) */
/* STYLE_DRONE is an ambient variant: a held bass and a chord pad that move
 * rarely, a drifting line, sparse bells, slow swells and rests, and evolution
 * over 16-32 bars. It uses AMBIENT's generator defaults. */
int         style_count(void);
const char *style_name(int style);
/* Set up the style's starting set: tempo, scale, and for each track its
 * generator, length, gates, holds, evolution and anchor. With keep_manual,
 * a MANUAL track that has notes is left exactly as it is (it's your own
 * pattern), and if any track is kept the scale and root stay too, so the new
 * tracks fit it. Returns how many tracks were kept.
 * Only T1-T4 get the style's four parts; T5-T8 are left as they are (give
 * them parts with style_apply_tracks, M > NEW FROM STYLE's T5-T8 rows).
 * STYLE_BLANK clears T1-T4 (keep_manual is ignored): MANUAL, 16
 * steps, every step off, evolution off, no anchor, chaining off, unmuted.
 * Tempo, swing, scale, root, MIDI channels and stored slots stay as they are.
 * A locked track (SeqTrack.locked) is always kept, with BLANK too. */
int         style_apply(Seq *s, int style, int keep_manual);
/* NEW FROM STYLE track by track: track t gets part part[t] (0..STYLE_PARTS-1) of style
 * style[t], or stays as it is with STYLE_KEEP. A drum track gets the style's
 * drum kit whatever the part; BLANK empties the track. `lead` is the MUSIC
 * STYLE: when no track is kept it sets the tempo, swing, scale and root (BLANK
 * leaves them); when any track is kept they all stay, so the new parts fit.
 * Each track remembers its style and part (SeqTrack.style, .part) for its
 * generator defaults, its drum kit and rolls. Returns how many tracks changed. */
int         style_apply_tracks(Seq *s, int lead, const int style[SEQ_TRACKS], const int part[SEQ_TRACKS]);
/* Short name of a style's part ("BASS", "PAD", "DRUMS" ...), "" for BLANK. */
const char *style_part_name(int style, int part);
/* 1 if the part is a drum part (a note track then plays the kit's main hits
 * as notes from the DRUM MAP, for an FM1 track on the DRUM engine). */
int         style_part_is_drums(int style, int part);

/* INSTRUMENTS (the browser's TRACK > INSTRUMENT): a track gets a pattern for
 * an instrument in any genre, e.g. BASS in FUNK, PADS in AMBIENT. Every genre
 * has a recipe for every instrument (generator, register, rhythm template,
 * note lengths, chords, evolution). The values are stored in files: append
 * new ones at the end. */
enum { ROLE_ASIS, ROLE_DRUMS, ROLE_BASS, ROLE_PADS, ROLE_SYNTH, ROLE_LEAD,
       ROLE_KEYS, ROLE_ARP, ROLE_STAB, ROLE_PERC, ROLE_TEXTURE, ROLE_COUNT };
const char *style_role_name(int role);   /* "AS MADE", "DRUMS", "BASS" ... */
/* Make track t the instrument `role` in `style`: a new pattern. DRUMS and
 * PERC make it a drum track (PERC: shaker, congas, rim and bell around the
 * main kit). Returns 0, or -1 for a locked track or AS MADE. */
int         style_role_apply(Seq *s, int t, int style, int role);
/* The rest of a genre's band: the instrument (ROLE_*) NEW FROM STYLE in the
 * browser adds (k = 0..3) to the style's four parts; style_band() places them.
 * *style_out gets the genre it plays in (usually `style` itself). The
 * docs/ableton-starter-pack sheet's first setup for each genre follows this. */
int         style_extra_role(int style, int k, int *style_out);
/* Where NEW FROM STYLE in the browser puts each of the 8 (4 parts + 4 extras)
 * on T1-T8: drums on T1 (the DRUMS part, or an extra DRUMS), PERC on T5, the
 * rest in order (parts, then extras). Returns 0 for a part, 1 for an extra,
 * with its index 0..3 in *k_out. The starter pack sheet follows this. */
int         style_band(int style, int t, int *k_out);
/* Short generator name for the grid ("MANUAL", "EUCLID", "CA", ...), <= 6 chars. */
const char *gen_short_name(int type);

/* Chords stacked on each note a track plays (SeqTrack.chord), so a drone
 * track can hold a pad. 0 = single notes. */
enum { CHORD_OFF, CHORD_FIFTH, CHORD_TRIAD, CHORD_SUS2, CHORD_SUS4, CHORD_SEVENTH, CHORD_OPEN, CHORD_COUNT };
const char *gen_chord_name(int chord);
/* The extra notes the chord adds above `note` (in the scale, ascending, never
 * `note` itself, all <= 127). Returns how many (0..SEQ_CHORD_MAX). */
int gen_chord_notes(const Seq *s, int note, int chord, uint8_t out[SEQ_CHORD_MAX]);

/* HARMONY: chord progressions in scale degrees (0 = the chord on the
 * scale's root, I; 3 = IV ...). Each chord lasts Seq.harm_bars bars, counted
 * from Start. DRIFT wanders: each change picks a nearby chord at random. */
enum { HP_OFF, HP_I_IV, HP_I_V, HP_I_VI_IV_V, HP_I_V_VI_IV, HP_VI_IV_I_V, HP_II_V_I, HP_I_VII_VI_VII, HP_I_III_IV_I,
       HP_DRIFT, HP_COUNT };
const char *gen_harm_name(int preset);              /* "I-VI-IV-V", "DRIFT", "OFF" */
/* Scale degree of the chord playing at `tick` (0 when HARMONY is off). */
int  gen_harm_degree(const Seq *s, uint32_t tick);
/* Roman numeral of a chord degree ("IV"). */
const char *gen_harm_roman(int degree);
/* At a bar line (bar counts from 1): DRIFT picks its next chord. */
void gen_harm_bar(Seq *s, uint32_t bar);
/* FOLLOW HARMONY modes of a track:
 * OFF   - the notes play as written;
 * MOVE  - the whole line moves up the scale by the chord's degree (a riff
 *         written on I is played on IV, V ...);
 * CHORD - each note goes to the nearest note of the chord (triad), so a
 *         melody keeps its shape but always fits;
 * ROOT  - each note becomes the chord's root, at or just below where it
 *         was: a bass that follows the chords. */
enum { HARM_OFF, HARM_MOVE, HARM_CHORD, HARM_ROOT, HARM_COUNT };
const char *gen_harm_mode_name(int mode);
/* The note a track in `mode` sends for `note` while chord `degree` plays. */
int  gen_harm_note(const Seq *s, int note, int degree, int mode);
/* KEY MOVE: change the root to new_root and move every note track's notes
 * (live pattern, anchor, slots, LOWEST NOTE) by the same interval, the
 * shorter way round (up to 6 semitones up or 5 down). Drum tracks and note
 * tracks that play a drum part stay. */
void gen_key_move(Seq *s, int new_root);
/* The same, waiting for the next bar line while playing (a stopped
 * sequencer moves at once). Pressing again before the bar changes the target. */
void gen_key_move_at_bar(Seq *s, int new_root);

const char *gen_xform_name(int op);
void gen_transform(Seq *s, int t, int op, int amount);

#endif
