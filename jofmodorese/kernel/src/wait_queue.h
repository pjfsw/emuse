#ifndef _WAITQUEUE_H
#define _WAITQUEUE_H

#include "task.h"

typedef struct WaitQueue {
    Task *head;
    Task *tail;
} WaitQueue;

void wait_queue_add(WaitQueue *queue, Task *task);

Task *wait_queue_take(WaitQueue *queue);

// Take task out of queue, wherever it is in it
void wait_queue_remove(WaitQueue *queue, Task *task);

#endif