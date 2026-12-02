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



