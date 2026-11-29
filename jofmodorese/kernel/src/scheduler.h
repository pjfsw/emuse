#ifndef _SCHED_H
#define _SCHED_H

#include "arch.h"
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

/* Create a user task, returns NULL if no free slot */
task_t *schedule_utask(const char *name, task_entry_t entry);

/* Create a supervisor task, returns NULL if no free slot */
task_t *schedule_stask(const char *name, task_entry_t entry);

// The scheduler ISR
void scheduler_isr(void);

/*
 * End the current task with an exit code, never returns. Entered by
 * rts when the entry function of a supervisor task returns (d0 holds
 * the return value), or from the SYS_EXIT system call.
 */
void task_exit(REG("d0") int code);

/*
 * Return address of user tasks (scheduler_arch.asm), calls SYS_EXIT
 * with the return value in d0 as exit code
 */
void task_exit_user_mode(void);

// THe handler of scheduler traps 
void scheduler_trap_handler(void);

#endif
