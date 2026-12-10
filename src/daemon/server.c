#include "server.h"
#include "protocol.h"
#include "timeutil.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <unistd.h>
#include <pthread.h>

/* Information passed to each client thread */
typedef struct {
    int client_fd;
    queue *q;
    registry *r;
} client_context;


/* Check whether an old socket file is safe to remove */
static int prepare_socket_path(void) {
    struct stat st;

    if (lstat(SPOOL_SOCKET_PATH, &st) == -1) {
        if (errno == ENOENT)
            return 0;

        return -1;
    }

    /* Never remove a regular file or another type of file */
    if (!S_ISSOCK(st.st_mode)) {
        errno = EEXIST;
        return -1;
    }

    /* Check whether another server is already using this socket */
    int probe_fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (probe_fd == -1)
        return -1;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));

    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path),
             "%s", SPOOL_SOCKET_PATH);

    if (connect(probe_fd, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
        close(probe_fd);
        errno = EADDRINUSE;
        return -1;
    }

    int connect_error = errno;
    close(probe_fd);

    /* Only remove a socket that appears to be stale */
    if (connect_error != ECONNREFUSED && connect_error != ENOENT) {
        errno = connect_error;
        return -1;
    }

    if (unlink(SPOOL_SOCKET_PATH) == -1 && errno != ENOENT)
        return -1;

    return 0;
}


/* Create and prepare the listening socket */
static int create_server_socket(void) {
    if (strlen(SPOOL_SOCKET_PATH) >= sizeof(((struct sockaddr_un *)0)->sun_path)) {
        errno = ENAMETOOLONG;
        return -1;
    }

    if (prepare_socket_path() == -1)
        return -1;

    int server_fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (server_fd == -1)
        return -1;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));

    addr.sun_family = AF_UNIX;
    strcpy(addr.sun_path, SPOOL_SOCKET_PATH);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        close(server_fd);
        return -1;
    }

    /* Allow only the current user to access the socket */
    if (chmod(SPOOL_SOCKET_PATH, 0600) == -1) {
        close(server_fd);
        unlink(SPOOL_SOCKET_PATH);
        return -1;
    }

    if (listen(server_fd, 16) == -1) {
        close(server_fd);
        unlink(SPOOL_SOCKET_PATH);
        return -1;
    }

    return server_fd;
}


/* Initialize a response before processing a request */
static void response_init(spool_response *res, uint16_t command) {
    memset(res, 0, sizeof(*res));

    res->magic = SPOOL_MAGIC;
    res->version = SPOOL_PROTOCOL_VERSION;
    res->command = command;
}


/* Handle SUBMIT command */
static void handle_submit(
    queue *q,
    registry *r,
    const spool_request *req,
    spool_response *res
) {
    if (req->duration_ms <= 0) {
        res->code = RESP_BAD_REQUEST;
        snprintf(res->message, sizeof(res->message),
                 "Duration must be positive");
        return;
    }

    job new_job = {
        .id = 0,
        .state = J_QUEUED,
        .duration_ms = req->duration_ms,
        .t_submit = (int)now_ms(),
        .t_start = 0,
        .t_end = 0
    };

    /* Register the job and assign its ID */
    if (registry_add(r, &new_job) == -1) {
        res->code = RESP_INTERNAL_ERROR;
        snprintf(res->message, sizeof(res->message),
                 "Could not register job");
        return;
    }

    /* Add the registered job to the execution queue */
    if (queue_push(q, new_job) == -1) {
        /* Roll back the registry entry if queue insertion fails */
        registry_remove(r, new_job.id);

        res->code = RESP_QUEUE_FULL;
        snprintf(res->message, sizeof(res->message),
                 "Queue is full or closed");
        return;
    }

    res->code = RESP_OK;
    res->count = 1;

    /* Read the latest job state from the registry */
    if (registry_get(r, new_job.id, &res->jobs[0]) == -1)
        res->jobs[0] = new_job;

    snprintf(res->message, sizeof(res->message),
             "Job submitted successfully");
}


