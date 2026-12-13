#ifndef _TIME_H
#define _TIME_H

#include <stddef.h>

// Seconds since 1970-01-01 00:00:00. Local time: there are no time zones.
// Unsigned 32 bits, so until the year 2106
typedef unsigned long time_t;

// A date and time, as in POSIX
struct tm {
    int tm_sec;                 // 0-59
    int tm_min;                 // 0-59
    int tm_hour;                // 0-23
    int tm_mday;                // Day of the month, 1-31
    int tm_mon;                 // Month, 0-11
    int tm_year;                // Years since 1900
    int tm_wday;                // Day of the week, 0-6, Sunday is 0
    int tm_yday;                // Day of the year, 0-365
    int tm_isdst;               // Daylight saving time: always 0
};

/* The time of day, also stored in *timer if timer is not NULL. 0 if it has not been set */
time_t time(time_t *timer);

/* Turn *timer into a date in *result. Returns result */
struct tm *gmtime_r(const time_t *timer, struct tm *result);

/*
 * Turn a date into seconds since 1970: the reverse of gmtime_r, using
 * tm_year, tm_mon, tm_mday, tm_hour, tm_min and tm_sec. They must be
 * in range, and the date 1970 or later.
 */
time_t timegm(struct tm *date);

#endif
