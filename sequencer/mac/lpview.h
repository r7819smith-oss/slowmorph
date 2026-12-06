/* What the Launchpad Pro MK3 shows and does in Genvolve Live (milestone 2,
 * first step): one column per track, 1-8 from the left.
 *
 *   rows 2-8  activity: the column jumps up with each note the track plays
 *             (height = velocity) and falls back, in the track's colour
 *   row 1     mute: bright = playing, dim red = muted; press to toggle
 *
 * Pure C on the Seq and an LED frame; main.c does the I/O. */
#ifndef GV_LPVIEW_H
#define GV_LPVIEW_H

#include <stdint.h>

#include "../src/engine.h"
#include "lpp.h"

typedef struct {
    uint8_t level[8];   /* activity meter per track, 0..7 rows, falls each frame */
    uint8_t fall[8];    /* frames until it drops one row */
} LpView;

void lpview_init(LpView *v);
/* A note played on track t (0..7) with velocity vel. */
void lpview_note(LpView *v, int t, int vel);
/* Draws the frame for the current Seq (call with the host lock held, it
 * reads mute flags) and lets the meters fall one step. */
void lpview_draw(LpView *v, const Seq *s, LppLeds *l);
/* Handles a pad press (call with the host lock held). Returns 1 if it
 * changed the Seq. */
int lpview_press(LpView *v, Seq *s, const LppEvent *e);

#endif
