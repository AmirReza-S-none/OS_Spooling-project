#ifndef QUEUE_H
#define QUEUE_H

#include "job.h"

#define QUEUE_CAPACITY 64

typedef struct {
    job jobs[QUEUE_CAPACITY];
    int count;
    int head;
    int tail;
} queue;

void queue_init(queue *q);
int queue_push(queue *q, job job);
int queue_pop(queue *q, job *out);

#endif
