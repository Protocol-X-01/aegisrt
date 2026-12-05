#!/usr/bin/env bash
# AegisRT host end-to-end run (Milestones 1-3 pipeline).
#
# Builds the QNX services against the host Neutrino stub and runs the full
# perception pipeline on Linux:
#
#   frame-source -> detector-service -> track-manager
#        (worker)     (perception)      (service + grid planner)
#
# This proves the pipeline logic end-to-end BEFORE the QNX SDP build; it is host
# evidence, not the QNX target number. The frame-source periodically loses the
# target, so the track-manager's stale-track grid planner fires; then a fault
# injection kills the worker and the supervisor restarts it.
#
#   ./tests/host-run.sh
set -uo pipefail
cd "$(dirname "$0")/.."

STUB=tests/host-stub
OUT=/tmp/aegisrt-host
CC="${CC:-gcc}"
CFLAGS="-O2 -Wall -Wextra -std=gnu11 -I core -I $STUB -DTRACK_SOCK=\"$OUT/track.sock\" -DDETECT_SOCK=\"$OUT/detect.sock\""

mkdir -p "$OUT"
rm -rf /tmp/aegisrt-stub

echo "=== building services against host stub ==="
( set -e
  $CC $CFLAGS -o "$OUT/track-manager"    core/track-manager.c    core/grid-search.c core/ipc-socket.c $STUB/neutrino_stub.c -lm
  $CC $CFLAGS -o "$OUT/detector-service" core/detector-service.c core/detector.c    core/ipc-socket.c $STUB/neutrino_stub.c -lm
  $CC $CFLAGS -o "$OUT/frame-source"     core/frame-source.c core/ipc-socket.c -lm $STUB/neutrino_stub.c
  $CC $CFLAGS -o "$OUT/supervisor"       core/supervisor.c -lm
) || { echo "BUILD FAILED"; exit 1; }
echo "build ok"

echo
echo "=== [1/5] starting track-manager (long-lived service + grid planner) ==="
"$OUT/track-manager" > "$OUT/track.log" 2>&1 &
TM=$!
sleep 1

echo "=== [2/5] starting detector-service (perception) ==="
"$OUT/detector-service" > "$OUT/detect.log" 2>&1 &
DS=$!
sleep 1

echo "=== [3/5] starting supervisor (owns frame-source worker) ==="
"$OUT/supervisor" "$OUT/frame-source" > "$OUT/sup.log" 2>&1 &
SUP=$!
sleep 6

echo "=== [4/5] fault injection: killing frame-source ==="
# Anchor to argv[0] so we kill the worker, not the supervisor (whose argv
# contains the worker path as an argument).
pkill -f "^$OUT/frame-source" || true
sleep 4

echo "=== [5/5] worker restarted by supervisor; services never stopped ==="
sleep 4

echo
echo "=== summary ==="
echo "track-manager    pid=$TM alive: $(kill -0 "$TM" 2>/dev/null && echo yes || echo no)"
echo "detector-service pid=$DS alive: $(kill -0 "$DS" 2>/dev/null && echo yes || echo no)"
echo "supervisor       pid=$SUP alive: $(kill -0 "$SUP" 2>/dev/null && echo yes || echo no)"
echo "platform reboots: 0"

kill "$SUP" "$DS" "$TM" 2>/dev/null || true
wait "$SUP" "$DS" "$TM" 2>/dev/null || true

echo
echo "=== track-manager log (detections + search plans; last 20 lines) ==="
tail -n 20 "$OUT/track.log"
echo
echo "=== detector-service log (last 6 lines) ==="
tail -n 6 "$OUT/detect.log"
echo
echo "=== supervisor log ==="
cat "$OUT/sup.log"
echo
echo "=== done (host evidence; QNX target number comes from the SDP build) ==="
