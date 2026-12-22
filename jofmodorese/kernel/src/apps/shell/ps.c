#include "commands.h"
#include "output.h"

#include "syscall.h"
#include "stdio.h"
#include "taskinfo.h"

#define PS_CAPACITY 16           /* TaskInfo on the user stack: 28 bytes each */

static const char *state_names[] = {
    [TASK_FREE]     = "FREE",
    [TASK_READY]    = "READY",
    [TASK_RUNNING]  = "RUNNING",
    [TASK_SLEEPING] = "SLEEPING",
    [TASK_BLOCKED]  = "BLOCKED",
    [TASK_ZOMBIE]   = "ZOMBIE",
};

/* Print "used/size" of a stack, 11 characters wide */
static void put_stack(unsigned int used, unsigned int size) {
    put_uint(used, 5);
    print("/");
    put_uint(size, 4);
    print("  ");
}

void command_ps(int argc, char *argv[]) {
    TaskInfo list[PS_CAPACITY];
    int n = systasklist(list, PS_CAPACITY);
    int shown = n < PS_CAPACITY ? n : PS_CAPACITY;
    puts(" ID  STATE     STACK       USER STACK  NAME");
    for (int i = 0; i < shown; i++) {
        put_uint(list[i].id, 3);
        print("  ");
        put_padded(list[i].state <= TASK_ZOMBIE ? state_names[list[i].state] : "?", 10);
        put_stack(list[i].stack_used, list[i].stack_size);
        put_stack(list[i].user_stack_used, list[i].user_stack_size);
        puts(list[i].name);
    }
    if (n > shown) {
        print("... ");
        put_uint(n - shown, 0);
        puts(" more");
    }
}
