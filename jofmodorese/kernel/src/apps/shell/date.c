#include "commands.h"
#include "output.h"

#include "types.h"
#include "syscall.h"
#include "stdio.h"
#include "time.h"

#define LATEST_YEAR 2105        // time_t is unsigned 32 bits: early 2106 is the end

static const char *weekdays[7] = {
    "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
};

/* Print n with at least digits digits, zeros in front */
static void put_zero_padded(unsigned int n, int digits) {
    char text[11];
    int length = 0;
    do {
        text[length++] = '0' + (n % 10);
        n /= 10;
    } while (n != 0);
    for (int i = length; i < digits; i++) {
        putchar('0');
    }
    while (length > 0) {
        putchar(text[--length]);
    }
}

/*
 * Read a number of at most digits digits at *text, and step past it and
 * past one separator character after it, if it is separator. Returns
 * false if there is no digit, or the wrong character after it.
 */
static bool read_field(const char **text, int digits, char separator, int *value) {
    const char *c = *text;
    int number = 0;
    int count = 0;
    while ((count < digits) && (*c >= '0') && (*c <= '9')) {
        number = (number * 10) + (*c - '0');
        c++;
        count++;
    }
    if (count == 0) {
        return false;
    }
    if (separator != '\0') {
        if (*c != separator) {
            return false;
        }
        c++;
    }
    *text = c;
    *value = number;
    return true;
}

/*
 * Parse "YYYY-MM-DD" and "HH:MM" or "HH:MM:SS", two words of the command
 * line, into date. False if it is not a valid date
 */
static bool parse_date(const char *day_text, const char *time_text, struct tm *date) {
    int year, month, day, hour, minute;
    int second = 0;
    if (!read_field(&day_text, 4, '-', &year) || !read_field(&day_text, 2, '-', &month) ||
        !read_field(&day_text, 2, '\0', &day) || (*day_text != '\0') ||
        !read_field(&time_text, 2, ':', &hour) || !read_field(&time_text, 2, '\0', &minute)) {
        return false;
    }
    if (*time_text == ':') {
        time_text++;
        if (!read_field(&time_text, 2, '\0', &second)) {
            return false;
        }
    }
    if ((*time_text != '\0') || (year < 1970) || (year > LATEST_YEAR) || (month < 1) || (month > 12) ||
        (day < 1) || (hour > 23) || (minute > 59) || (second > 59)) {
        return false;
    }
    date->tm_year = year - 1900;
    date->tm_mon = month - 1;
    date->tm_mday = day;
    date->tm_hour = hour;
    date->tm_min = minute;
    date->tm_sec = second;
    // A day the month does not have (2026-02-30) comes back as another date
    time_t seconds = timegm(date);
    struct tm check;
    gmtime_r(&seconds, &check);
    return (check.tm_mday == day) && (check.tm_mon == (month - 1));
}

static void print_date(time_t seconds) {
    struct tm date;
    gmtime_r(&seconds, &date);
    put_zero_padded(date.tm_year + 1900, 4);
    putchar('-');
    put_zero_padded(date.tm_mon + 1, 2);
    putchar('-');
    put_zero_padded(date.tm_mday, 2);
    putchar(' ');
    put_zero_padded(date.tm_hour, 2);
    putchar(':');
    put_zero_padded(date.tm_min, 2);
    putchar(':');
    put_zero_padded(date.tm_sec, 2);
    putchar(' ');
    print(weekdays[date.tm_wday]);
    putchar('\n');
}

void command_date(int argc, char *argv[]) {
    if (argc > 1) {
        struct tm date;
        if ((argc != 3) || !parse_date(argv[1], argv[2], &date)) {
            print("Usage: date [YYYY-MM-DD HH:MM[:SS]]\n");
            return;
        }
        syssettime(timegm(&date));
    }
    time_t now = time(NULL);
    if (now == 0) {
        print("The time has not been set: date YYYY-MM-DD HH:MM[:SS]\n");
        return;
    }
    print_date(now);
}
