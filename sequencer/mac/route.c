#include "route.h"

#include <ctype.h>
#include <string.h>

static void dev_send(RouteDev *d, const uint8_t *msg, int len) {
    if (d->out) d->out->send(d->out, msg, len);
}

static void book_note(RouteDev *d, uint8_t st, uint8_t note, uint8_t vel) {
    uint8_t ch = st & 15, kind = st & 0xF0;
    if (kind == 0x90 && vel) { if (d->book[ch][note] < 255) d->book[ch][note]++; }
    else if (kind == 0x80 || kind == 0x90) { if (d->book[ch][note]) d->book[ch][note]--; }
}

static void route_send(Midi *m, const uint8_t *msg, int len) {
    Router *r = (Router *)m;
    if (len < 1) return;
    uint8_t st = msg[0];
    if (st < 0xF0) {   /* channel message: the private channel names the track */
        int t = st & 15;
        if (t >= SEQ_TRACKS || r->track_dev[t] < 0) { r->dropped++; return; }
        RouteDev *d = &r->dev[(int)r->track_dev[t]];
        uint8_t out[3] = {(uint8_t)((st & 0xF0) | r->track_ch[t]), len > 1 ? msg[1] : 0, len > 2 ? msg[2] : 0};
        int n = len > 3 ? 3 : len;
        if (n == 3 && ((st & 0xF0) == 0x80 || (st & 0xF0) == 0x90)) book_note(d, out[0], out[1], out[2]);
        if (n == 3 && (st & 0xF0) == 0xB0 && (out[1] == 123 || out[1] == 120))
            memset(d->book[out[0] & 15], 0, sizeof d->book[0]);
        dev_send(d, out, n);
        return;
    }
    int is_clock = st == 0xF8;
    int is_transport = st == 0xFA || st == 0xFB || st == 0xFC || st == 0xF2;
    for (int i = 0; i < r->ndev; i++) {
        RouteDev *d = &r->dev[i];
        if (is_clock && d->clock) {
            /* a replugged device starts again on beat 1 of a bar */
            if (d->start_at_bar && r->seq && r->seq->playing && r->seq->tick % (SEQ_PPQN * 4) == 0) {
                d->start_at_bar = 0;
                if (d->transport) { static const uint8_t ss[2][1] = {{0xFC}, {0xFA}}; dev_send(d, ss[0], 1); dev_send(d, ss[1], 1); }
            }
            dev_send(d, msg, len);
        } else if (is_transport && d->transport) {
            if (st == 0xFA || st == 0xFC) d->start_at_bar = 0;
            dev_send(d, msg, len);
        } else if (!is_clock && !is_transport) {
            dev_send(d, msg, len);   /* other system messages (none from the core today) */
        }
    }
}

static void route_close(Midi *m) { (void)m; }   /* the host closes the devices */

void route_init(Router *r, const Seq *seq) {
    memset(r, 0, sizeof *r);
    r->seq = seq;
    r->base.send = route_send;
    r->base.close = route_close;
    snprintf(r->base.desc, sizeof r->base.desc, "ROUTER");
    for (int t = 0; t < SEQ_TRACKS; t++) { r->track_dev[t] = -1; r->track_ch[t] = (uint8_t)t; }
}

int route_find_dev(const Router *r, const char *id) {
    for (int i = 0; i < r->ndev; i++) if (!strcmp(r->dev[i].id, id)) return i;
    return -1;
}

int route_add_dev(Router *r, const char *id, const char *match, int clock, int transport) {
    if (r->ndev >= ROUTE_DEVS || !id[0] || strlen(id) >= sizeof r->dev[0].id || route_find_dev(r, id) >= 0) return -1;
    RouteDev *d = &r->dev[r->ndev];
    memset(d, 0, sizeof *d);
    snprintf(d->id, sizeof d->id, "%s", id);
    snprintf(d->match, sizeof d->match, "%s", match);
    d->clock = clock != 0;
    d->transport = transport != 0;
    return r->ndev++;
}

void route_track(Router *r, int t, int d, int ch) {
    if (t < 0 || t >= SEQ_TRACKS) return;
    r->track_dev[t] = (int8_t)(d >= 0 && d < r->ndev ? d : -1);
    r->track_ch[t] = (uint8_t)(ch & 15);
}

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

