#ifndef WORKER_H
#define WORKER_H

#include "queue.h"

typedef void (*job_done_fn)(const job *j);

typedef void (*job_update_fn)(const job *j, void *context);

typedef struct {
    queue *q;
    job_done_fn on_done;

    job_update_fn on_update;
    void *update_context;
} worker_arg;

void *worker_main(void *arg);

#endif
