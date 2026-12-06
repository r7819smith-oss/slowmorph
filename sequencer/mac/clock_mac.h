/* Monotonic time and absolute sleeps for the Genvolve Live timing thread.
 * macOS: mach_absolute_time / mach_wait_until and a time-constraint thread
 * policy. Elsewhere (Linux, for tests): CLOCK_MONOTONIC, clock_nanosleep and
 * SCHED_FIFO when permitted. */
#ifndef GV_CLOCK_MAC_H
#define GV_CLOCK_MAC_H

#include <stdint.h>

uint64_t lt_now_ns(void);                 /* monotonic nanoseconds */
void     lt_sleep_until(uint64_t ns);     /* sleep until lt_now_ns() >= ns */
/* Best effort: ask the OS to treat the calling thread as real-time with this
 * period. Returns 1 if granted, 0 if not (playback still works). */
int      lt_make_realtime(uint64_t period_ns);

#endif
