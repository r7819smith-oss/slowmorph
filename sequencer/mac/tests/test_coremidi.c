/* macOS only: Genvolve Live's CoreMIDI output against a virtual destination
 * made by this test. Checks notes, clock and SysEx arrive intact, that the
 * output waits while the destination is gone, and that it finds it again by
 * unique ID when it comes back. */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/CoreMIDI.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../midi_core.h"
#include "../midi_in.h"
#include "../ump.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
                                         fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

static uint8_t got[4096];
static _Atomic int ngot;
static _Atomic int per_dest[4];   /* packets received by destination tag 0-3 */

static MIDIEndpointRef make_named(MIDIClientRef client, CFStringRef name, SInt32 uid, int tag) {
    MIDIEndpointRef ep = 0;
    OSStatus r = MIDIDestinationCreateWithProtocol(client, name, kMIDIProtocol_1_0, &ep,
        ^(const MIDIEventList *list, void *src) {
            (void)src;
            atomic_fetch_add(&per_dest[tag & 3], (int)list->numPackets);
            const MIDIEventPacket *p = &list->packet[0];
            for (UInt32 i = 0; i < list->numPackets; i++) {
                for (UInt32 w = 0; w < p->wordCount;) {
                    uint8_t b[8]; int nb = 0;
                    int k = ump_unpack(p->words + w, (int)(p->wordCount - w), b, &nb);
                    if (!k) { w++; continue; }
                    int at = atomic_load(&ngot);
                    if (at + nb < (int)sizeof got) { memcpy(got + at, b, (size_t)nb); atomic_store(&ngot, at + nb); }
                    w += (UInt32)k;
                }
                p = MIDIEventPacketNext(p);
            }
        });
    CHECK(r == noErr, "virtual destination (%d)", (int)r);
    if (r == noErr) MIDIObjectSetIntegerProperty(ep, kMIDIPropertyUniqueID, uid);
    return ep;
}
static MIDIEndpointRef make_dest(MIDIClientRef client, SInt32 uid) { return make_named(client, CFSTR("GV Loop Test"), uid, 0); }

/* A virtual source, as a controller would be (the Launchpad's MIDI out). */
static MIDIEndpointRef make_src(MIDIClientRef client, SInt32 uid) {
    MIDIEndpointRef ep = 0;
    MIDISourceCreateWithProtocol(client, CFSTR("GV Pad Test"), kMIDIProtocol_1_0, &ep);
    if (ep) MIDIObjectSetIntegerProperty(ep, kMIDIPropertyUniqueID, uid);
    return ep;
}

static void src_send(MIDIEndpointRef src, const uint8_t *msg, int len) {
    uint32_t w[8];
    int n = ump_pack(msg, len, w, 8);
    union { MIDIEventList list; uint8_t raw[256]; } buf;
    MIDIEventPacket *p = MIDIEventListInit(&buf.list, kMIDIProtocol_1_0);
    p = MIDIEventListAdd(&buf.list, sizeof buf, p, 0, (ByteCount)n, w);
    if (p) MIDIReceivedEventList(src, &buf.list);
}

static void wait_ms(int ms) { usleep((useconds_t)ms * 1000); }

static int has(const uint8_t *seq, int len) {
    int n = atomic_load(&ngot);
    for (int i = 0; i + len <= n; i++) if (!memcmp(got + i, seq, (size_t)len)) return 1;
    return 0;
}

