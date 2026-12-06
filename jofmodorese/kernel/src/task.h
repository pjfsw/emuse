#ifndef _TASK_H
#define _TASK_H

#include "types.h"

#define MAX_TASKS       16
#define TASK_STACK_SIZE 2048    /* Bytes per task */
#define USER_STACK_SIZE 2048    /* Bytes per task */
#define TASK_NAME_LEN   16      /* Including terminator */

typedef enum {
    TASK_FREE = 0,          /* Slot unused (BSS is cleared, so all slots start free) */
    TASK_READY,
    TASK_RUNNING,
    TASK_SLEEPING,          /* Waiting for wake_tick */
    TASK_BLOCKED,           /* Waiting for an event */
    TASK_ZOMBIE             /* Finished, slot not yet reclaimed */
} TaskState;

struct Console;

typedef struct Task {
    uint32_t     ssp;         /* MUST be first: saved stack pointer, offset 0 in context.asm */
    uint32_t     usp;         /* MUST be second: saved user stack pointer, offset 4 in context.asm */
    struct Task *next;        /* Ready queue / wait queue link */
    TaskState    state;       
    uint8_t      priority;
    uint16_t     id;          /* Index in tasks[] */
    uint32_t     wake_tick;
    uint32_t    *stack_base;  /* Lowest address of supervisor stack, holds STACK_MAGIC */
    uint32_t    *user_stack_base;  /* Lowest address of user stack, holds STACK_MAGIC */
    char         name[TASK_NAME_LEN];  /* Copied, always zero-terminated */
    int32_t      exit_code;   /* Return value of the entry function, valid when TASK_ZOMBIE */
    struct Console *console;     
} Task;

/* The return value becomes the exit code of the task */
typedef int (*TaskEntry)(void);


#endif
