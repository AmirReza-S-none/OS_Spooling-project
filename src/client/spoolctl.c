#include "protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>


/* Print command usage */
static void print_usage(const char *program) {
    fprintf(stderr,
        "Usage:\n"
        "  %s submit <duration_ms>\n"
        "  %s status <job_id>\n"
        "  %s list [limit]\n",
        program, program, program
    );
}


/* Parse a positive integer */
static int parse_positive_int(const char *text, int32_t *out) {
    char *end;
    errno = 0;

    long value = strtol(text, &end, 10);

    if (errno == ERANGE ||
        end == text ||
        *end != '\0' ||
        value <= 0 ||
        value > INT32_MAX) {
        return -1;
    }

    *out = (int32_t)value;
    return 0;
}


/* Parse list limit */
static int parse_limit(const char *text, uint32_t *out) {
    char *end;
    errno = 0;

    if (text[0] == '-')
        return -1;

    unsigned long value = strtoul(text, &end, 10);

    if (errno == ERANGE ||
        end == text ||
        *end != '\0' ||
        value > UINT32_MAX) {
        return -1;
    }

    *out = (uint32_t)value;
    return 0;
}


/* Connect to the daemon */
static int connect_to_server(void) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (fd == -1)
        return -1;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));

    addr.sun_family = AF_UNIX;

    int path_len = snprintf(
        addr.sun_path,
        sizeof(addr.sun_path),
        "%s",
        SPOOL_SOCKET_PATH
    );

    if (path_len < 0 ||
        (size_t)path_len >= sizeof(addr.sun_path)) {
        close(fd);
        errno = ENAMETOOLONG;
        return -1;
    }

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        close(fd);
        return -1;
    }

    return fd;
}


/* Send one request and receive its response */
static int communicate(
    const spool_request *req,
    spool_response *res
) {
    int fd = connect_to_server();

    if (fd == -1) {
        perror("Could not connect to daemon");
        return -1;
    }

    if (protocol_send_request(fd, req) == -1) {
        perror("Failed to send request");
        close(fd);
        return -1;
    }

    if (protocol_recv_response(fd, res) == -1) {
        perror("Failed to receive response");
        close(fd);
        return -1;
    }

    close(fd);

    if (res->magic != SPOOL_MAGIC ||
        res->version != SPOOL_PROTOCOL_VERSION ||
        res->command != req->command ||
        res->count > SPOOL_MAX_LIST_ITEMS) {
        fprintf(stderr, "Invalid response received from daemon\n");
        return -1;
    }

    return 0;
}


/* Convert job state to readable text */
static const char *state_name(job_s state) {
    switch (state) {
        case J_QUEUED:
            return "QUEUED";

        case J_RUNING:
            return "RUNNING";

        case J_DONE:
            return "DONE";

        case J_FAILED:
            return "FAILED";

        default:
            return "UNKNOWN";
    }
}


/* Print one job */
static void print_job(const job *j) {
    printf("Job ID:       %d\n", j->id);
    printf("State:        %s\n", state_name(j->state));
    printf("Duration:     %d ms\n", j->duration_ms);
    printf("Submit time:  %d\n", j->t_submit);
    printf("Start time:   %d\n", j->t_start);
    printf("End time:     %d\n", j->t_end);
    printf("-----------------------------\n");
}


/* Print server error */
static int print_server_error(const spool_response *res) {
    if (res->code == RESP_OK)
        return 0;

    fprintf(stderr, "Server error (%u): %s\n",
            res->code, res->message);

    return -1;
}


/* Handle SUBMIT command */
static int command_submit(int argc, char **argv) {
    if (argc != 3)
        return -1;

    int32_t duration;

    if (parse_positive_int(argv[2], &duration) == -1) {
        fprintf(stderr, "Invalid duration. Use a positive integer.\n");
        return -1;
    }

    spool_request req = {0};

    req.magic = SPOOL_MAGIC;
    req.version = SPOOL_PROTOCOL_VERSION;
    req.command = CMD_SUBMIT;
    req.duration_ms = duration;

    spool_response res;

    if (communicate(&req, &res) == -1)
        return -1;

    if (print_server_error(&res) == -1)
        return -1;

    if (res.count != 1) {
        fprintf(stderr, "Invalid SUBMIT response\n");
        return -1;
    }

    printf("Job submitted successfully.\n");
    print_job(&res.jobs[0]);

    return 0;
}


/* Handle STATUS command */
static int command_status(int argc, char **argv) {
    if (argc != 3)
        return -1;

    int32_t job_id;

    if (parse_positive_int(argv[2], &job_id) == -1) {
        fprintf(stderr, "Invalid job ID.\n");
        return -1;
    }

    spool_request req = {0};

    req.magic = SPOOL_MAGIC;
    req.version = SPOOL_PROTOCOL_VERSION;
    req.command = CMD_STATUS;
    req.job_id = job_id;

    spool_response res;

    if (communicate(&req, &res) == -1)
        return -1;

    if (print_server_error(&res) == -1)
        return -1;

    if (res.count != 1) {
        fprintf(stderr, "Invalid STATUS response\n");
        return -1;
    }

    print_job(&res.jobs[0]);

    return 0;
}


/* Handle LIST command */
static int command_list(int argc, char **argv) {
    if (argc > 3)
        return -1;

    uint32_t limit = 0;

    if (argc == 3) {
        if (parse_limit(argv[2], &limit) == -1) {
            fprintf(stderr, "Invalid list limit.\n");
            return -1;
        }
    }

    spool_request req = {0};

    req.magic = SPOOL_MAGIC;
    req.version = SPOOL_PROTOCOL_VERSION;
    req.command = CMD_LIST;
    req.limit = limit;

    spool_response res;

    if (communicate(&req, &res) == -1)
        return -1;

    if (print_server_error(&res) == -1)
        return -1;

    printf("Jobs found: %u\n", res.count);
    printf("=============================\n");

    for (uint32_t i = 0; i < res.count; i++) {
        print_job(&res.jobs[i]);
    }

    return 0;
}


/* Main entry point */
int main(int argc, char **argv) {
    if (argc < 2) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    int result;

    if (strcmp(argv[1], "submit") == 0) {
        result = command_submit(argc, argv);
    }
    else if (strcmp(argv[1], "status") == 0) {
        result = command_status(argc, argv);
    }
    else if (strcmp(argv[1], "list") == 0) {
        result = command_list(argc, argv);
    }
    else {
        fprintf(stderr, "Unknown command: %s\n", argv[1]);
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    if (result == -1) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
