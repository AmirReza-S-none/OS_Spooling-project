#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>
#include "queue.h"
#include "worker.h"
#include "timeutil.h"

#define NUM_JOBS    40
#define NUM_WORKERS 4
#define DURATION_MS 20

static job finished[NUM_JOBS];
static int done_count = 0;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static void on_done(const job *j) {
    pthread_mutex_lock(&lock);
    finished[done_count++] = *j;
    pthread_mutex_unlock(&lock);
}

int main(void) {
    queue q;
    pthread_t tids[NUM_WORKERS];
    worker_arg wa = { .q = &q, .on_done = on_done };

    queue_init(&q);
    for (int i = 0; i < NUM_WORKERS; i++)
        pthread_create(&tids[i], NULL, worker_main, &wa);

    for (int i = 0; i < NUM_JOBS; i++) {
        job j = { .id = i, .state = J_QUEUED,
                  .duration_ms = DURATION_MS, .t_submit = now_ms() };
        while (queue_push(&q, j) != 0)
            usleep(1000);
    }

    queue_close(&q);
    for (int i = 0; i < NUM_WORKERS; i++)
        pthread_join(tids[i], NULL);

    assert(done_count == NUM_JOBS);

    int64_t total_wait = 0;
    for (int i = 0; i < NUM_JOBS; i++) {
        job *j = &finished[i];
        assert(j->state == J_DONE);
        assert(j->t_submit <= j->t_start);
        assert(j->t_start  <= j->t_end);
        assert(j->t_end - j->t_start >= DURATION_MS);
        total_wait += j->t_start - j->t_submit;
    }

    printf("worker test passed, average wait: %lld ms\n",
           (long long)(total_wait / NUM_JOBS));

    queue_destroy(&q);
    return 0;
}