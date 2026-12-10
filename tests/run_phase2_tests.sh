#!/bin/bash

set -eu

cd "$(dirname "$0")/.."

mkdir -p build

echo "=== Compiling Daemon ==="

gcc -Wall -Wextra -Wpedantic -pthread \
    -I src/common \
    -I src/daemon \
    src/daemon/main.c \
    src/daemon/server.c \
    src/daemon/registry.c \
    src/daemon/queue.c \
    src/daemon/worker.c \
    src/common/protocol.c \
    src/common/timeutil.c \
    -o build/spoold

echo "=== Compiling Client ==="

gcc -Wall -Wextra -Wpedantic -pthread \
    -I src/common \
    src/client/spoolctl.c \
    src/common/protocol.c \
    -o build/spoolctl

echo "=== Compiling Phase 2 Tests ==="

gcc -Wall -Wextra -Wpedantic -pthread \
    -I src/common \
    tests/test_phase2.c \
    src/common/protocol.c \
    -o build/test_phase2

echo "=== Starting Daemon ==="

./build/spoold > build/spoold-test.log 2>&1 &
DAEMON_PID=$!

cleanup() {
    if kill -0 "$DAEMON_PID" 2>/dev/null; then
        kill "$DAEMON_PID" 2>/dev/null || true
        wait "$DAEMON_PID" 2>/dev/null || true
    fi
}

trap cleanup EXIT INT TERM

SOCKET_PATH="/tmp/spooling-service.sock"

echo "Waiting for socket..."

for attempt in $(seq 1 50); do
    if ! kill -0 "$DAEMON_PID" 2>/dev/null; then
        echo "Daemon exited unexpectedly."
        cat build/spoold-test.log
        exit 1
    fi

    if [ -S "$SOCKET_PATH" ]; then
        break
    fi

    sleep 0.1
done

if [ ! -S "$SOCKET_PATH" ]; then
    echo "Socket was not created."
    cat build/spoold-test.log
    exit 1
fi
echo "=== Testing spoolctl ==="

echo "--- SUBMIT ---"
SUBMIT_OUTPUT="$(./build/spoolctl submit 300)"
printf '%s\n' "$SUBMIT_OUTPUT"

JOB_ID=$(printf '%s\n' "$SUBMIT_OUTPUT" |
    sed -n 's/^Job ID: *//p' |
    head -n 1)

if [ -z "$JOB_ID" ]; then
    echo "Could not retrieve Job ID from spoolctl."
    exit 1
fi

echo "--- STATUS ---"
./build/spoolctl status "$JOB_ID"

echo "--- LIST ---"
./build/spoolctl list 10

echo "--- Invalid CLI input ---"

if ./build/spoolctl submit 0 > /dev/null 2>&1; then
    echo "FAIL: spoolctl accepted duration 0"
    exit 1
else
    echo "PASS: spoolctl rejected duration 0"
fi

echo "=== Running Integration Tests ==="

TEST_OUTPUT="$(./build/test_phase2)"
printf '%s\n' "$TEST_OUTPUT"

echo
echo "=== All Phase 2 tests passed ==="
echo "Daemon log: build/spoold-test.log"
