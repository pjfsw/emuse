#ifndef _SCHED_H
#define _SCHED_H

#include "types.h"
#include "task.h"

/* Currently running task (also used by context.asm) */
extern task_t *current;

/*
 * Create the idle task and start running the first ready task,
 * does not return. The idle task only runs when no other task is
 * ready.
 */
void scheduler_start(void);

/* Give up the CPU to the next ready task (context.asm) */
void task_yield(void);

/*
 * Called from the timer interrupt (context.asm) on every tick.
 * Counts the ticks and returns non-zero when the current task
 * should be switched out (time slice used up).
 */
int scheduler_tick(void);

/*
 * Select the next task to run and make it current. Called from
 * context.asm with interrupts disabled, after the context of the
 * current task has been saved.
 */
void scheduler_next(void);

/* All task slots, indexed by task id */
//extern task_t tasks[MAX_TASKS];

/* Create a task, returns NULL if no free slot */
task_t *schedule_task(const char *name, task_entry_t entry);

//* Non-zero if the stack of the task has not overflowed */
bool task_stack_ok(const task_t *t);

// The scheduler ISR
void scheduler_isr(void);

#endif
