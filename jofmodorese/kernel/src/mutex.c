#include "mutex.h"
#include "scheduler.h"
#include "irq.h"

/*
 * Priority inheritance: while a more important task waits, the owner
 * runs with the waiter's priority. Otherwise a task of medium priority
 * that keeps the CPU busy would stop a low priority owner from ever
 * releasing the mutex, and the important task would wait for it too.
 */
void mutex_lock(Mutex *mutex) {
    uint16_t sr = irq_save();   /* No unlock between the check and wait_on */
    while (mutex->owner != NULL) {
        if (mutex->owner->priority < current->priority) {
            mutex->owner->priority = current->priority;
        }
        wait_on(&mutex->queue);
    }
    mutex->owner = current;
    irq_restore(sr);
}

/*
 * Back to the own priority. This assumes a task holds one mutex at a
 * time: with nested mutexes the highest priority still inherited from
 * the others would have to be kept.
 */
void mutex_unlock(Mutex *mutex) {
    uint16_t sr = irq_save();
    bool inherited = current->priority > current->base_priority;
    mutex->owner = NULL;
    current->priority = current->base_priority;
    if (mutex->queue.head != NULL) {
        wake_up_next(&mutex->queue);
    }
    if (inherited || need_reschedule) {
        task_yield();           /* A more important task is ready: let it run now */
    }
    irq_restore(sr);
}
