#include "console.h"
#include "scheduler.h"
#include "bios.h"

static Console consoles[1];
Console *current_console = &consoles[0];

int k_getc(void) {
    if (current->console == NULL) {
        return -1;              /* The task has no input */
    }
    return input_getc(&current->console->input);
}

void k_putc(REG("d1") int c) {
    if (current->console == NULL) {
        return;                 /* No console: drop it */
    }
    bios_putc(c);               /* Later: the console's output buffer */
}

void k_puts(REG("d1") char *s) {
    if (current->console == NULL) {
        return;                 /* No console: drop it */
    }
    bios_puts(s);               /* Later: the console's output buffer */
}

void dispatch_input(REG("d0") uint8_t c) {
    input_add(&current_console->input, c);
}
