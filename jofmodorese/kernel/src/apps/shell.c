#include "shell.h"

#include "types.h"
#include "syscall.h"

int shell_main(void) {
    while (true) {
        int c = sysgetc();
        if (c == '\r') {
            sysputc('\r');
            sysputc('\n');
        } else {
            sysputc(c);
        }
    }
    return 0;    
}