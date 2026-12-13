#ifndef _SCHED_H
#define _SCHED_H

#include "arch.h"
#include "types.h"
#include "task.h"
#include "wait_queue.h"

#define TICK_HZ         150     // Timer frequency, see vectors_configure


/* Currently running task (also used by scheduler_arch.asm) */
extern Task *current;

/*
 * Create the init task (pid 1, a supervisor task running init) and the
 * idle task, and start running. Does not return. init starts the rest
 * of the system, idle only runs when no other task is ready.
 */
void scheduler_start(TaskEntry init);

/* Give up the CPU to the next ready task (scheduler_arch.asm) */
void task_yield(void);

/*
 * Called from the timer interrupt (scheduler_arch.asm) on every tick.
 * Counts the ticks and returns non-zero when the current task
 * should be switched out (time slice used up, or a more important
 * task is ready).
 */
int scheduler_tick(void);

/*
 * Select the next task to run and make it current. Called from
 * scheduler_arch.asm with interrupts disabled, after the context of the
 * current task has been saved.
 */
void scheduler_next(void);

/*
 * Create a user task with stacks from the heap. Returns NULL if there
 * is no free slot or no memory. Not with interrupts disabled.
 */
Task *schedule_utask(const char *name, TaskEntry entry);

/* As schedule_utask, for a supervisor task */
Task *schedule_stask(const char *name, TaskEntry entry);

/*
 * Create a user task, a child of the current one, that does not run
 * yet: the loader needs its pid before the program is in memory, so the
 * program's memory can belong to it. Start it with task_start, or throw
 * it away with task_discard. Returns NULL if there is no free slot or
 * no memory for its stacks. Not with interrupts disabled.
 */
Task *task_create_stopped(const char *name);

/*
 * Start a task from task_create_stopped at entry, in user mode, with
 * d0 and a0 set (the program's arguments). An rts from entry exits the
 * task, with d0 as the exit code.
 */
void task_start(Task *task, void *entry, uint32_t d0, uint32_t a0);

/*
 * Throw away a task from task_create_stopped that was never started,
 * with the memory allocated for it. Not with interrupts disabled.
 */
void task_discard(Task *task);


/* Set the priority of a task (PRIORITY_LOW, PRIORITY_NORMAL, ...) */
void task_set_priority(Task *task, uint8_t priority);

/*
 * Set when a task more important than current has become ready.
 * Checked by the timer tick and by scheduler_interrupt_exit, cleared
 * by scheduler_next.
 */
extern volatile uint8_t need_reschedule;

/*
 * The end of interrupt handlers that can wake tasks: jump here instead
 * of rte, with all registers as they were when the interrupt came.
 * Switches to a more important task that the handler made ready, if
 * the interrupted code allows a task switch (scheduler_arch.asm).
 */
void scheduler_interrupt_exit(void);

// The scheduler ISR
void scheduler_isr(void);

/*
 * End the current task with an exit code, never returns. The SYS_EXIT
 * system call, the code is in d1 as for all system calls.
 */
void task_exit(REG("d1") int code);

/*
 * Sleep for at least the given number of timer ticks. Other tasks run
 * in the meantime, the task is made ready again by the timer.
 */
void task_sleep_ticks(uint32_t ticks);

/*
 * The SYS_SLEEP system call: sleep for at least ms milliseconds,
 * rounded up to whole timer ticks (6.7 ms at 150 Hz).
 */
void task_sleep(REG("d1") uint32_t ms);

// Wait until woken up by queue
void wait_on(WaitQueue *queue);

/*
 * As wait_on, for waits that may last for ever (keys, a child): k_kill
 * ends them. Returns false, at once or after waiting, if the task has
 * been killed: the caller should give up and return to user mode,
 * where it exits.
 */
bool wait_on_interruptible(WaitQueue *queue);

// Wake up the next task in queue
void wake_up_next(WaitQueue *queue);

/*
 * Return address of all tasks: when the entry function returns, its
 * return value (d0) becomes the exit code through SYS_EXIT. Works in
 * both user and supervisor mode.
 */
void task_return(REG("d0") int code);

/*
 * The SYS_TASKLIST system call: copy information about up to capacity
 * tasks into buf, as one consistent snapshot. Returns the total number
 * of tasks, which can be more than capacity.
 */
int task_list(REG("d1") int capacity, REG("a1") TaskInfo *buf);

/*
 * The SYS_SPAWN system call: start entry as a new user task called
 * name, a child of the current task. Returns its pid, or -EAGAIN if
 * there is no free slot or no memory for its stacks. The caller should
 * k_wait for it: until then it keeps its slot when it has exited.
 */
int task_spawn(REG("d1") TaskEntry entry, REG("a1") const char *name);

/*
 * The SYS_WAIT system call: wait until the child task pid has exited,
 * or any child for WAIT_ANY, put its exit code in *exit_code (if not
 * NULL) and free its slot. An exited child keeps its slot until then,
 * or until its parent exits: init then collects it. Returns the pid of
 * the child, -ECHILD if there is no such child, or -EINTR if the
 * waiting task was killed.
 */
int k_wait(REG("d1") int pid, REG("a1") int *exit_code);

/*
 * The SYS_KILL system call: end task pid, as kill -9 does in Unix. It
 * exits with code EXIT_KILLED when it next returns to user mode, through
 * the normal task_exit: its files, memory and children are cleaned up.
 * A sleeping task, or one waiting for keys or a child, is woken for it.
 * Supervisor tasks (init, idle) are part of the kernel and can not be
 * killed. Returns 0, -ESRCH if there is no such task, or -EPERM for a
 * supervisor task.
 */
int k_kill(REG("d1") int pid);

/*
 * Called by the exception handlers (vectors.asm) when a CPU exception
 * (address error, illegal instruction, ...) comes from a user task:
 * reports message and the PC on the task's console, then ends the task
 * with EXIT_FAULT, cleaned up as usual. Does not return.
 */
void task_fault(REG("a0") const char *message, REG("d0") uint32_t pc);

// THe handler of scheduler traps 
void scheduler_trap_handler(void);

#endif
