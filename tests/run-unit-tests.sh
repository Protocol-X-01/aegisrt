#!/bin/sh

# Run unit tests for grid search functions

set -euo pipefail
cd "$(dirname "$0")/.."

echo "=== AegisRT Grid Search Unit Tests ==="
echo ""

echo "[1/4] Compiling unit tests..."
gcc -O2 -Wall -Wextra -std=c11 -I core tests/unit-test-grid-search.c core/grid-search.c -lm -o /tmp/aegisrt-unit-tests

echo "[2/4] Running unit tests..."
/tmp/aegisrt-unit-tests

echo "[3/4] Compiling + running multi-target Grover gate..."
gcc -O2 -Wall -Wextra -std=c11 -I core tests/test-grover-multi.c core/grid-search.c -lm -o /tmp/aegisrt-grover-multi
/tmp/aegisrt-grover-multi

echo "[4/4] Cleaning up..."
rm -f /tmp/aegisrt-unit-tests /tmp/aegisrt-grover-multi

echo ""
echo "=== Unit Tests Complete ==="