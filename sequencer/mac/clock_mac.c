#define _GNU_SOURCE
#include "clock_mac.h"

#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#include <pthread.h>

static mach_timebase_info_data_t tb;

static void timebase(void) { if (!tb.denom) mach_timebase_info(&tb); }

uint64_t lt_now_ns(void) {
    timebase();
    return mach_absolute_time() * tb.numer / tb.denom;
}

void lt_sleep_until(uint64_t ns) {
    timebase();
    mach_wait_until(ns * tb.denom / tb.numer);
}

int lt_make_realtime(uint64_t period_ns) {
    timebase();
    uint64_t per = period_ns * tb.denom / tb.numer;
    thread_time_constraint_policy_data_t p;
    p.period = (uint32_t)per;
    p.computation = (uint32_t)(per / 4);   /* a tick takes far less than this */
    p.constraint = (uint32_t)(per / 2);
    p.preemptible = 1;
    kern_return_t r = thread_policy_set(pthread_mach_thread_np(pthread_self()), THREAD_TIME_CONSTRAINT_POLICY,
                                        (thread_policy_t)&p, THREAD_TIME_CONSTRAINT_POLICY_COUNT);
    return r == KERN_SUCCESS;
}

#else
#include <pthread.h>
#include <sched.h>
#include <time.h>

uint64_t lt_now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ULL + (uint64_t)t.tv_nsec;
}

void lt_sleep_until(uint64_t ns) {
    struct timespec t = {.tv_sec = (time_t)(ns / 1000000000ULL), .tv_nsec = (long)(ns % 1000000000ULL)};
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL) != 0) {}
}

int lt_make_realtime(uint64_t period_ns) {
    (void)period_ns;
    struct sched_param sp = {.sched_priority = 10};
    return pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) == 0;
}
#endif
