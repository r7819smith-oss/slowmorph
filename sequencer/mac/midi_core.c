#include "midi_core.h"

#include <stdio.h>
#include <string.h>

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/CoreMIDI.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <strings.h>

#include "ump.h"

typedef struct {
    Midi base;
    MIDIClientRef client;
    MIDIPortRef port;
    _Atomic MIDIEndpointRef dest;   /* 0 = not connected */
    SInt32 uid;
    int have_uid;
    char match[MIDI_PORT_NAME];
    char name[MIDI_PORT_NAME];      /* the destination's name when last connected */
} CoreMidi;

/* CoreMIDI delivers setup notifications on the run loop of the thread that
 * made the client, so the client lives on its own run-loop thread. Nothing
 * waits on the notifications: poll() rescans anyway. */
static MIDIClientRef g_client;
static OSStatus g_client_err = -1;
static pthread_once_t g_once = PTHREAD_ONCE_INIT;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cv = PTHREAD_COND_INITIALIZER;
static int g_ready;

static void notify(const MIDINotification *n, void *ctx) { (void)n; (void)ctx; }

static void *client_thread(void *arg) {
    (void)arg;
    OSStatus r = MIDIClientCreate(CFSTR("Genvolve Live"), notify, NULL, &g_client);
    pthread_mutex_lock(&g_mu);
    g_client_err = r;
    g_ready = 1;
    pthread_cond_signal(&g_cv);
    pthread_mutex_unlock(&g_mu);
    if (r == noErr) CFRunLoopRun();
    return NULL;
}

static void start_client(void) {
    pthread_t th;
    if (pthread_create(&th, NULL, client_thread, NULL) != 0) return;
    pthread_detach(th);
    pthread_mutex_lock(&g_mu);
    while (!g_ready) pthread_cond_wait(&g_cv, &g_mu);
    pthread_mutex_unlock(&g_mu);
}

static int client_ok(void) {
    pthread_once(&g_once, start_client);
    return g_client_err == noErr;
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
    if (!needle[0]) return 1;
    size_t n = strlen(needle);
    for (const char *p = hay; *p; p++) if (!strncasecmp(p, needle, n)) return 1;
    return 0;
}

/* Every open output, so that two outputs looking for the same name (two
 * FM1s) take two different units: a destination another output has already
 * claimed is skipped when matching by name. Used from the main thread only. */
#define CORE_MAX 16
static CoreMidi *g_open[CORE_MAX];

static int claimed_by_other(const CoreMidi *c, SInt32 uid) {
    for (int i = 0; i < CORE_MAX; i++)
        if (g_open[i] && g_open[i] != c && g_open[i]->have_uid && g_open[i]->uid == uid) return 1;
    return 0;
}

/* The destination to use now: by unique ID if we have one, else by name. */
static MIDIEndpointRef find(CoreMidi *c, char *name, size_t n) {
    ItemCount count = MIDIGetNumberOfDestinations();
    if (c->have_uid)
        for (ItemCount i = 0; i < count; i++) {
            MIDIEndpointRef ep = MIDIGetDestination(i);
            if (ep && ep_uid(ep) == c->uid) { ep_name(ep, name, n); return ep; }
        }
    for (ItemCount i = 0; i < count; i++) {
        MIDIEndpointRef ep = MIDIGetDestination(i);
        if (!ep) continue;
        ep_name(ep, name, n);
        if (contains(name, c->match) && !claimed_by_other(c, ep_uid(ep))) return ep;
    }
    return 0;
}

static void core_send(Midi *m, const uint8_t *msg, int len) {
    CoreMidi *c = (CoreMidi *)m;
    MIDIEndpointRef ep = atomic_load(&c->dest);
    if (!ep) return;
    uint32_t words[256];
    int n = ump_pack(msg, len, words, 256);
    if (n <= 0) return;
    union { MIDIEventList list; uint8_t raw[1200]; } buf;
    MIDIEventPacket *p = MIDIEventListInit(&buf.list, kMIDIProtocol_1_0);
    for (int off = 0; off < n && p; off += 64)   /* a packet holds 64 words; SysEx comes in word pairs */
        p = MIDIEventListAdd(&buf.list, sizeof buf, p, 0, (ByteCount)(n - off > 64 ? 64 : n - off), words + off);
    if (p) MIDISendEventList(c->port, ep, &buf.list);
}

