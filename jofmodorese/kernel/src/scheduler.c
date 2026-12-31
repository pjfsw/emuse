#include "types.h"
#include "bios.h"
#include "scheduler.h"
#include "irq.h"
#include "kstring.h"
#include "syscall.h"
#include "wait_queue.h"
#include "console.h"
#include "allocator.h"
#include "file_descriptor.h"
#include "clock.h"
#include "errors.h"

#define SLICE_TICKS     3       /* Time slice, 20 ms at 150 Hz */

/* ms to ticks as a multiplication: TICK_HZ / 1000 scaled by 65536 */
#define MS_TO_TICKS_MUL ((TICK_HZ * 65536UL) / 1000)

#define STACK_MAGIC     0xDEADBEEF
#define STACK_FILL      0x5A5A5A5A  // New stacks are filled with it: words still holding it were never used
#define STASK_INITIAL_SR 0x2200  // Supervisor mode, interrupt mask 2 (see isr_configure)
#define UTASK_INITIAL_SR 0x0200  // User mode
#define SR_SUPERVISOR    0x2000  // The S bit
#define SAVED_REGS      15      /* d0-d7/a0-a6, see scheduler_arch.asm */

Task *current;
static Task *idle;
static volatile uint8_t slice_left;
static volatile uint32_t jiffies;   /* Timer ticks since start */
volatile uint8_t need_reschedule;   /* A task with higher priority than current is ready */
static Task tasks[MAX_TASKS];

// init and idle are created before any task runs, so their stacks can
// not come from the heap (the allocator's mutex needs a running task).
// They never exit. All other tasks get their stacks from allocate_kernel.
static uint32_t init_stack[TASK_STACK_SIZE / 4];
static uint32_t init_user_stack[USER_STACK_SIZE / 4];

// Idle never runs in user mode: its user stack only holds STACK_MAGIC
// and the task_return address. Its supervisor stack is still used by
// the interrupts that arrive while it runs.
#define IDLE_STACK_SIZE         512
#define IDLE_USER_STACK_SIZE    8
static uint32_t idle_stack[IDLE_STACK_SIZE / 4];
static uint32_t idle_user_stack[IDLE_USER_STACK_SIZE / 4];

#define PID_IDLE        0       // Idle is the kernel when nothing else runs
#define PID_KERNEL      0       // parent_id of the tasks the kernel starts itself
#define PID_INIT        1       // The first task: it gets the children of tasks that exit, and collects them

// Tasks in k_wait: woken whenever a task exits, each then looks for its own child
static WaitQueue exit_waiters;

/* Restore the context of current and run it (scheduler_arch.asm) */
void task_run_first(void);

static Task *schedule_task(const char *name, TaskEntry entry, uint16_t initial_sr,
                           uint32_t *stack, size_t stack_size,
                           uint32_t *user_stack, size_t user_stack_size);

/* Runs when no other task is ready, a woken task takes over at once */
static int idle_task(void) {
    while (1);
    return 0;
}

/*
 * Make a task ready. If it is more important than the running task, the
 * next interrupt exit or timer tick switches to it. Interrupts disabled.
 */
static void make_ready(Task *task) {
    task->state = TASK_READY;
    if (current != NULL && task->priority > current->priority) {
        need_reschedule = 1;
    }
}

/* Make the sleeping tasks whose wake_tick has passed ready */
static void wake_sleepers(void) {
    uint32_t now = jiffies;     /* Read the volatile once */
    /* Pointer instead of index: tasks[i] costs a multiplication */
    for (Task *t = tasks; t < &tasks[MAX_TASKS]; t++) {
        /* Signed difference: correct also when jiffies wraps around */
        if (t->state == TASK_SLEEPING && (int32_t)(now - t->wake_tick) >= 0) {
            make_ready(t);
        }
    }
}

int scheduler_tick(void) {
    jiffies++;
    clock_tick();
    if (current == NULL) {
        return 0;               /* Scheduler not started yet */
    }
    wake_sleepers();
    if (need_reschedule) {
        return 1;               /* A more important task is ready */
    }
    return --slice_left == 0;
}

static bool is_stack_ok(const uint32_t *stack_base) {
    return stack_base[0] == STACK_MAGIC;
}

static void stack_overflow(const char *which) {
    bios_puts("\r\n");
    bios_puts(which);
    bios_puts(" stack overflow in task ");
    bios_puts(current->name);
    bios_puts(", halted\r\n");
    while (1);
}

