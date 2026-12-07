#ifndef WORKER_H
#define WORKER_H

#include "queue.h"

typedef void (*job_done_fn)(const job *j);

typedef struct {
    queue *q;
    job_done_fn on_done;
} worker_arg;

void *worker_main(void *arg);

#endif