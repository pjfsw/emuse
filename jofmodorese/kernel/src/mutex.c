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
    current->mutexes_held++;
    irq_restore(sr);
}

/*
 * Back to the own priority when the last held mutex is released. With
 * nested mutexes a task can stay boosted a little longer than needed:
 * until it releases the outer mutex, even if nobody waits for that one.
 * Never too short, so no priority inversion. FreeRTOS does the same.
 */
void mutex_unlock(Mutex *mutex) {
    uint16_t sr = irq_save();
    bool inherited = false;
    mutex->owner = NULL;
    current->mutexes_held--;
    if (current->mutexes_held == 0) {
        inherited = current->priority > current->base_priority;
        current->priority = current->base_priority;
    }
    if (mutex->queue.head != NULL) {
        wake_up_next(&mutex->queue);
    }
    if (inherited || need_reschedule) {
        task_yield();           /* A more important task is ready: let it run now */
    }
    irq_restore(sr);
}
