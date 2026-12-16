#include "commands.h"
#include "output.h"

#include "syscall.h"
#include "stdio.h"

#define SECONDS_PER_DAY 86400

/* Print n as two digits */
static void put_two_digits(unsigned int n) {
    putchar('0' + ((n / 10) % 10));
    putchar('0' + (n % 10));
}

void command_uptime(int argc, char *argv[]) {
    unsigned int seconds = sysuptime();
    unsigned int days = seconds / SECONDS_PER_DAY;
    seconds %= SECONDS_PER_DAY;
    print("up ");
    if (days > 0) {
        put_uint(days, 0);
        print((days == 1) ? " day, " : " days, ");
    }
    put_uint(seconds / 3600, 0);
    putchar(':');
    put_two_digits((seconds / 60) % 60);
    putchar(':');
    put_two_digits(seconds % 60);
    putchar('\n');
}
