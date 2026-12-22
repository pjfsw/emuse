#ifndef _TASK_H
#define _TASK_H

#include "types.h"
#include "taskinfo.h"
#include "path.h"

#define MAX_TASKS       16
#define TASK_STACK_SIZE 4096    /* Bytes per task: ps shows how much a task used */
#define USER_STACK_SIZE 2048    /* Bytes per task */
#define TASK_NAME_LEN   16      /* Including terminator */
#define MAX_OPEN_FILES  8       // Per task, STDIN, STDOUT and STDERR included

struct Console;
struct File;

typedef struct Task {
    uint32_t     ssp;         /* MUST be first: saved stack pointer, offset 0 in scheduler_arch.asm */
    uint32_t     usp;         /* MUST be second: saved user stack pointer, offset 4 in scheduler_arch.asm */
    uint8_t      kill_requested;    // MUST be third, offset 8 in scheduler_arch.asm: k_kill was called, exit
                                    // when it next returns to user mode
    bool         interruptible;     // In wait_on_interruptible: k_kill may take it out of the queue
    struct WaitQueue *waiting_in;   // The queue wait_on put it in, NULL when not waiting
    bool         is_supervisor;     // Runs in supervisor mode, part of the kernel (init, idle): can not be killed
    struct Task *next;        /* Ready queue / wait queue link */
    TaskState    state;       
    uint8_t      priority;      /* Used by the scheduler: base_priority, or higher while inherited */
    uint8_t      base_priority; /* Set by task_set_priority */
    uint8_t      mutexes_held;  // Inherited priority is kept until this is back at 0
    uint16_t     id;          /* pid: unique among existing tasks, never 0 (the kernel) */
    uint16_t     parent_id;     // pid of the task that started it, 0 for the kernel. init (1) once that has exited
    uint32_t     wake_tick;
    uint32_t    *stack_base;  /* Lowest address of supervisor stack, holds STACK_MAGIC */
    uint32_t    *user_stack_base;  /* Lowest address of user stack, holds STACK_MAGIC */
    uint16_t     stack_size;        // In bytes, for the stack use systasklist shows
    uint16_t     user_stack_size;
    char         name[TASK_NAME_LEN];  /* Copied, always zero-terminated */
    int32_t      exit_code;   /* Return value of the entry function, valid when TASK_ZOMBIE */
    struct Console *console;    // Passed on to tasks it starts
    struct File *files[MAX_OPEN_FILES];    // Open files by fd, NULL when free (file_descriptor.c)
    char current_directory[PATH_SIZE];  // Normalized: "SD0:DIR/SUB", "" before a volume is mounted
} Task;

/* The return value becomes the exit code of the task */
typedef int (*TaskEntry)(void);


#endif
