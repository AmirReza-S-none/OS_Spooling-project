#ifndef REGISTRY_H
#define REGISTRY_H

#include <stddef.h>
#include <pthread.h>
#include "job.h"

typedef struct {
    job *jobs;
    size_t count;
    size_t capacity;
    int next_id;

    pthread_mutex_t lock;
} registry;

/* Initialize and destroy registry */
int registry_init(registry *r);
void registry_destroy(registry *r);

/* Add, update, and remove jobs */
int registry_add(registry *r, job *j);
int registry_update(registry *r, const job *j);
int registry_remove(registry *r, int id);

/* Retrieve jobs */
int registry_get(registry *r, int id, job *out);
size_t registry_list(registry *r, job *out, size_t max_items);

#endif
