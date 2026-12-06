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
} TaskInfo;

#endif
