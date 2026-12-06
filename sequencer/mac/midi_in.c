#include "midi_in.h"

#include <stdio.h>
#include <string.h>

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/CoreMIDI.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <strings.h>

#include "ump.h"

/* midi_core.c: the shared CoreMIDI client (made on first use), 0 if
 * unavailable. Declared here, not in midi_core.h, so files that include
 * the core's headers never see CoreMIDI's types (MacTypes has its own Style). */
MIDIClientRef midi_core_client(void);

#define RING 4096   /* bytes; each message is stored as length + bytes */

struct MidiIn {
    MIDIPortRef port;
    MIDIEndpointRef src;   /* 0 = not connected */
    SInt32 uid;
    int have_uid;
    char match[128];
    char name[128];
    char desc[160];
    uint8_t ring[RING];
    _Atomic unsigned head, tail;   /* head: written by CoreMIDI's thread; tail: by the reader */
};

static void push(MidiIn *in, const uint8_t *b, int n) {
    unsigned h = atomic_load_explicit(&in->head, memory_order_relaxed);
    unsigned t = atomic_load_explicit(&in->tail, memory_order_acquire);
    if (RING - (h - t) < (unsigned)n + 1) return;   /* full: drop */
    in->ring[h % RING] = (uint8_t)n;
    for (int k = 0; k < n; k++) in->ring[(h + 1 + k) % RING] = b[k];
    atomic_store_explicit(&in->head, h + 1 + n, memory_order_release);
}

int midi_in_read(MidiIn *in, uint8_t *msg, int max) {
    unsigned t = atomic_load_explicit(&in->tail, memory_order_relaxed);
    unsigned h = atomic_load_explicit(&in->head, memory_order_acquire);
    if (h == t) return 0;
    int n = in->ring[t % RING];
    for (int k = 0; k < n; k++) if (k < max) msg[k] = in->ring[(t + 1 + k) % RING];
    atomic_store_explicit(&in->tail, t + 1 + n, memory_order_release);
    return n <= max ? n : 0;
}

static void ep_name(MIDIEndpointRef ep, char *out, size_t n) {
    CFStringRef s = NULL;
    out[0] = 0;
    if (MIDIObjectGetStringProperty(ep, kMIDIPropertyDisplayName, &s) != noErr || !s)
        if (MIDIObjectGetStringProperty(ep, kMIDIPropertyName, &s) != noErr || !s) return;
    CFStringGetCString(s, out, (CFIndex)n, kCFStringEncodingUTF8);
    CFRelease(s);
}

static SInt32 ep_uid(MIDIEndpointRef ep) {
    SInt32 id = 0;
    MIDIObjectGetIntegerProperty(ep, kMIDIPropertyUniqueID, &id);
    return id;
}

static int contains(const char *hay, const char *needle) {
    size_t n = strlen(needle);
    if (!n) return 1;
    for (const char *p = hay; *p; p++) if (!strncasecmp(p, needle, n)) return 1;
    return 0;
}

static MIDIEndpointRef find(MidiIn *in, char *name, size_t n) {
    ItemCount count = MIDIGetNumberOfSources();
    if (in->have_uid)
        for (ItemCount i = 0; i < count; i++) {
            MIDIEndpointRef ep = MIDIGetSource(i);
            if (ep && ep_uid(ep) == in->uid) { ep_name(ep, name, n); return ep; }
        }
    for (ItemCount i = 0; i < count; i++) {
        MIDIEndpointRef ep = MIDIGetSource(i);
        if (!ep) continue;
        ep_name(ep, name, n);
        if (contains(name, in->match)) return ep;
    }
    return 0;
}

int midi_in_poll(MidiIn *in) {
    char name[128];
    MIDIEndpointRef ep = find(in, name, sizeof name);
    if (ep != in->src) {
        if (in->src) MIDIPortDisconnectSource(in->port, in->src);
        in->src = 0;
        if (ep && MIDIPortConnectSource(in->port, ep, NULL) == noErr) {
            in->src = ep;
            in->uid = ep_uid(ep);
            in->have_uid = 1;
            snprintf(in->name, sizeof in->name, "%s", name);
        }
    }
    if (in->src) snprintf(in->desc, sizeof in->desc, "%s", in->name);
    else snprintf(in->desc, sizeof in->desc, "WAITING FOR %s", in->name[0] ? in->name : in->match);
    return in->src != 0;
}

const char *midi_in_desc(const MidiIn *in) { return in->desc; }

MidiIn *midi_in_open(const char *match, char *err, size_t errlen) {
    MIDIClientRef client = midi_core_client();
    if (!client) { snprintf(err, errlen, "CoreMIDI is not available"); return NULL; }
    MidiIn *in = calloc(1, sizeof *in);
    if (!in) { snprintf(err, errlen, "out of memory"); return NULL; }
    snprintf(in->match, sizeof in->match, "%s", match ? match : "");
    OSStatus r = MIDIInputPortCreateWithProtocol(client, CFSTR("Genvolve Live in"), kMIDIProtocol_1_0, &in->port,
        ^(const MIDIEventList *list, void *ref) {
            (void)ref;
            const MIDIEventPacket *p = &list->packet[0];
            for (UInt32 i = 0; i < list->numPackets; i++) {
                for (UInt32 w = 0; w < p->wordCount;) {
                    uint8_t b[8];
                    int nb = 0;
                    uint32_t type = p->words[w] >> 28;
                    int used = type == 1 || type == 2 ? ump_unpack(&p->words[w], (int)(p->wordCount - w), b, &nb) : 0;
                    if (used == 1 && nb > 0) push(in, b, nb);
                    /* Skip by the UMP size of this message type. */
                    static const uint8_t size[16] = {1, 1, 1, 2, 2, 4, 1, 1, 2, 2, 2, 3, 3, 4, 4, 4};
                    w += size[type];
                }
                p = MIDIEventPacketNext(p);
            }
        });
    if (r != noErr) { snprintf(err, errlen, "CoreMIDI input port failed (%d)", (int)r); free(in); return NULL; }
    midi_in_poll(in);
    return in;
}

void midi_in_close(MidiIn *in) {
    if (!in) return;
    if (in->src) MIDIPortDisconnectSource(in->port, in->src);
    MIDIPortDispose(in->port);
    free(in);
}

#else   /* not macOS */

MidiIn *midi_in_open(const char *match, char *err, size_t errlen) {
    (void)match;
    snprintf(err, errlen, "CoreMIDI needs macOS");
    return NULL;
}
int midi_in_poll(MidiIn *in) { (void)in; return 0; }
int midi_in_read(MidiIn *in, uint8_t *msg, int max) { (void)in; (void)msg; (void)max; return 0; }
const char *midi_in_desc(const MidiIn *in) { (void)in; return ""; }
void midi_in_close(MidiIn *in) { (void)in; }

#endif
