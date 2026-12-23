#ifndef _CLOCK_H
#define _CLOCK_H

#include "arch.h"
#include "types.h"

// Time, counted by the timer: seconds since boot, and the time of day as
// seconds since 1970-01-01 00:00:00, once it has been set. There is no
// clock chip yet: until one is read at boot, the time is set by hand.
// Local time: there are no time zones.

/* One timer tick: called by scheduler_tick, from the timer interrupt */
void clock_tick(void);

/* The SYS_UPTIME system call: seconds since boot */
uint32_t k_uptime(void);

/*
 * The SYS_UPTIME_MILLISECONDS system call: milliseconds since boot, in
 * steps of a timer tick (6.7 ms). Starts again from 0 after 49 days
 */
uint32_t k_uptime_milliseconds(void);

/* The SYS_TIME system call: seconds since 1970, or 0 if the time has not been set */
uint32_t k_time(void);

/* The SYS_SET_TIME system call: the time is now seconds since 1970. Returns 0, or -EINVAL for 0 */
int k_set_time(REG("d1") uint32_t seconds);

#endif
