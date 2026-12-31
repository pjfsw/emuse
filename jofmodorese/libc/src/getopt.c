#include <unistd.h>
#include <stdio.h>
#include <string.h>

char *optarg;
int optind = 1;
int opterr = 1;
int optopt;

/* "ls: unknown option -x", unless the program wants to say it itself */
static void print_option_error(const char *program, const char *problem, const char *options) {
    if ((opterr != 0) && (*options != ':')) {
        char message[80];
        snprintf(message, sizeof(message), "%s: %s -%c\n", program, problem, optopt);
        write(STDERR_FILENO, message, strlen(message));
    }
}

int getopt(int argc, char *const argv[], const char *options) {
    static const char *next = "";       // The options left in this word: "l" after the 'a' in "-al"
    if (optind == 1) {
        next = "";                      // The first call, or the program has started again
    }
    if (*next == '\0') {
        if ((optind >= argc) || (argv[optind][0] != '-') || (argv[optind][1] == '\0')) {
            return -1;                  // Not an option. "-" alone is not one either
        }
        next = &argv[optind][1];
        optind++;                       // Already here, so it is only 1 before the first option
        if (strcmp(next, "-") == 0) {
            next = "";
            return -1;                  // "--": the rest are not options, even with a '-' first
        }
    }

    optopt = *next++;
    const char *option = (optopt != ':') ? strchr(options, optopt) : NULL;
    if (option == NULL) {
        print_option_error(argv[0], "unknown option", options);
        return '?';
    }
    if (option[1] != ':') {
        return optopt;
    }

    // It takes an argument: the rest of the word, "-ofile", or the next one, "-o file"
    if (*next != '\0') {
        optarg = (char *)next;
        next = "";
    } else if (optind < argc) {
        optarg = argv[optind];
        optind++;
    } else {
        print_option_error(argv[0], "missing argument for", options);
        return (*options == ':') ? ':' : '?';
    }
    return optopt;
}
