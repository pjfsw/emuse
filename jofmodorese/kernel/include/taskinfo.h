#ifndef _TASKINFO_H
#define _TASKINFO_H

#include <stdint.h>

/* Task states, shared by the kernel (Task) and apps (TaskInfo) */
typedef enum {
    TASK_FREE = 0,          /* Slot unused (BSS is cleared, so all slots start free) */
    TASK_READY,
    TASK_RUNNING,
    TASK_SLEEPING,          /* Waiting for wake_tick */
    TASK_BLOCKED,           /* Waiting for an event */
    TASK_ZOMBIE             /* Finished, slot not yet reclaimed */
} TaskState;

/*
 * Task priorities, higher runs first. Round robin only among tasks of
 * the same priority, so a high priority task must block quickly or
 * the tasks below it never run.
 */
#define PRIORITY_IDLE       0   /* Only the idle task */
#define PRIORITY_LOW        10  /* Background work */
#define PRIORITY_NORMAL     20  /* Default for new tasks */
#define PRIORITY_HIGH       30  /* Interactive: the shell, later input handling */

#define TASK_INFO_NAME_LEN 16   /* Including terminator */

/*
 * The public view of a task, filled in by systasklist. Only what apps
 * may see: the kernel's Task can change without breaking them.
 */
typedef struct {
    uint16_t id;
    uint8_t  state;             /* TaskState */
    uint8_t  priority;
    char     name[TASK_INFO_NAME_LEN];  /* Always zero-terminated */
    uint16_t stack_used;        // The most of its supervisor stack it ever used, in bytes...
    uint16_t stack_size;        // ...of this many
    uint16_t user_stack_used;   // The same for its user stack
    uint16_t user_stack_size;
} TaskInfo;

#endif