int route_load(Router *r, FILE *f, char *err, size_t errlen) {
    char line[256];
    int n = 0, header = 0;
    while (fgets(line, sizeof line, f)) {
        n++;
        char *s = trim(line);
        if (!*s || *s == '#') continue;
        if (!header) {
            if (strcmp(s, "genvolve-live routing 1")) { snprintf(err, errlen, "line %d: not a routing file (version 1)", n); return -1; }
            header = 1;
            continue;
        }
        char id[16], rest[ROUTE_NAME];
        int a, b, k = 0;
        if (sscanf(s, "device %15s %d %d %n", id, &a, &b, &k) == 3 && k > 0) {
            snprintf(rest, sizeof rest, "%s", trim(s + k));
            if (!rest[0] || route_add_dev(r, id, rest, a, b) < 0) { snprintf(err, errlen, "line %d: bad or repeated device", n); return -1; }
        } else if (sscanf(s, "track %d %15s %d", &a, id, &b) == 3) {
            int d = route_find_dev(r, id);
            if (a < 1 || a > SEQ_TRACKS || b < 1 || b > 16 || (d < 0 && strcmp(id, "-"))) {
                snprintf(err, errlen, "line %d: track 1-%d, a device named above (or -), channel 1-16", n, SEQ_TRACKS);
                return -1;
            }
            route_track(r, a - 1, d, b - 1);
        } else {
            snprintf(err, errlen, "line %d: expected 'device' or 'track'", n);
            return -1;
        }
    }
    if (!header) { snprintf(err, errlen, "empty routing file"); return -1; }
    return 0;
}

void route_save(const Router *r, FILE *f) {
    fprintf(f, "genvolve-live routing 1\n");
    for (int i = 0; i < r->ndev; i++)
        fprintf(f, "device %s %d %d %s\n", r->dev[i].id, r->dev[i].clock, r->dev[i].transport, r->dev[i].match);
    for (int t = 0; t < SEQ_TRACKS; t++)
        fprintf(f, "track %d %s %d\n", t + 1, r->track_dev[t] >= 0 ? r->dev[(int)r->track_dev[t]].id : "-", r->track_ch[t] + 1);
}

void route_take_channels(Seq *s, uint8_t old[SEQ_TRACKS]) {
    for (int t = 0; t < SEQ_TRACKS; t++) {
        old[t] = s->track[t].channel & 15;
        s->track[t].channel = (uint8_t)t;
    }
}

static void silence(RouteDev *d) {
    for (int ch = 0; ch < 16; ch++) {
        int any = 0;
        for (int k = 0; k < 128; k++)
            while (d->book[ch][k]) {
                uint8_t off[3] = {(uint8_t)(0x80 | ch), (uint8_t)k, 0};
                dev_send(d, off, 3);
                d->book[ch][k]--;
                any = 1;
            }
        (void)any;
    }
}

void route_reconnected(Router *r, int d) {
    if (d < 0 || d >= r->ndev) return;
    RouteDev *dv = &r->dev[d];
    silence(dv);
    for (int t = 0; t < SEQ_TRACKS; t++)
        if (r->track_dev[t] == d) {
            uint8_t ano[3] = {(uint8_t)(0xB0 | r->track_ch[t]), 123, 0};
            dev_send(dv, ano, 3);
        }
    if (dv->transport && r->seq && r->seq->playing) dv->start_at_bar = 1;
}

void route_panic(Router *r) {
    for (int i = 0; i < r->ndev; i++) {
        silence(&r->dev[i]);
        for (int t = 0; t < SEQ_TRACKS; t++)
            if (r->track_dev[t] == i) {
                uint8_t ano[3] = {(uint8_t)(0xB0 | r->track_ch[t]), 123, 0};
                dev_send(&r->dev[i], ano, 3);
            }
    }
}

int route_sounding(const Router *r, int d) {
    int n = 0;
    for (int ch = 0; ch < 16; ch++) for (int k = 0; k < 128; k++) n += r->dev[d].book[ch][k];
    return n;
}
