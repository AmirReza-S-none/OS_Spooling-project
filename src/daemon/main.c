#include "server.h"
#include "worker.h"

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <string.h>

/* Number of background workers */
#define WORKER_COUNT 4


/* Update a job in the registry whenever its state changes */
static void update_job_in_registry(const job *j, void *context) {
    registry *r = (registry *)context;

    if (registry_update(r, j) == -1) {
        perror("Failed to update job in registry");
    }
}


int main(void) {
    queue q;
    registry r;

    pthread_t workers[WORKER_COUNT];

    /* Initialize the queue */
    queue_init(&q);

    /* Initialize the job registry */
    if (registry_init(&r) == -1) {
        perror("Failed to initialize registry");
        queue_destroy(&q);
        return EXIT_FAILURE;
    }

    /* Worker arguments must start with zeroed fields */
    worker_arg worker_args[WORKER_COUNT] = {0};

    int created_workers = 0;

    /* Start worker threads */
    for (int i = 0; i < WORKER_COUNT; i++) {
        worker_args[i].q = &q;
        worker_args[i].on_update = update_job_in_registry;
        worker_args[i].update_context = &r;

        int rc = pthread_create(
            &workers[i],
            NULL,
            worker_main,
            &worker_args[i]
        );

        if (rc != 0) {
            fprintf(stderr, "Failed to create worker %d: %s\n",
                    i, strerror(rc));
            break;
        }

        created_workers++;
    }

    /* Do not start the server if worker initialization failed */
    if (created_workers != WORKER_COUNT) {
        queue_close(&q);

        for (int i = 0; i < created_workers; i++)
            pthread_join(workers[i], NULL);

        registry_destroy(&r);
        queue_destroy(&q);

        return EXIT_FAILURE;
    }

    printf("Started %d worker threads\n", WORKER_COUNT);

    /* Start accepting client requests */
    int result = server_run(&q, &r);

    if (result == -1)
        perror("Server stopped because of an error");

    /* Stop workers after the server stops */
    queue_close(&q);

    for (int i = 0; i < WORKER_COUNT; i++)
        pthread_join(workers[i], NULL);

    /* Release resources after all workers have stopped */
    registry_destroy(&r);
    queue_destroy(&q);

    return result == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
