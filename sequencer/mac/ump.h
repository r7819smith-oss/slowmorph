/* MIDI 1.0 bytes to Universal MIDI Packets (MIDI 1.0 protocol), for
 * CoreMIDI's MIDISendEventList (macOS 11+). Pure C, tested on Linux. */
#ifndef GV_UMP_H
#define GV_UMP_H

#include <stdint.h>

/* Packs one complete MIDI 1.0 message (channel voice, system common or
 * real-time, or a whole SysEx F0 ... F7) into UMP words on group 0.
 * Returns the number of words written, 0 if the message is not valid or
 * does not fit in max words. */
int ump_pack(const uint8_t *msg, int len, uint32_t *words, int max);

/* The reverse, for tests and for input later: unpacks one UMP message
 * starting at words[0] into bytes (SysEx data without F0/F7 for a type 3
 * packet). Returns its word count (1 or 2) and sets *nbytes, or 0. */
int ump_unpack(const uint32_t *words, int nwords, uint8_t *bytes, int *nbytes);

#endif
