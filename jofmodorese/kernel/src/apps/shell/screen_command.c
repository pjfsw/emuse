#include "commands.h"
#include "output.h"

#include "syscall.h"
#include "types.h"
#include "string.h"

typedef struct {
    const char *name;
    int font;
} Choice;

static const Choice choices[] = {
    { "on",   SCREEN_FONT_4X10 },
    { "4x10", SCREEN_FONT_4X10 },
    { "6x8",  SCREEN_FONT_6X8 },
    { "6x10", SCREEN_FONT_6X10 },
    { "off",  SCREEN_OFF }
};

#define CHOICE_COUNT (sizeof(choices) / sizeof(choices[0]))

void command_screen(int argc, char *argv[]) {
    for (int i = 0; (argc == 2) && (i < CHOICE_COUNT); i++) {
        if (strcmp(argv[1], choices[i].name) == 0) {
            int result = syssetscreen(choices[i].font);
            if (result < 0) {
                print_error("screen", result);
            }
            return;
        }
    }
    print("Usage: screen <on|4x10|6x8|6x10|off>\n");
    print("  4x10  80x24 characters, also with on\n");
    print("  6x8   53x30 characters\n");
    print("  6x10  53x24 characters\n");
}
