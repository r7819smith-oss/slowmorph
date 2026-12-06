#include "ump.h"

/* Data bytes that follow a status byte (MIDI 1.0), -1 = not a valid start. */
static int data_len(uint8_t st) {
    if (st < 0x80) return -1;
    if (st < 0xF0) return ((st & 0xF0) == 0xC0 || (st & 0xF0) == 0xD0) ? 1 : 2;
    switch (st) {
    case 0xF1: case 0xF3: return 1;
    case 0xF2: return 2;
    case 0xF6: case 0xF8: case 0xFA: case 0xFB: case 0xFC: case 0xFE: case 0xFF: return 0;
    default: return -1;   /* F0 handled apart; F4, F5, F7, F9, FD undefined alone */
    }
}

int ump_pack(const uint8_t *msg, int len, uint32_t *words, int max) {
    if (len < 1 || max < 1) return 0;
    uint8_t st = msg[0];
    if (st == 0xF0) {   /* SysEx: type 3, up to 6 data bytes per 64-bit packet */
        if (len < 2 || msg[len - 1] != 0xF7) return 0;
        const uint8_t *d = msg + 1;
        int n = len - 2, w = 0, off = 0;
        do {
            int chunk = n - off > 6 ? 6 : n - off;
            int first = off == 0, last = off + chunk >= n;
            uint32_t status = first && last ? 0 : first ? 1 : last ? 3 : 2;
            if (w + 2 > max) return 0;
            uint8_t b[6] = {0};
            for (int k = 0; k < chunk; k++) {
                if (d[off + k] & 0x80) return 0;
                b[k] = d[off + k];
            }
            words[w++] = 0x30000000u | (status << 20) | ((uint32_t)chunk << 16) | ((uint32_t)b[0] << 8) | b[1];
            words[w++] = ((uint32_t)b[2] << 24) | ((uint32_t)b[3] << 16) | ((uint32_t)b[4] << 8) | b[5];
            off += chunk;
        } while (off < n);
        return w;
    }
    int dl = data_len(st);
    if (dl < 0 || len != dl + 1) return 0;
    for (int k = 1; k < len; k++) if (msg[k] & 0x80) return 0;
    uint32_t d1 = len > 1 ? msg[1] : 0, d2 = len > 2 ? msg[2] : 0;
    uint32_t type = st >= 0xF0 ? 0x10000000u : 0x20000000u;
    words[0] = type | ((uint32_t)st << 16) | (d1 << 8) | d2;
    return 1;
}

int ump_unpack(const uint32_t *words, int nwords, uint8_t *bytes, int *nbytes) {
    if (nwords < 1) return 0;
    uint32_t w = words[0], type = w >> 28;
    if (type == 1 || type == 2) {
        uint8_t st = (uint8_t)(w >> 16);
        int dl = data_len(st);
        if (dl < 0) return 0;
        bytes[0] = st;
        if (dl > 0) bytes[1] = (uint8_t)(w >> 8) & 0x7F;
        if (dl > 1) bytes[2] = (uint8_t)w & 0x7F;
        *nbytes = dl + 1;
        return 1;
    }
    if (type == 3) {
        if (nwords < 2) return 0;
        int n = (int)((w >> 16) & 0xF);
        if (n > 6) return 0;
        uint8_t b[6] = {(uint8_t)(w >> 8), (uint8_t)w, (uint8_t)(words[1] >> 24), (uint8_t)(words[1] >> 16),
                        (uint8_t)(words[1] >> 8), (uint8_t)words[1]};
        for (int k = 0; k < n; k++) bytes[k] = b[k];
        *nbytes = n;
        return 2;
    }
    return 0;
}