static int core_poll(Midi *m) {
    CoreMidi *c = (CoreMidi *)m;
    char name[MIDI_PORT_NAME];
    MIDIEndpointRef ep = find(c, name, sizeof name);
    if (ep) {
        c->uid = ep_uid(ep);
        c->have_uid = 1;
        snprintf(c->name, sizeof c->name, "%s", name);
        snprintf(c->base.desc, sizeof c->base.desc, "%s", name);
    } else {
        snprintf(c->base.desc, sizeof c->base.desc, "WAITING FOR %s", c->name[0] ? c->name : c->match[0] ? c->match : "ANY DEVICE");
    }
    atomic_store(&c->dest, ep);
    return ep != 0;
}

static int core_ports(Midi *m, char (*names)[MIDI_PORT_NAME], int max) {
    (void)m;
    ItemCount count = MIDIGetNumberOfDestinations();
    int k = 0;
    for (ItemCount i = 0; i < count && k < max; i++) {
        MIDIEndpointRef ep = MIDIGetDestination(i);
        if (ep) ep_name(ep, names[k++], MIDI_PORT_NAME);
    }
    return k;
}

static void core_choose(Midi *m, const char *match) {
    CoreMidi *c = (CoreMidi *)m;
    snprintf(c->match, sizeof c->match, "%s", match ? match : "");
    snprintf(c->base.want, sizeof c->base.want, "%s", c->match);
    c->have_uid = 0;
    c->name[0] = 0;
    core_poll(m);
}

static void core_close(Midi *m) {
    CoreMidi *c = (CoreMidi *)m;
    for (int i = 0; i < CORE_MAX; i++) if (g_open[i] == c) g_open[i] = NULL;
    atomic_store(&c->dest, 0);
    MIDIPortDispose(c->port);
    free(c);
}

Midi *midi_core_open(const char *match, char *err, size_t errlen) {
    if (!client_ok()) { snprintf(err, errlen, "CoreMIDI client failed (%d)", (int)g_client_err); return NULL; }
    CoreMidi *c = calloc(1, sizeof *c);
    if (!c) { snprintf(err, errlen, "out of memory"); return NULL; }
    if (MIDIOutputPortCreate(g_client, CFSTR("Genvolve Live out"), &c->port) != noErr) {
        snprintf(err, errlen, "CoreMIDI output port failed");
        free(c);
        return NULL;
    }
    c->base.send = core_send;
    c->base.poll = core_poll;
    c->base.ports = core_ports;
    c->base.choose = core_choose;
    c->base.close = core_close;
    for (int i = 0; i < CORE_MAX; i++) if (!g_open[i]) { g_open[i] = c; break; }
    core_choose(&c->base, match);
    if (!atomic_load(&c->dest)) snprintf(err, errlen, "no MIDI destination matches \"%s\" yet", c->match);
    return &c->base;
}

MIDIClientRef midi_core_client(void) { return client_ok() ? g_client : 0; }

int midi_core_list(void) {
    if (!client_ok()) { fprintf(stderr, "CoreMIDI is not available (%d)\n", (int)g_client_err); return -1; }
    ItemCount count = MIDIGetNumberOfDestinations();
    if (!count) printf("no MIDI destinations\n");
    for (ItemCount i = 0; i < count; i++) {
        MIDIEndpointRef ep = MIDIGetDestination(i);
        char name[MIDI_PORT_NAME];
        ep_name(ep, name, sizeof name);
        printf("%2lu  %-40s id %d\n", (unsigned long)i + 1, name, (int)ep_uid(ep));
    }
    return (int)count;
}

#else   /* not macOS */

Midi *midi_core_open(const char *match, char *err, size_t errlen) {
    (void)match;
    snprintf(err, errlen, "CoreMIDI needs macOS");
    return NULL;
}

int midi_core_list(void) {
    fprintf(stderr, "CoreMIDI needs macOS\n");
    return -1;
}

#endif
