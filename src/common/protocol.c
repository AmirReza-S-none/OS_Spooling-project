#include "protocol.h"

#include <sys/socket.h>
#include <errno.h>
#include <stddef.h>

/*
 * Send exactly len bytes through the socket.
 */
static int send_all(int fd, const void *buffer, size_t len) {
    const char *ptr = buffer;
    size_t total_sent = 0;

    while (total_sent < len) {
        ssize_t sent = send(
            fd,
            ptr + total_sent,
            len - total_sent,
            MSG_NOSIGNAL
        );

        if (sent < 0) {
            if (errno == EINTR)
                continue;

            return -1;
        }

        if (sent == 0) {
            errno = EPIPE;
            return -1;
        }

        total_sent += (size_t)sent;
    }

    return 0;
}

/*
 * Receive exactly len bytes from the socket.
 */
static int recv_all(int fd, void *buffer, size_t len) {
    char *ptr = buffer;
    size_t total_received = 0;

    while (total_received < len) {
        ssize_t received = recv(
            fd,
            ptr + total_received,
            len - total_received,
            0
        );

        if (received < 0) {
            if (errno == EINTR)
                continue;

            return -1;
        }

        if (received == 0) {
            errno = ECONNRESET;
            return -1;
        }

        total_received += (size_t)received;
    }

    return 0;
}

/* Client -> Daemon */
int protocol_send_request(int fd, const spool_request *req) {
    if (req == NULL) {
        errno = EINVAL;
        return -1;
    }

    return send_all(fd, req, sizeof(*req));
}

/* Daemon receives Client request */
int protocol_recv_request(int fd, spool_request *req) {
    if (req == NULL) {
        errno = EINVAL;
        return -1;
    }

    return recv_all(fd, req, sizeof(*req));
}

/* Daemon -> Client */
int protocol_send_response(int fd, const spool_response *res) {
    if (res == NULL) {
        errno = EINVAL;
        return -1;
    }

    return send_all(fd, res, sizeof(*res));
}

/* Client receives Daemon response */
int protocol_recv_response(int fd, spool_response *res) {
    if (res == NULL) {
        errno = EINVAL;
        return -1;
    }

    return recv_all(fd, res, sizeof(*res));
}