/* Handle STATUS command */
static void handle_status(
    registry *r,
    const spool_request *req,
    spool_response *res
) {
    if (req->job_id <= 0) {
        res->code = RESP_BAD_REQUEST;
        snprintf(res->message, sizeof(res->message),
                 "Invalid job ID");
        return;
    }

    if (registry_get(r, req->job_id, &res->jobs[0]) == -1) {
        res->code = RESP_NOT_FOUND;
        snprintf(res->message, sizeof(res->message),
                 "Job not found");
        return;
    }

    res->code = RESP_OK;
    res->count = 1;

    snprintf(res->message, sizeof(res->message),
             "Job found");
}


/* Handle LIST command */
static void handle_list(
    registry *r,
    const spool_request *req,
    spool_response *res
) {
    size_t limit = req->limit;

    /* Zero means use the maximum supported response size */
    if (limit == 0 || limit > SPOOL_MAX_LIST_ITEMS)
        limit = SPOOL_MAX_LIST_ITEMS;

    size_t count = registry_list(r, res->jobs, limit);

    res->code = RESP_OK;
    res->count = (uint32_t)count;

    snprintf(res->message, sizeof(res->message),
             "Job list retrieved successfully");
}


/* Process one request from a client */
static void handle_request(
    int client_fd,
    queue *q,
    registry *r
) {
    spool_request req;

    if (protocol_recv_request(client_fd, &req) == -1)
        return;

    spool_response res;
    response_init(&res, req.command);

    if (req.magic != SPOOL_MAGIC ||
        req.version != SPOOL_PROTOCOL_VERSION) {

        res.code = RESP_BAD_REQUEST;
        snprintf(res.message, sizeof(res.message),
                 "Invalid protocol magic or version");
    } else {
        switch (req.command) {
            case CMD_SUBMIT:
                handle_submit(q, r, &req, &res);
                break;

            case CMD_STATUS:
                handle_status(r, &req, &res);
                break;

            case CMD_LIST:
                handle_list(r, &req, &res);
                break;

            default:
                res.code = RESP_BAD_REQUEST;
                snprintf(res.message, sizeof(res.message),
                         "Unknown command");
                break;
        }
    }

    protocol_send_response(client_fd, &res);
}


/* Thread function: handle one connected client */
static void *client_thread(void *arg) {
    client_context *ctx = arg;

    int client_fd = ctx->client_fd;
    queue *q = ctx->q;
    registry *r = ctx->r;

    free(ctx);

    handle_request(client_fd, q, r);

    close(client_fd);

    return NULL;
}


/* Start the server and accept multiple clients */
int server_run(queue *q, registry *r) {
    if (q == NULL || r == NULL) {
        errno = EINVAL;
        return -1;
    }

    int server_fd = create_server_socket();

    if (server_fd == -1)
        return -1;

    printf("Spooling server listening on %s\n", SPOOL_SOCKET_PATH);

    while (1) {
        int client_fd = accept(server_fd, NULL, NULL);

        if (client_fd == -1) {
            if (errno == EINTR)
                continue;

            close(server_fd);
            unlink(SPOOL_SOCKET_PATH);
            return -1;
        }

        client_context *ctx = malloc(sizeof(*ctx));

        if (ctx == NULL) {
            close(client_fd);
            continue;
        }

        ctx->client_fd = client_fd;
        ctx->q = q;
        ctx->r = r;

                pthread_attr_t attr;
        int rc = pthread_attr_init(&attr);

        if (rc != 0) {
            free(ctx);
            close(client_fd);
            continue;
        }

        rc = pthread_attr_setdetachstate(
            &attr,
            PTHREAD_CREATE_DETACHED
        );

        pthread_t thread;

        if (rc == 0)
            rc = pthread_create(&thread, &attr, client_thread, ctx);

        pthread_attr_destroy(&attr);

        if (rc != 0) {
            free(ctx);
            close(client_fd);
            continue;
        }
    }

    return 0;
}