/*
 * The ready task with the highest priority, round robin among tasks of
 * the same priority: the search starts after current, and only a higher
 * priority replaces the first one found. The idle task if no other
 * task is ready.
 */
void scheduler_next(void) {
    if (!is_stack_ok(current->stack_base)) {
        stack_overflow("Supervisor");
    }
    if (!is_stack_ok(current->user_stack_base)) {
        stack_overflow("User");
    }
    if (current->state == TASK_RUNNING) {
        current->state = TASK_READY;
    }
    Task *next = idle;
    Task *t = current;
    /* Pointer instead of index: tasks[i] costs a multiplication */
    for (int n = 0; n < MAX_TASKS; n++) {
        if (++t == &tasks[MAX_TASKS]) {
            t = tasks;
        }
        if (t->state == TASK_READY && t->priority > next->priority) {
            next = t;
        }
    }
    current = next;
    current->state = TASK_RUNNING;
    slice_left = SLICE_TICKS;
    need_reschedule = 0;        /* The most important ready task runs now */
}

void scheduler_start(TaskEntry init) {
    uint16_t sr = irq_save();   /* No task switch before the first task runs */
    Task *first = schedule_task("init", init, STASK_INITIAL_SR,     // The first pid: 1
                                init_stack, sizeof(init_stack), init_user_stack, sizeof(init_user_stack));
    idle = schedule_task("idle", idle_task, STASK_INITIAL_SR,
                         idle_stack, sizeof(idle_stack), idle_user_stack, sizeof(idle_user_stack));
    if ((first == NULL) || (idle == NULL)) {
        irq_restore(sr);
        bios_puts("\r\nNo free slot for init or idle task, halted\r\n");
        while (1);
    }
    make_ready(first);
    make_ready(idle);
    idle->priority = PRIORITY_IDLE;
    idle->base_priority = PRIORITY_IDLE;
    current = idle;
    scheduler_next();               /* First ready task, or idle */
    task_run_first();           /* Restores the SR of the new task */
}

void task_exit(REG("d1") int code) {
    file_descriptors_close_all(current);    // Before irq_save: closing may take a mutex
    allocator_free_all(current->id);    // Before irq_save: it takes a mutex
    irq_save();                /* Not restored, this task never runs again */
    current->exit_code = code;
    current->state = TASK_ZOMBIE;
    // Its children go to init, which collects them when they exit. Their
    // parent_id must not stay: the pid can be handed out again
    for (Task *t = tasks; t < &tasks[MAX_TASKS]; t++) {
        if ((t->state != TASK_FREE) && (t->parent_id == current->id)) {
            t->parent_id = PID_INIT;
        }
    }
    // Wake the tasks waiting for a child: one of them may be waiting for this one
    Task *waiter;
    while ((waiter = wait_queue_take(&exit_waiters)) != NULL) {
        make_ready(waiter);
    }
    task_yield();               /* Never returns, a zombie is never selected */
    while (true) {};
}

/* Write value as 8 hex digits at text, returns the position after them */
static char *put_hex32(char *text, uint32_t value) {
    static const char digits[] = "0123456789ABCDEF";
    for (int i = 7; i >= 0; i--) {
        text[i] = digits[value & 0xF];
        value >>= 4;
    }
    return text + 8;
}

/* Copy s to text, returns the position after it */
static char *put_text(char *text, const char *s) {
    while (*s != '\0') {
        *text++ = *s++;
    }
    return text;
}

void task_fault(REG("a0") const char *message, REG("d0") uint32_t pc) {
    // One line on the task's console, so whoever started it sees why it ended
    if (current->console != NULL) {
        char line[TASK_NAME_LEN + 64];  // The messages in vectors.asm are shorter than 30 characters
        char *text = put_text(line, "\n");
        text = put_text(text, current->name);
        text = put_text(text, ": ");
        text = put_text(text, message);
        text = put_text(text, " at $");
        text = put_hex32(text, pc);
        text = put_text(text, ", ended\n");
        console_write(current->console, line, text - line);
    }
    task_exit(EXIT_FAULT);
}

/*
 * Milliseconds to ticks, rounded up. Split in two halves so that
 * the multiplication can not overflow for any 32-bit ms.
 */
static uint32_t ms_to_ticks(uint32_t ms) {
    return (ms >> 16) * MS_TO_TICKS_MUL
        + (((ms & 0xffff) * MS_TO_TICKS_MUL + 0xffff) >> 16);
}

