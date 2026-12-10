#ifndef _MUTEX_H
#define _MUTEX_H

#include "task.h"
#include "wait_queue.h"

/*
 * A sleeping lock: one task at a time holds it, the others wait in the
 * queue without using the CPU. All zero is an unlocked mutex. Only from
 * task context, never from an interrupt.
 */
typedef struct {
    Task *owner;                /* NULL when unlocked */
    WaitQueue queue;            /* Tasks waiting for the mutex */
} Mutex;

void mutex_lock(Mutex *mutex);
void mutex_unlock(Mutex *mutex);

#endif
