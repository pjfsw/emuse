#include <time.h>
#include <stdbool.h>
#include <syscall.h>

#define SECONDS_PER_DAY     86400UL
#define EPOCH_YEAR          1970
#define EPOCH_WEEKDAY       4       // 1970-01-01 was a Thursday

static const unsigned char days_in_month[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

/*
 * For the years time_t can hold, 1970 to 2105: every fourth, except 2100
 * (2000 is one: divisible by 400). Without % : the 68000 divides in
 * software, and the loops below ask this for every year since 1970
 */
static bool is_leap_year(int year) {
    return ((year & 3) == 0) && (year != 2100);
}

/*
 * Days from 1970-01-01 to 1 January of year: 365 a year, plus the leap
 * days of the years before it (1972, 1976, ..., not 2100). Arithmetic
 * instead of a loop over the years: it runs for every file ls lists
 */
static unsigned long days_before_year(int year) {
    unsigned long leap_days = (year - 1969) / 4;
    if (year > 2100) {
        leap_days--;
    }
    return ((unsigned long)(year - EPOCH_YEAR) * 365) + leap_days;
}

static int month_length(int month, int year) {
    return days_in_month[month] + (((month == 1) && is_leap_year(year)) ? 1 : 0);
}

time_t time(time_t *timer) {
    time_t now = systime();
    if (timer != NULL) {
        *timer = now;
    }
    return now;
}

struct tm *gmtime_r(const time_t *timer, struct tm *result) {
    time_t seconds = *timer;
    // The 68000 divides by up to 65535 in hardware (two divu.w), larger divisors
    // take a slow loop: halve first, 86400 = 2 * 43200
    unsigned long days = (seconds >> 1) / (SECONDS_PER_DAY / 2);
    unsigned long rest = seconds - (days * SECONDS_PER_DAY);
    result->tm_hour = rest / 3600;
    result->tm_min = (rest / 60) % 60;
    result->tm_sec = rest % 60;
    result->tm_wday = (days + EPOCH_WEEKDAY) % 7;

    // The year: counting 365 days a year can only overshoot by one, as the
    // leap days add up to less than a year. Then whole months: at most 11 rounds
    int year = EPOCH_YEAR + (days / 365);
    if (days_before_year(year) > days) {
        year--;
    }
    days -= days_before_year(year);
    unsigned long length;
    result->tm_year = year - 1900;
    result->tm_yday = days;
    int month = 0;
    while (days >= (length = month_length(month, year))) {
        days -= length;
        month++;
    }
    result->tm_mon = month;
    result->tm_mday = days + 1;
    result->tm_isdst = 0;
    return result;
}

time_t timegm(struct tm *date) {
    int year = date->tm_year + 1900;
    unsigned long days = days_before_year(year);
    for (int m = 0; m < date->tm_mon; m++) {
        days += month_length(m, year);
    }
    days += date->tm_mday - 1;
    return (days * SECONDS_PER_DAY) + (date->tm_hour * 3600UL) + (date->tm_min * 60UL) + date->tm_sec;
}