void task_sleep_ticks(uint32_t ticks) {
    uint16_t sr = irq_save();   /* The timer must not see a half updated task */
    if (current->kill_requested) {
        irq_restore(sr);
        return;                 // Killed: back to user mode at once, to exit
    }
    current->wake_tick = jiffies + ticks;
    current->state = TASK_SLEEPING;
    task_yield();               /* Returns when woken and selected again */
    irq_restore(sr);
}

void task_sleep(REG("d1") uint32_t ms) {
    /* One extra tick: the current tick has already partly passed */
    task_sleep_ticks(ms_to_ticks(ms) + 1);
}

void task_return(REG("d0") int code) {
    sysexit(code);
    while (true) {};
}

void wait_on(WaitQueue *queue) {
    uint16_t sr = irq_save();   // The timer must not see a half updated task 
    current->state = TASK_BLOCKED;
    current->waiting_in = queue;
    wait_queue_add(queue, current);
    task_yield();               // Returns when woken and selected again 
    current->waiting_in = NULL;
    irq_restore(sr);
}

bool wait_on_interruptible(WaitQueue *queue) {
    uint16_t sr = irq_save();   // k_kill must not come between the check and the wait
    if (!current->kill_requested) {
        current->interruptible = true;
        wait_on(queue);
        current->interruptible = false;
    }
    bool alive = !current->kill_requested;
    irq_restore(sr);
    return alive;
}

void wake_up_next(WaitQueue *queue) {
    uint16_t sr = irq_save();   // The timer must not see a half updated task 
    Task *task = wait_queue_take(queue);
    if (task != NULL) {
        make_ready(task);
    }
    irq_restore(sr);
}


/* True if a task, zombies included, has this pid. Interrupts disabled */
static bool pid_in_use(uint16_t pid) {
    for (Task *t = tasks; t < &tasks[MAX_TASKS]; t++) {
        if ((t->state != TASK_FREE) && (t->id == pid)) {
            return true;
        }
    }
    return false;
}

/*
 * The next pid from a running counter, skipping pids that tasks still
 * have after the counter has wrapped around. 0 is never handed out: it
 * means the kernel. Interrupts disabled.
 */
static uint16_t allocate_pid(void) {
    static uint16_t next_pid = 1;
    while (true) {
        uint16_t pid = next_pid++;
        if (next_pid == OWNER_DRIVERS) {    // Start again: the pids from there on are not used
            next_pid = 1;
        }
        if (!pid_in_use(pid)) {
            return pid;
        }
    }
}

/* Fill stack (size bytes) with STACK_FILL, to see later how much of it was used */
static void fill_stack(uint32_t *stack, size_t size) {
    for (size_t i = 0; i < (size / 4); i++) {
        stack[i] = STACK_FILL;
    }
}

/*
 * The most of stack (size bytes) that was ever used, in bytes: stacks
 * grow down, so everything above the lowest word that no longer holds
 * STACK_FILL. Word 0 holds STACK_MAGIC, so a stack that was used all
 * the way down shows as full.
 */
static uint16_t stack_used(const uint32_t *stack, size_t size) {
    size_t i = 1;
    while ((i < (size / 4)) && (stack[i] == STACK_FILL)) {
        i++;
    }
    return (uint16_t)(size - (i * 4));
}

/*
 * Create a task in a free slot, on the given stacks (sizes in bytes).
 * The idle task gets pid 0, all others the next free pid. The
 * supervisor stack is prepared as if
 * the task had been switched out (the context layout of
 * scheduler_arch.asm):
 *
 *   high address: task_return return address when entry returns
 *                 entry       PC  \ exception frame used by rte
 *                 SR              /
 *   ssp ->        d0-d7/a0-a6 all zero
 *
 * The user stack only holds the return address of user tasks:
 *
 *   high address: task_return
 *   usp ->
 *
 * The task does not run yet: it is created blocked, not in any queue.
 * The caller starts it, with make_ready or task_start.
 *
 * Returns NULL if there is no free slot.
 */
