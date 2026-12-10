#ifndef SERVER_H
#define SERVER_H

#include "queue.h"
#include "registry.h"

/* Start the Unix Domain Socket server */
int server_run(queue *q, registry *r);

#endif
