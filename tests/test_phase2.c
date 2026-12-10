#include <assert.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <time.h>
#include "queue.h"

#include "protocol.h"

#define CONCURRENT_CLIENTS 12

static int send_request(const spool_request *req, spool_response *res) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        return -1;
    }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;

    strncpy(addr.sun_path, SPOOL_SOCKET_PATH,
            sizeof(addr.sun_path) - 1);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("connect");
        close(fd);
        return -1;
    }

    int rc = protocol_send_request(fd, req);

    if (rc == 0)
        rc = protocol_recv_response(fd, res);

    close(fd);

    if (rc != 0) {
        fprintf(stderr, "Protocol communication failed\n");
        return -1;
    }

    assert(res->magic == SPOOL_MAGIC);
    assert(res->version == SPOOL_PROTOCOL_VERSION);
    assert(res->command == req->command);

    return 0;
}

static spool_request make_request(int command) {
    spool_request req = {0};

    req.magic = SPOOL_MAGIC;
    req.version = SPOOL_PROTOCOL_VERSION;
    req.command = command;

    return req;
}

static void sleep_ms(long milliseconds) {
    struct timespec ts = {
        .tv_sec = milliseconds / 1000,
        .tv_nsec = (milliseconds % 1000) * 1000000L
    };

    nanosleep(&ts, NULL);
}

/* تست ارسال Job و بررسی وضعیت آن */
static int test_submit_status_list(void) {
    spool_request req = make_request(CMD_SUBMIT);
    spool_response res;

    req.duration_ms = 250;

    assert(send_request(&req, &res) == 0);
    assert(res.code == RESP_OK);
    assert(res.count == 1);

    int job_id = res.jobs[0].id;
    assert(job_id > 0);

    printf("PASS: submit job (ID=%d)\n", job_id);

    /* بررسی وضعیت اولیه؛ ممکن است QUEUED یا RUNNING باشد */
    req = make_request(CMD_STATUS);
    req.job_id = job_id;

    assert(send_request(&req, &res) == 0);
    assert(res.code == RESP_OK);
    assert(res.count == 1);
    assert(res.jobs[0].id == job_id);

    printf("PASS: get job status\n");

    /* منتظر پایان اجرای Job می‌مانیم */
    sleep_ms(700);

    assert(send_request(&req, &res) == 0);
    assert(res.code == RESP_OK);
    assert(res.count == 1);
    assert(res.jobs[0].state == J_DONE);

    printf("PASS: job completed\n");

    /* بررسی وجود Job در خروجی LIST */
    req = make_request(CMD_LIST);
    req.limit = SPOOL_MAX_LIST_ITEMS;

    assert(send_request(&req, &res) == 0);
    assert(res.code == RESP_OK);

    int found = 0;

    for (unsigned int i = 0; i < res.count; i++) {
        if (res.jobs[i].id == job_id) {
            found = 1;
            break;
        }
    }

    assert(found);
    printf("PASS: list jobs\n");

    return job_id;
}

/* تست ورودی نامعتبر */
static void test_invalid_submit(void) {
    spool_request req = make_request(CMD_SUBMIT);
    spool_response res;

    req.duration_ms = 0;

    assert(send_request(&req, &res) == 0);
    assert(res.code == RESP_BAD_REQUEST);

    printf("PASS: reject invalid submission\n");
}

/* تست جست‌وجوی Job ناموجود */
static void test_nonexistent_job(void) {
    spool_request req = make_request(CMD_STATUS);
    spool_response res;

    req.job_id = INT_MAX;

    assert(send_request(&req, &res) == 0);
    assert(res.code == RESP_NOT_FOUND);

    printf("PASS: handle nonexistent job\n");
}

/* اطلاعات هر کلاینت هم‌زمان */
typedef struct {
    int success;
    int job_id;
} client_test_arg;

/* هر Thread مانند یک Client مستقل درخواست ارسال می‌کند */
static void *concurrent_client(void *arg) {
    client_test_arg *client = (client_test_arg *)arg;

    spool_request req = make_request(CMD_SUBMIT);
    spool_response res;

    req.duration_ms = 120;

    if (send_request(&req, &res) == 0 &&
        res.code == RESP_OK &&
        res.count == 1) {
        client->success = 1;
        client->job_id = res.jobs[0].id;
    }

    return NULL;
}

/* تست اتصال هم‌زمان چند Client */
static void test_concurrent_clients(void) {
    pthread_t threads[CONCURRENT_CLIENTS];

    client_test_arg args[CONCURRENT_CLIENTS] = {0};

    for (int i = 0; i < CONCURRENT_CLIENTS; i++) {
        int rc = pthread_create(
            &threads[i],
            NULL,
            concurrent_client,
            &args[i]
        );

        assert(rc == 0);
    }

    for (int i = 0; i < CONCURRENT_CLIENTS; i++)
        pthread_join(threads[i], NULL);

    for (int i = 0; i < CONCURRENT_CLIENTS; i++) {
        assert(args[i].success == 1);
        assert(args[i].job_id > 0);

        for (int j = i + 1; j < CONCURRENT_CLIENTS; j++) {
            assert(args[i].job_id != args[j].job_id);
        }
    }

    printf("PASS: %d concurrent clients submitted jobs\n",
           CONCURRENT_CLIENTS);
}

#define TEST_WORKER_COUNT 4
#define TEST_SUBMISSION_COUNT 80
#define LONG_JOB_DURATION 60000

static void test_queue_full(void) {
    int accepted = 0;
    int rejected = 0;

    /*
     * چهار Worker مشغول می‌شوند و ۶۴ Job
     * دیگر می‌توانند داخل Queue قرار بگیرند.
     */
    for (int i = 0; i < TEST_SUBMISSION_COUNT; i++) {
        spool_request req = make_request(CMD_SUBMIT);
        spool_response res;

        req.duration_ms = LONG_JOB_DURATION;

        assert(send_request(&req, &res) == 0);

        if (res.code == RESP_OK) {
            accepted++;
        } else if (res.code == RESP_QUEUE_FULL) {
            rejected++;
        } else {
            fprintf(stderr, "Unexpected response code: %d\n",
                    res.code);
            assert(0);
        }
    }

    assert(accepted == TEST_WORKER_COUNT + QUEUE_CAPACITY);
    assert(rejected == TEST_SUBMISSION_COUNT - accepted);

    printf("PASS: queue full (accepted=%d, rejected=%d)\n",
           accepted, rejected);
}

int main(void) {
    test_invalid_submit();
    test_nonexistent_job();

    int job_id = test_submit_status_list();

    test_concurrent_clients();

    /* اجازه می‌دهیم Jobهای قبلی تمام شوند */
    sleep_ms(500);

    test_queue_full();

    printf("PHASE2_TEST_JOB_ID=%d\n", job_id);
    printf("\nAll Phase 2 integration tests passed.\n");

    return 0;
}
