#!/usr/bin/env bash
# Host benchmark of the portable weighted grid-search core.
# NOTE: this is the host-core number, not the QNX end-to-end figure. The QNX
# target number comes from the full pipeline in Milestone 4.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="${1:-/tmp/aegisrt-grid-benchmark}"
gcc -O2 -Wall -Wextra -std=c11 -I core tests/grid-benchmark.c core/grid-search.c -lm -o "$OUT"
"$OUT"