int main(void) {
    MIDIClientRef client;
    CHECK(MIDIClientCreate(CFSTR("GV test"), NULL, NULL, &client) == noErr, "client");
    const SInt32 uid = 0x47564C31;   /* "GVL1" */
    MIDIEndpointRef dest = make_dest(client, uid);
    wait_ms(200);

    printf("--list:\n");
    CHECK(midi_core_list() >= 1, "list");

    char err[160] = "";
    Midi *m = midi_core_open("gv loop", err, sizeof err);   /* name match ignores case */
    CHECK(m != NULL, "open: %s", err);
    if (!m) return 1;
    CHECK(m->poll(m) == 1, "connected (%s)", m->desc);
    CHECK(strstr(m->desc, "GV Loop Test") != NULL, "desc %s", m->desc);

    const uint8_t on[] = {0x90, 60, 100}, off[] = {0x80, 60, 0}, clk[] = {0xF8};
    const uint8_t sx[] = {0xF0, 0x00, 0x20, 0x29, 0x02, 0x0C, 0x0E, 0x01, 0xF7};
    m->send(m, on, 3); m->send(m, clk, 1); m->send(m, off, 3); m->send(m, sx, (int)sizeof sx);
    wait_ms(300);
    CHECK(has(on, 3) && has(off, 3) && has(clk, 1), "notes and clock arrived (%d bytes)", atomic_load(&ngot));
    CHECK(has(sx + 1, 7), "SysEx data arrived");

    /* unplug: the destination goes away */
    MIDIEndpointDispose(dest);
    wait_ms(300);
    CHECK(m->poll(m) == 0, "still connected after unplug");
    CHECK(strstr(m->desc, "WAITING") != NULL, "desc %s", m->desc);
    m->send(m, on, 3);   /* must not crash while away */

    /* replug: same unique ID */
    atomic_store(&ngot, 0);
    dest = make_dest(client, uid);
    wait_ms(300);
    CHECK(m->poll(m) == 1, "not found again (%s)", m->desc);
    m->send(m, on, 3);
    wait_ms(300);
    CHECK(has(on, 3), "plays again after replug");

    m->close(m);
    MIDIEndpointDispose(dest);

    /* two identical units (two FM1s): two outputs with the same name take
     * different destinations */
    MIDIEndpointRef t1 = make_named(client, CFSTR("GV Twin"), 0x47565431, 1), t2 = make_named(client, CFSTR("GV Twin"), 0x47565432, 2);
    wait_ms(300);
    Midi *ma = midi_core_open("GV Twin", err, sizeof err), *mb = midi_core_open("GV Twin", err, sizeof err);
    CHECK(ma && mb && ma->poll(ma) == 1 && mb->poll(mb) == 1, "both twins connected");
    if (ma && mb) {
        ma->send(ma, on, 3);
        wait_ms(200);
        int a1 = atomic_load(&per_dest[1]), a2 = atomic_load(&per_dest[2]);
        mb->send(mb, on, 3);
        wait_ms(200);
        int b1 = atomic_load(&per_dest[1]) - a1, b2 = atomic_load(&per_dest[2]) - a2;
        CHECK(a1 + a2 == 1 && b1 + b2 == 1 && a1 != b1, "each twin output reaches a different unit (%d %d / %d %d)", a1, a2, b1, b2);
        ma->close(ma); mb->close(mb);
    }
    MIDIEndpointDispose(t1); MIDIEndpointDispose(t2);

    /* input (controllers): a virtual source, read back through midi_in; it
     * waits while the source is gone and finds it again by unique ID */
    const SInt32 suid = 0x47565031;   /* "GVP1" */
    MIDIEndpointRef src = make_src(client, suid);
    wait_ms(300);
    MidiIn *in = midi_in_open("gv pad", err, sizeof err);
    CHECK(in != NULL, "input open: %s", err);
    if (in) {
        CHECK(midi_in_poll(in) == 1, "input connected (%s)", midi_in_desc(in));
        wait_ms(200);
        const uint8_t pad[] = {0x90, 11, 90}, cc[] = {0xB0, 91, 127};
        src_send(src, pad, 3); src_send(src, cc, 3);
        wait_ms(300);
        uint8_t msg[8];
        int l1 = midi_in_read(in, msg, sizeof msg);
        CHECK(l1 == 3 && !memcmp(msg, pad, 3), "pad note read back (%d)", l1);
        int l2 = midi_in_read(in, msg, sizeof msg);
        CHECK(l2 == 3 && !memcmp(msg, cc, 3), "button CC read back (%d)", l2);
        CHECK(midi_in_read(in, msg, sizeof msg) == 0, "nothing more queued");
        MIDIEndpointDispose(src);
        wait_ms(300);
        CHECK(midi_in_poll(in) == 0, "input still connected after unplug");
        src = make_src(client, suid);
        wait_ms(300);
        CHECK(midi_in_poll(in) == 1, "input not found again (%s)", midi_in_desc(in));
        wait_ms(200);
        src_send(src, pad, 3);
        wait_ms(300);
        CHECK(midi_in_read(in, msg, sizeof msg) == 3, "input works after replug");
        midi_in_close(in);
    }
    MIDIEndpointDispose(src);
    if (fails) { fprintf(stderr, "test_coremidi: %d failure(s)\n", fails); return 1; }
    printf("test_coremidi: all passed\n");
    return 0;
}
