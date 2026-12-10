#include "registry.h"

#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>

/* Find a job index by its ID.
   Must be called while holding the registry mutex. */
static size_t find_job_index(const registry *r, int id) {
    for (size_t i = 0; i < r->count; i++) {
        if (r->jobs[i].id == id)
            return i;
    }

    return r->count;
}

/* Initialize registry */
int registry_init(registry *r) {
    if (r == NULL) {
        errno = EINVAL;
        return -1;
    }

    r->jobs = NULL;
    r->count = 0;
    r->capacity = 0;
    r->next_id = 1;

    int rc = pthread_mutex_init(&r->lock, NULL);

    if (rc != 0) {
        errno = rc;
        return -1;
    }
    return 0;
}

/* Destroy registry */
void registry_destroy(registry *r) {
    if (r == NULL)
        return;

    pthread_mutex_destroy(&r->lock);
    free(r->jobs);
    r->jobs = NULL;
    r->count = 0;
    r->capacity = 0;
}

/* Add a new job */
int registry_add(registry *r, job *j) {
    if (r == NULL || j == NULL) {
        errno = EINVAL;
        return -1;
    }

    pthread_mutex_lock(&r->lock);
    /* Check whether job IDs are exhausted */
    if (r->next_id <= 0) {
        pthread_mutex_unlock(&r->lock);
        errno = EOVERFLOW;
        return -1;
    }

    /* Grow the dynamic array if it is full */
    if (r->count == r->capacity) {
        size_t new_capacity =
            (r->capacity == 0) ? 16 : r->capacity * 2;
        if (new_capacity < r->capacity ||
            new_capacity > SIZE_MAX / sizeof(job)) {
            pthread_mutex_unlock(&r->lock);
            errno = ENOMEM;
            return -1;
        }
        job *new_jobs = realloc(
            r->jobs,
            new_capacity * sizeof(job)
        );
        if (new_jobs == NULL) {
            pthread_mutex_unlock(&r->lock);
            return -1;
        }
        r->jobs = new_jobs;
        r->capacity = new_capacity;
    }
    /* Assign a unique ID */
    j->id = r->next_id;

    if (r->next_id == INT_MAX)
        r->next_id = 0;
    else
        r->next_id++;
    /* Copy the job into the registry */
    r->jobs[r->count] = *j;
    r->count++;

    pthread_mutex_unlock(&r->lock);
    return 0;
}

/* Update an existing job */
int registry_update(registry *r, const job *j) {
    if (r == NULL || j == NULL) {
        errno = EINVAL;
        return -1;
    }

    pthread_mutex_lock(&r->lock);

    size_t index = find_job_index(r, j->id);

    if (index == r->count) {
        pthread_mutex_unlock(&r->lock);
        errno = ENOENT;
        return -1;
    }

    r->jobs[index] = *j;
    pthread_mutex_unlock(&r->lock);
    return 0;
}

/* Remove a job by ID */
int registry_remove(registry *r, int id) {
    if (r == NULL) {
        errno = EINVAL;
        return -1;
    }

    pthread_mutex_lock(&r->lock);
    size_t index = find_job_index(r, id);

    if (index == r->count) {
        pthread_mutex_unlock(&r->lock);
        errno = ENOENT;
        return -1;
    }

    /* Shift remaining jobs to fill the gap */
    if (index < r->count - 1) {
        memmove(
            &r->jobs[index],
            &r->jobs[index + 1],
            (r->count - index - 1) * sizeof(job)
        );
    }

    r->count--;
    pthread_mutex_unlock(&r->lock);
    return 0;
}

/* Get a job by ID */
int registry_get(registry *r, int id, job *out) {
    if (r == NULL || out == NULL) {
        errno = EINVAL;
        return -1;
    }

    pthread_mutex_lock(&r->lock);
    size_t index = find_job_index(r, id);

    if (index == r->count) {
        pthread_mutex_unlock(&r->lock);
        errno = ENOENT;
        return -1;
    }

    *out = r->jobs[index];
    pthread_mutex_unlock(&r->lock);
    return 0;
}

/* Copy jobs into the output array */
size_t registry_list(registry *r, job *out, size_t max_items) {
    if (r == NULL || (out == NULL && max_items > 0)) {
        errno = EINVAL;
        return 0;
    }

    pthread_mutex_lock(&r->lock);

    size_t result_count = r->count;

    if (result_count > max_items)
        result_count = max_items;

    if (result_count > 0) {
        memcpy(
            out,
            r->jobs,
            result_count * sizeof(job)
        );
    }

    pthread_mutex_unlock(&r->lock);
    return result_count;
}
