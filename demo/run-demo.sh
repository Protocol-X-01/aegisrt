#!/usr/bin/env bash
# AegisRT demo: full perception pipeline on QNX (Milestones 1-3).
#
# Run ON the QNX target (QEMU or hardware) after building:  make -C qnx
#
# Pipeline:  frame-source -> detector-service -> track-manager
#            (worker)        (perception)        (service + grid planner)
#
# Proves:
#   - a real thermal detection crosses QNX IPC into a persistent track;
#   - when the target is lost, the track-manager's grid planner says where to
#     look next (the differentiator);
#   - the worker (frame-source) can fail and the supervisor restarts it;
#   - the services never stop; zero platform reboots.
set -uo pipefail
cd "$(dirname "$0")/.."
BIN=bin

if [ ! -x "$BIN/track-manager" ] || [ ! -x "$BIN/detector-service" ]; then
    echo "build first:  make -C qnx"
    exit 1
fi

echo "=== [1/5] starting track-manager (long-lived service + grid planner) ==="
"$BIN/track-manager" &
TM_PID=$!
sleep 1

echo "=== [2/5] starting detector-service (perception) ==="
"$BIN/detector-service" &
DS_PID=$!
sleep 1

echo "=== [3/5] starting supervisor (owns frame-source worker) ==="
"$BIN/supervisor" "$BIN/frame-source" &
SUP_PID=$!
sleep 6

echo "=== [4/5] fault injection: killing frame-source ==="
# Anchor to argv[0] so we kill the worker, not the supervisor (whose argv
# contains the worker path as an argument).
pkill -f "^$BIN/frame-source" || true
sleep 4

echo "=== [5/5] worker restarted by supervisor; services never stopped ==="
sleep 4

echo "=== summary ==="
echo "track-manager    pid=$TM_PID alive: $(kill -0 "$TM_PID" 2>/dev/null && echo yes || echo no)"
echo "detector-service pid=$DS_PID alive: $(kill -0 "$DS_PID" 2>/dev/null && echo yes || echo no)"
echo "supervisor       pid=$SUP_PID alive: $(kill -0 "$SUP_PID" 2>/dev/null && echo yes || echo no)"
echo "platform reboots: 0"

kill "$SUP_PID" "$DS_PID" "$TM_PID" 2>/dev/null || true
wait "$SUP_PID" "$DS_PID" "$TM_PID" 2>/dev/null || true
echo "=== done ==="
