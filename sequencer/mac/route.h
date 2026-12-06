/* Per-track routing for Genvolve Live.
 *
 * The core sends a track's notes and CCs on that track's channel and does not
 * say which track sent them, so two devices listening on the same channel
 * (FM1 A and FM1 B both on channel 1) could not be told apart. The host
 * therefore gives track N the private channel N (route_take_channels) and the
 * router rewrites it on the way out to the track's own device and real
 * channel. Clock and Start/Stop go only to devices that want them. A note
 * book per device and channel lets one device be silenced or resynced
 * without touching the others.
 *
 * The router is itself a Midi (send only), so it sits where the core's
 * output goes. All calls happen with the host lock held (send from inside
 * seq_tick, the rest from the main loop). Pure C, tested on Linux. */
#ifndef GV_ROUTE_H
#define GV_ROUTE_H

#include <stdint.h>
#include <stdio.h>

#include "../src/engine.h"
#include "../src/midi.h"

#define ROUTE_DEVS 8
#define ROUTE_NAME 64

typedef struct {
    char id[16];            /* short name used in the routing file, e.g. DT, FM1A */
    char match[ROUTE_NAME]; /* CoreMIDI destination name to look for */
    int clock, transport;   /* send 0xF8 / Start, Stop, Continue, Song Position */
    Midi *out;              /* opened by the host; NULL = not opened */
    int up;                 /* last poll said connected */
    int start_at_bar;       /* replugged: Start at the next bar line */
    uint8_t book[16][128];  /* note-ons not yet turned off, per real channel */
} RouteDev;

typedef struct {
    Midi base;
    const Seq *seq;               /* read for bar lines (lock held) */
    RouteDev dev[ROUTE_DEVS];
    int ndev;
    int8_t track_dev[SEQ_TRACKS]; /* device index per track, -1 = not sent */
    uint8_t track_ch[SEQ_TRACKS]; /* real channel 0-15 per track */
    unsigned long dropped;        /* channel messages on no track's channel */
} Router;

void route_init(Router *r, const Seq *seq);
/* Adds a device; returns its index or -1 if full or the id is taken. */
int  route_add_dev(Router *r, const char *id, const char *match, int clock, int transport);
int  route_find_dev(const Router *r, const char *id);
/* Track t (0-7) to device d on real channel ch (0-15); d = -1 mutes it. */
void route_track(Router *r, int t, int d, int ch);

/* Reads a routing file ("genvolve-live routing 1"); returns 0, or -1 with a
 * message in err naming the line. Format, one per line, # = comment:
 *   device ID CLOCK TRANSPORT NAME...   e.g. device DT 1 1 Elektron Digitone
 *   track N ID CH                       e.g. track 1 DT 1   (N, CH from 1)  */
int  route_load(Router *r, FILE *f, char *err, size_t errlen);
void route_save(const Router *r, FILE *f);

/* Every track's channel becomes its private channel (track N = N); the
 * channels it had are returned in old[] (0-15) for a default routing. */
void route_take_channels(Seq *s, uint8_t old[SEQ_TRACKS]);

/* Device d came back after an unplug: note-off what it was holding, All
 * Notes Off on its channels, and Start at the next bar if it takes
 * transport. */
void route_reconnected(Router *r, int d);
/* Silence everything every device is holding (panic). */
void route_panic(Router *r);
/* How many notes device d is holding. */
int  route_sounding(const Router *r, int d);

#endif
