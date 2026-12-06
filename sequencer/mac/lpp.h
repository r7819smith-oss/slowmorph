/* Launchpad Pro MK3 in Programmer mode (Novation's programmer reference,
 * LPP3_prog_ref_guide_200415). Pure C, no I/O: builds the bytes to send
 * and decodes what the Launchpad sends. Tested on Linux.
 *
 * Use its "LPProMK3 MIDI" ports. Programmer mode numbers every pad and
 * button: the 8x8 grid is 11..88 (row*10 + column, row 1 at the bottom)
 * and sends notes; the buttons around it send CCs (top row 91-98, left 10-80,
 * right 19-89, the two rows under the grid 101-108 and 1-8; Shift 90).
 * The button numbers are from the reference and not yet checked on Roy's
 * unit: --monitor prints what each press sends. */
#ifndef GV_LPP_H
#define GV_LPP_H

#include <stdint.h>

#define LPP_LEDS 110   /* LED indices 0..109 (Programmer numbering) */

/* SysEx to enter (on = 1) or leave (0: back to Live mode) Programmer mode.
 * Returns its length; buf needs 9 bytes. */
int lpp_programmer(uint8_t *buf, int on);

enum { LPP_NONE, LPP_PAD, LPP_BUTTON };
typedef struct {
    int kind;
    int x, y;     /* LPP_PAD: column 0..7 (left to right), row 0..7 (bottom to top) */
    int index;    /* Programmer number: the note (pads) or CC (buttons) */
    int down;     /* 1 pressed, 0 released */
    int vel;      /* press velocity (pads) or CC value */
} LppEvent;

/* Decodes one incoming MIDI message. Returns the event kind (LPP_NONE for
 * anything else, e.g. aftertouch or clock). */
int lpp_parse(const uint8_t *msg, int len, LppEvent *ev);

static inline int lpp_pad_index(int x, int y) { return 11 + y * 10 + x; }

/* An LED frame: set the colours wanted, then lpp_flush sends only the LEDs
 * that changed since the last flush, as one RGB SysEx. */
typedef struct {
    uint8_t want[LPP_LEDS][3];   /* R, G, B, each 0..127 */
    uint8_t sent[LPP_LEDS][3];
    uint8_t known[LPP_LEDS];     /* sent[] is what the Launchpad shows */
} LppLeds;

void lpp_leds_init(LppLeds *l);                 /* all off, and resend everything */
void lpp_leds_resend(LppLeds *l);               /* after a reconnect: next flush sends every LED */
void lpp_set(LppLeds *l, int index, int r, int g, int b);
void lpp_clear(LppLeds *l);                     /* want every LED off */
/* Writes at most one SysEx into buf (max bytes) and returns its length, 0
 * if nothing changed. Call again until it returns 0 if many LEDs changed. */
int lpp_flush(LppLeds *l, uint8_t *buf, int max);

#endif
