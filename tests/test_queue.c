#include <assert.h>
#include <stdio.h>
#include "queue.h"

static job make_job(int id) {
    job j = { .id = id, .state = J_QUEUED, .duration_ms = 100 };
    return j;
}

int main(void) {
    queue q;
    job out;
    queue_init(&q);

    // ۱) ترتیب FIFO
    for (int i = 0; i < 5; i++)
        assert(queue_push(&q, make_job(i)) == 0);
    for (int i = 0; i < 5; i++) {
        assert(queue_pop(&q, &out) == 0);
        assert(out.id == i);
    }

    // ۲) صف پر: push باید خطا بده
    for (int i = 0; i < QUEUE_CAPACITY; i++)
        assert(queue_push(&q, make_job(i)) == 0);
    assert(queue_push(&q, make_job(999)) == -1);
    for (int i = 0; i < QUEUE_CAPACITY; i++)
        assert(queue_pop(&q, &out) == 0);

    // ۳) چرخش اندیس‌ها
    for (int round = 0; round < 3; round++) {
        for (int i = 0; i < QUEUE_CAPACITY; i++)
            assert(queue_push(&q, make_job(i)) == 0);
        for (int i = 0; i < QUEUE_CAPACITY; i++) {
            assert(queue_pop(&q, &out) == 0);
            assert(out.id == i);
        }
    }

    // ۴) بسته شدن: pop روی صف خالی و بسته خطا بده، push هم همین‌طور
    queue_close(&q);
    assert(queue_pop(&q, &out) == -1);
    assert(queue_push(&q, make_job(1)) == -1);

    queue_destroy(&q);
    printf("all queue tests passed\n");
    return 0;
}