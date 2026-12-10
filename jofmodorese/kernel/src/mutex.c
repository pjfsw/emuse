#include "mutex.h"
#include "scheduler.h"
#include "irq.h"

void mutex_lock(Mutex *mutex) {
    uint16_t sr = irq_save();   /* No unlock between the check and wait_on */
    while (mutex->owner != NULL) {
        wait_on(&mutex->queue);
    }
    mutex->owner = current;
    irq_restore(sr);
}

void mutex_unlock(Mutex *mutex) {
    uint16_t sr = irq_save();
    mutex->owner = NULL;
    if (mutex->queue.head != NULL) {
        wake_up_next(&mutex->queue);
    }
    irq_restore(sr);
}
