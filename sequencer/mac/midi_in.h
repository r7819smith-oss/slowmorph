/* CoreMIDI input for Genvolve Live controllers (macOS only; elsewhere
 * midi_in_open reports that). Like midi_core outputs, a source is found by a
 * case-insensitive substring of its name, then followed by its unique ID,
 * so an unplugged controller is picked up again when it comes back.
 *
 * Messages arrive on CoreMIDI's thread and are queued in a lock-free ring
 * (one writer, one reader); the main loop reads them with midi_in_read().
 * Only channel voice and system common / real-time messages are queued;
 * SysEx from controllers is not needed yet and is dropped. */
#ifndef GV_MIDI_IN_H
#define GV_MIDI_IN_H

#include <stddef.h>
#include <stdint.h>

typedef struct MidiIn MidiIn;

/* Opens an input from the first source whose name contains match; waits
 * for it if it is not there yet. NULL (with err) if CoreMIDI is unavailable. */
MidiIn *midi_in_open(const char *match, char *err, size_t errlen);
/* Rescans and (re)connects; returns 1 while connected. Main thread. */
int midi_in_poll(MidiIn *in);
/* Copies the next queued message into msg; returns its length, 0 if none. */
int midi_in_read(MidiIn *in, uint8_t *msg, int max);
/* The source's name, or what it waits for. */
const char *midi_in_desc(const MidiIn *in);
void midi_in_close(MidiIn *in);

#endif
