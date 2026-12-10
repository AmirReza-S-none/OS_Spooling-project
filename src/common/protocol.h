#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>
#include "job.h"

/* Protocol settings */
#define SPOOL_MAGIC 0x53504F4F
#define SPOOL_PROTOCOL_VERSION 1
#define SPOOL_SOCKET_PATH "/tmp/spooling-service.sock"
#define SPOOL_MAX_LIST_ITEMS 64
#define SPOOL_MESSAGE_SIZE 128

/* Client commands */
typedef enum {
    CMD_SUBMIT = 1,
    CMD_STATUS = 2,
    CMD_LIST = 3
} spool_command;

/* Server response codes */
typedef enum {
    RESP_OK = 0,
    RESP_BAD_REQUEST = 1,
    RESP_NOT_FOUND = 2,
    RESP_QUEUE_FULL = 3,
    RESP_INTERNAL_ERROR = 4
} spool_response_code;

/* Request sent from client to daemon */
typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t command;

    int32_t job_id;
    int32_t duration_ms;

    uint32_t limit;
} spool_request;

/* Job information sent from daemon to client */
 /*typedef struct {
    int32_t id;
    uint32_t state;

    int32_t duration_ms;

    int64_t t_submit;
    int64_t t_start;
    int64_t t_start;
    int64_t t_end;
} spool_job_info; */

/* Response sent from daemon to client */
typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t code;

    uint16_t command;
    uint16_t reserved;

    int32_t job_id;
    uint32_t count;

    char message[SPOOL_MESSAGE_SIZE];

    job jobs[SPOOL_MAX_LIST_ITEMS];
} spool_response;

/* Socket communication functions */
int protocol_send_request(int fd, const spool_request *req);
int protocol_recv_request(int fd, spool_request *req);

int protocol_send_response(int fd, const spool_response *res);
int protocol_recv_response(int fd, spool_response *res);

#endif
