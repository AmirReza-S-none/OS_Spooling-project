#ifndef JOB_H
#define JOB_H

#include <stdint.h>

typedef enum {
    J_QUEUED,
    J_RUNINIG,
    J_CONE,
    J_FAILED
} job_s;

typedef struct {
    int id;
    job_s state;
    int duration_ms;
    int t_submit;
    int t_start;
    int t_end;
} job;

#endif

