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
#include "../ump.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
                                         fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

static uint8_t got[4096];
static _Atomic int ngot;

static MIDIEndpointRef make_dest(MIDIClientRef client, SInt32 uid) {
    MIDIEndpointRef ep = 0;
    OSStatus r = MIDIDestinationCreateWithProtocol(client, CFSTR("GV Loop Test"), kMIDIProtocol_1_0, &ep,
        ^(const MIDIEventList *list, void *src) {
            (void)src;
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
    if (fails) { fprintf(stderr, "test_coremidi: %d failure(s)\n", fails); return 1; }
    printf("test_coremidi: all passed\n");
    return 0;
}
