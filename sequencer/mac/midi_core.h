/* CoreMIDI output for Genvolve Live (macOS only; elsewhere it reports that).
 *
 * A destination is found by a case-insensitive substring of its display name
 * the first time, then followed by its CoreMIDI unique ID, so a replugged
 * device is found again even if another device has a similar name. If the
 * ID is gone (a different unit, or a reset MIDI setup) the name is tried
 * again. poll() rescans and may be called without the host lock: the
 * endpoint is swapped atomically and send() never blocks on it. */
#ifndef GV_MIDI_CORE_H
#define GV_MIDI_CORE_H

#include <stddef.h>
#include "../src/midi.h"

/* Opens an output to the first destination whose name contains match. If it
 * is not there yet, returns an output that waits for it (poll() connects).
 * NULL (with err) only if CoreMIDI is unavailable. */
Midi *midi_core_open(const char *match, char *err, size_t errlen);

/* Prints every MIDI destination: number, name and unique ID. Returns how
 * many, or -1 if CoreMIDI is unavailable. */
int midi_core_list(void);

#ifdef __APPLE__
#include <CoreMIDI/CoreMIDI.h>
/* The shared CoreMIDI client (made on first use), 0 if unavailable. */
MIDIClientRef midi_core_client(void);
#endif

#endif
