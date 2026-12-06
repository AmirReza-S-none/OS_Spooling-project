#include "queue.h"

void queue_init(queue *q) {
    q->head = 0;
    q->tail = 0;
    q->count = 0;
}

int queue_push(queue *q, job job) {
    if (q->count == QUEUE_CAPACITY)
        return -1;
    q->jobs[q->tail] = job;
    q->tail = (q->tail + 1) % QUEUE_CAPACITY;
    q->count++;
    return 0;
}

int queue_pop(queue *q, job *out) {
    if (q->count == 0)
        return -1;
    *out = q->jobs[q->head];
    q->head = (q->head + 1) % QUEUE_CAPACITY;
    q->count--;
    return 0;
}