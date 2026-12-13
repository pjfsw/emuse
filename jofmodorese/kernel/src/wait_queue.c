#include "wait_queue.h"

void wait_queue_add(WaitQueue *queue, Task *task) {
    task->next = NULL;
    if (queue->head == NULL) {
        queue->head = task;
        queue->tail = task;
        return;
    }
    queue->tail->next = task;
    queue->tail = task;
}

Task *wait_queue_take(WaitQueue *queue) {
    if (queue->head == NULL) {
        return NULL; 
    }
    Task *task = queue->head;
    queue->head = queue->head->next;
    task->next = NULL;
    return task;
}

void wait_queue_remove(WaitQueue *queue, Task *task) {
    Task *previous = NULL;
    for (Task *t = queue->head; t != NULL; t = t->next) {
        if (t == task) {
            if (previous == NULL) {
                queue->head = t->next;
            } else {
                previous->next = t->next;
            }
            if (queue->tail == t) {
                queue->tail = previous;
            }
            t->next = NULL;
            return;
        }
        previous = t;
    }
}