static Task *schedule_task(const char *name, TaskEntry entry, uint16_t initial_sr,
                           uint32_t *stack, size_t stack_size,
                           uint32_t *user_stack, size_t user_stack_size) {
    fill_stack(stack, stack_size);  // Before the interrupts are off: nothing else uses them yet
    fill_stack(user_stack, user_stack_size);
    uint16_t sr = irq_save();   /* The scheduler must not see a half created task */
    for (Task *t = tasks; t < &tasks[MAX_TASKS]; t++) {
        if (t->state != TASK_FREE) {
            continue;
        }
        // Set exit routine for user mode tasks
        uint32_t *usp = &user_stack[user_stack_size / 4];
        *--usp = (uint32_t)task_return;
        t->usp = (uint32_t)usp;        

        uint8_t *sp = (uint8_t *)&stack[stack_size / 4];
        sp -= 4;
        *(uint32_t *)sp = (uint32_t)task_return;
        sp -= 4;
        *(uint32_t *)sp = (uint32_t)entry;
        sp -= 2;
        *(uint16_t *)sp = initial_sr;
        for (int r = 0; r < SAVED_REGS; r++) {
            sp -= 4;
            *(uint32_t *)sp = 0;
        }
        stack[0] = STACK_MAGIC;
        user_stack[0] = STACK_MAGIC;

        t->ssp = (uint32_t)sp;
        t->next = NULL;
        t->priority = PRIORITY_NORMAL;
        t->base_priority = PRIORITY_NORMAL;
        t->mutexes_held = 0;
        t->state = TASK_BLOCKED;
        t->id = (entry == idle_task) ? PID_IDLE : allocate_pid();
        t->parent_id = (current != NULL) ? current->id : PID_KERNEL;
        t->kill_requested = false;
        t->is_supervisor = ((initial_sr & SR_SUPERVISOR) != 0);
        t->interruptible = false;
        t->waiting_in = NULL;
        t->wake_tick = 0;
        t->exit_code = 0;
        t->console = current != NULL ? current->console : console_default();
        file_descriptors_init(t);
        t->stack_base = stack;
        t->user_stack_base = user_stack;
        t->stack_size = (uint16_t)stack_size;
        t->user_stack_size = (uint16_t)user_stack_size;
        kstrlcpy(t->name, name, TASK_NAME_LEN);
        kstrlcpy(t->current_directory, (current != NULL) ? current->current_directory : "", PATH_SIZE);
        irq_restore(sr);
        return t;
    }
    irq_restore(sr);
    return NULL;
}

/*
 * Make the slot of zombie free, and free its stacks. Called with
 * interrupts disabled (sr is what to restore them to): they are
 * restored before the stacks are freed, as the allocator takes a mutex.
 */
static void reap(Task *zombie, uint16_t sr) {
    uint32_t *stack = zombie->stack_base;
    uint32_t *user_stack = zombie->user_stack_base;
    zombie->state = TASK_FREE;
    irq_restore(sr);
    free_kernel(stack);
    free_kernel(user_stack);
}

int k_wait(REG("d1") int pid, REG("a1") int *exit_code) {
    uint16_t sr = irq_save();   // The child must not exit between looking and going to sleep
    while (true) {
        bool has_child = false;
        Task *exited = NULL;    // A child to collect
        for (Task *t = tasks; t < &tasks[MAX_TASKS]; t++) {
            if ((t->state != TASK_FREE) && (t->parent_id == current->id) &&
                ((pid == WAIT_ANY) || (t->id == pid))) {
                has_child = true;
                if (t->state == TASK_ZOMBIE) {
                    exited = t;
                }
            }
        }
        if (!has_child) {
            irq_restore(sr);
            return -ECHILD;     // No such task, or not a child of this one
        }
        if (exited != NULL) {
            int exited_pid = exited->id;
            int code = exited->exit_code;
            reap(exited, sr);
            if (exit_code != NULL) {
                *exit_code = code;
            }
            return exited_pid;
        }
        if (!wait_on_interruptible(&exit_waiters)) {   // Until some task exits, then look again
            irq_restore(sr);
            return -EINTR;      // Killed while waiting
        }
    }
}

int k_kill(REG("d1") int pid) {
    uint16_t sr = irq_save();   // The task must not change state while it is marked
    Task *task = NULL;
    for (Task *t = tasks; t < &tasks[MAX_TASKS]; t++) {
        if ((t->state != TASK_FREE) && (t->state != TASK_ZOMBIE) && (t->id == pid)) {
            task = t;
        }
    }
    if (task == NULL) {
        irq_restore(sr);
        return -ESRCH;
    }
    if (task->is_supervisor) {
        // Part of the kernel. It could not be ended anyway: it never
        // returns to user mode, where a killed task exits
        irq_restore(sr);
        return -EPERM;
    }
    task->kill_requested = true;
    // Wake it if it could wait for ever. A task waiting for a mutex is not
    // woken: that wait is short, and it is in the middle of kernel work
    if (task->state == TASK_SLEEPING) {
        make_ready(task);
    } else if ((task->state == TASK_BLOCKED) && task->interruptible) {
        wait_queue_remove(task->waiting_in, task);
        make_ready(task);
    }
    irq_restore(sr);
    return 0;
}

