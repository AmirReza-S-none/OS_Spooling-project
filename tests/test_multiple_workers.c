#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>
#include "queue.h"

#define NUM_JOBS    200
#define NUM_WORKERS 4

static queue q;
static int executed[NUM_JOBS];
static pthread_mutex_t exec_lock = PTHREAD_MUTEX_INITIALIZER;

static void *worker(void *arg) {
    (void)arg;
    job j;
    while (queue_pop(&q, &j) == 0) {
        usleep(j.duration_ms * 1000);
        pthread_mutex_lock(&exec_lock);
        executed[j.id]++;
        pthread_mutex_unlock(&exec_lock);
    }
    return NULL;
}

int main(void) {
    pthread_t workers[NUM_WORKERS];
    queue_init(&q);

    for (int i = 0; i < NUM_WORKERS; i++)
        pthread_create(&workers[i], NULL, worker, NULL);

    for (int i = 0; i < NUM_JOBS; i++) {
        job j = { .id = i, .state = J_QUEUED, .duration_ms = 5 };
        while (queue_push(&q, j) != 0)   // صف پر است: کمی صبر و دوباره
            usleep(1000);
    }

    queue_close(&q);
    for (int i = 0; i < NUM_WORKERS; i++)
        pthread_join(workers[i], NULL);

    for (int i = 0; i < NUM_JOBS; i++)
        assert(executed[i] == 1);

    queue_destroy(&q);
    printf("all %d jobs executed exactly once\n", NUM_JOBS);
    return 0;
}