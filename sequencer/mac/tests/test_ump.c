/* Tests for MIDI 1.0 bytes <-> UMP packing (mac/ump.c). */
#include <stdio.h>
#include <string.h>

#include "../ump.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
                                         fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

static void roundtrip(const uint8_t *m, int len, uint32_t want) {
    uint32_t w[4];
    uint8_t b[8];
    int nb = 0;
    CHECK(ump_pack(m, len, w, 4) == 1, "pack %02X", m[0]);
    CHECK(w[0] == want, "%02X -> %08X, want %08X", m[0], w[0], want);
    CHECK(ump_unpack(w, 1, b, &nb) == 1 && nb == len && !memcmp(b, m, (size_t)len), "unpack %02X", m[0]);
}

int main(void) {
    roundtrip((const uint8_t[]){0x90, 60, 100}, 3, 0x20903C64u);   /* note on ch 1 */
    roundtrip((const uint8_t[]){0x83, 60, 0}, 3, 0x20833C00u);     /* note off ch 4 */
    roundtrip((const uint8_t[]){0xBF, 123, 0}, 3, 0x20BF7B00u);    /* all notes off ch 16 */
    roundtrip((const uint8_t[]){0xC2, 5}, 2, 0x20C20500u);         /* program change */
    roundtrip((const uint8_t[]){0xF8}, 1, 0x10F80000u);            /* clock */
    roundtrip((const uint8_t[]){0xFA}, 1, 0x10FA0000u);            /* start */
    roundtrip((const uint8_t[]){0xFC}, 1, 0x10FC0000u);            /* stop */
    roundtrip((const uint8_t[]){0xF2, 0x10, 0x02}, 3, 0x10F21002u); /* song position */

    uint32_t w[64];
    /* wrong length, stray data byte, data byte with the top bit set */
    CHECK(ump_pack((const uint8_t[]){0x90, 60}, 2, w, 64) == 0, "short note on");
    CHECK(ump_pack((const uint8_t[]){0x3C}, 1, w, 64) == 0, "no status");
    CHECK(ump_pack((const uint8_t[]){0x90, 0x80, 1}, 3, w, 64) == 0, "bad data");

    /* Launchpad X programmer mode SysEx: 7 data bytes -> 2 packets (start 6, end 1) */
    const uint8_t sx[] = {0xF0, 0x00, 0x20, 0x29, 0x02, 0x0C, 0x0E, 0x01, 0xF7};
    int n = ump_pack(sx, (int)sizeof sx, w, 64);
    CHECK(n == 4, "sysex words %d", n);
    CHECK(w[0] == 0x30160020u && w[1] == 0x29020C0Eu, "sysex start %08X %08X", w[0], w[1]);
    CHECK(w[2] == 0x30310100u && w[3] == 0u, "sysex end %08X %08X", w[2], w[3]);
    uint8_t b[8], all[16];
    int nb, got = 0;
    for (int i = 0; i < n;) {
        int k = ump_unpack(w + i, n - i, b, &nb);
        CHECK(k == 2, "unpack sysex packet");
        if (k != 2) break;
        memcpy(all + got, b, (size_t)nb); got += nb; i += k;
    }
    CHECK(got == 7 && !memcmp(all, sx + 1, 7), "sysex data back (%d bytes)", got);

    /* short SysEx fits one complete packet; empty SysEx too */
    CHECK(ump_pack((const uint8_t[]){0xF0, 0x7E, 0xF7}, 3, w, 64) == 2 && w[0] == 0x30017E00u, "one-packet sysex %08X", w[0]);
    CHECK(ump_pack((const uint8_t[]){0xF0, 0xF7}, 2, w, 64) == 2 && w[0] == 0x30000000u, "empty sysex");
    /* not enough room */
    CHECK(ump_pack(sx, (int)sizeof sx, w, 3) == 0, "sysex overflow");

    if (fails) { fprintf(stderr, "test_ump: %d failure(s)\n", fails); return 1; }
    printf("test_ump: all passed\n");
    return 0;
}