/*
 * Create a task with stacks from the heap, not running yet (see
 * schedule_task). Returns NULL if there is no free slot or no memory.
 * Not with interrupts disabled.
 */
static Task *schedule_allocated_task(const char *name, TaskEntry entry, uint16_t initial_sr) {
    uint32_t *stack = allocate_kernel(TASK_STACK_SIZE);
    uint32_t *user_stack = allocate_kernel(USER_STACK_SIZE);
    Task *task = NULL;
    if ((stack != NULL) && (user_stack != NULL)) {
        task = schedule_task(name, entry, initial_sr, stack, TASK_STACK_SIZE, user_stack, USER_STACK_SIZE);
    }
    if (task == NULL) {
        free_kernel(stack);         // Does nothing for NULL
        free_kernel(user_stack);
    }
    return task;
}

/* Make a newly created task run, if there is one */
static Task *start_new_task(Task *task) {
    if (task != NULL) {
        uint16_t sr = irq_save();
        make_ready(task);
        irq_restore(sr);
    }
    return task;
}

Task *schedule_stask(const char *name, TaskEntry entry) {
    return start_new_task(schedule_allocated_task(name, entry, STASK_INITIAL_SR));
}

Task *schedule_utask(const char *name, TaskEntry entry) {
    return start_new_task(schedule_allocated_task(name, entry, UTASK_INITIAL_SR));
}

Task *task_create_stopped(const char *name) {
    return schedule_allocated_task(name, NULL, UTASK_INITIAL_SR);   // task_start gives it its entry
}

void task_start(Task *task, void *entry, uint32_t d0, uint32_t a0) {
    uint16_t sr = irq_save();   // The scheduler must not see a half started task
    // The context schedule_task made: d0-d7/a0-a6, then SR and PC, as rte takes them
    uint32_t *registers = (uint32_t *)task->ssp;
    registers[0] = d0;
    registers[8] = a0;
    *(uint32_t *)((uint8_t *)task->ssp + (SAVED_REGS * 4) + 2) = (uint32_t)entry;
    make_ready(task);
    irq_restore(sr);
}

void task_discard(Task *task) {
    file_descriptors_close_all(task);   // Before irq_save: closing may take a mutex
    allocator_free_all(task->id);
    reap(task, irq_save());     // Never ran: nobody waits for it
}

int task_spawn(REG("d1") TaskEntry entry, REG("a1") const char *name) {
    Task *task = schedule_utask(name, entry);
    if (task == NULL) {
        return -EAGAIN;         // No free slot, or no memory for the stacks
    }
    return task->id;
}

void task_set_priority(Task *task, uint8_t priority) {
    uint16_t sr = irq_save();   /* The scheduler must not see a half updated task */
    bool inherited = task->priority > task->base_priority;
    task->base_priority = priority;
    if (!inherited || priority > task->priority) {
        task->priority = priority;  /* An inherited higher priority stays until mutex_unlock */
    }
    if (task->state == TASK_READY) {
        make_ready(task);       /* Switch to it if it is now more important */
    }
    irq_restore(sr);
}


int task_list(REG("d1") int capacity, REG("a1") TaskInfo *buf) {
    int count = 0;
    // One consistent snapshot: no task changes during the copy. Looking
    // through the stacks for STACK_FILL keeps the interrupts off for a
    // few milliseconds: fine for ps, not for something called often
    uint16_t sr = irq_save();
    for (Task *t = tasks; t < &tasks[MAX_TASKS]; t++) {
        if (t->state == TASK_FREE) {
            continue;
        }
        if (count < capacity) {
            TaskInfo *info = &buf[count];
            info->id = t->id;
            info->state = t->state;
            info->priority = t->priority;
            kstrlcpy(info->name, t->name, TASK_INFO_NAME_LEN);
            info->stack_used = stack_used(t->stack_base, t->stack_size);
            info->stack_size = t->stack_size;
            info->user_stack_used = stack_used(t->user_stack_base, t->user_stack_size);
            info->user_stack_size = t->user_stack_size;
        }
        count++;
    }
    irq_restore(sr);
    return count;
}
