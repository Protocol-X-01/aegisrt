#!/usr/bin/env bash
# Reproducible host test of the thermal-blob detector (Milestone 3).
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="${1:-/tmp/aegisrt-detector-test}"
gcc -O2 -Wall -Wextra -std=c11 -I core tests/detector-test.c core/detector.c -lm -o "$OUT"
"$OUT"
