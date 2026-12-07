#ifndef QUEUE_H
#define QUEUE_H

#include <pthread.h>
#include "job.h"

#define QUEUE_CAPACITY 64

typedef struct {
    job jobs[QUEUE_CAPACITY];
    int count;
    int head;
    int tail;

    int closed;
    pthread_mutex_t lock;
    pthread_cond_t not_empty;
} queue;

void queue_init(queue *q);
void queue_destroy(queue *q);
int queue_push(queue *q, job j);
int queue_pop(queue *q, job *out);
void queue_close(queue *q);

#endif
