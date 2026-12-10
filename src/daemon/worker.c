#include <time.h>
#include "worker.h"
#include "timeutil.h"

void *worker_main(void *arg) {
    worker_arg *wa = (worker_arg *)arg;
    job j;

    while (queue_pop(wa->q, &j) == 0) {
        j.state = J_RUNING;
        j.t_start = now_ms();

        /* Notify that the job has started */
        if (wa->on_update)
            wa->on_update(&j, wa->update_context);

        struct timespec ts = {
            .tv_sec  = j.duration_ms / 1000,
            .tv_nsec = (j.duration_ms % 1000) * 1000000L
        };

        nanosleep(&ts, NULL);

        j.t_end = now_ms();
        j.state = J_DONE;

        /* Notify that the job has finished */
        if (wa->on_update)
            wa->on_update(&j, wa->update_context);

        /* Preserve the original completion callback */
        if (wa->on_done)
            wa->on_done(&j);
    }

    return NULL;
}
