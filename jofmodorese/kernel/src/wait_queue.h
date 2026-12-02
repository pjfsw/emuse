#ifndef _WAITQUEUE_H
#define _WAITQUEUE_H

#include "task.h"

typedef struct {
    Task *head;
    Task *tail;
} WaitQueue;

void wait_queue_add(WaitQueue *queue, Task *task);

Task *wait_queue_take(WaitQueue *queue);

#endif