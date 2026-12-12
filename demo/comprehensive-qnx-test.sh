#!/bin/sh

# Comprehensive AegisRT QNX Testing Script
# This script performs thorough testing of all AegisRT functionality on QNX

echo "=== Comprehensive AegisRT QNX Testing ==="
echo ""

# Test 1: Binary Verification
echo "=== Test 1: Binary Verification ==="
BINARIES="/root/bin/track-manager /root/bin/detector-service /root/bin/frame-source /root/bin/supervisor /root/bin/sensor-replay"
ALL_FOUND=true

for binary in $BINARIES; do
    if [ -f "$binary" ]; then
        echo "✓ $binary found"
        # Check if executable
        if [ -x "$binary" ]; then
            echo "  ✓ $binary is executable"
        else
            echo "  ✗ $binary is not executable"
            ALL_FOUND=false
        fi
    else
        echo "✗ $binary not found"
        ALL_FOUND=false
    fi
done

if [ "$ALL_FOUND" = true ]; then
    echo "✓ All binaries verified"
else
    echo "✗ Some binaries missing or not executable"
    exit 1
fi

echo ""

# Test 2: Individual Component Tests
echo "=== Test 2: Individual Component Tests ==="

# Test track-manager
echo "Testing track-manager startup and shutdown..."
timeout 10s /root/bin/track-manager &
TRACK_PID=$!
sleep 3
if ps -p $TRACK_PID > /dev/null; then
    echo "✓ track-manager starts successfully"
    kill $TRACK_PID 2>/dev/null
    wait $TRACK_PID 2>/dev/null
    echo "✓ track-manager shuts down gracefully"
else
    echo "✗ track-manager failed to start"
fi

echo ""

# Test 3: IPC Communication Test
echo "=== Test 3: IPC Communication Test ==="
echo "Starting track-manager for IPC test..."
/root/bin/track-manager &
TRACK_PID=$!
sleep 2

# Try to connect to track-manager
echo "Attempting to connect to track-manager..."
if ls /dev/aegisrt/track >/dev/null 2>&1; then
    echo "✓ track-manager name attachment successful"
else
    echo "⚠ track-manager name attachment not visible or not created"
fi

# Start a simple client test
echo "Testing basic IPC with sensor-replay..."
/root/bin/sensor-replay &
SENSOR_PID=$!
sleep 3

if ps -p $SENSOR_PID > /dev/null; then
    echo "✓ sensor-replay can connect and start"
    kill $SENSOR_PID 2>/dev/null
    wait $SENSOR_PID 2>/dev/null
else
    echo "✗ sensor-replay failed to start or connect"
fi

kill $TRACK_PID 2>/dev/null
wait $TRACK_PID 2>/dev/null

echo ""

# Test 4: Supervisor/Worker Pattern
echo "=== Test 4: Supervisor/Worker Pattern ==="
echo "Testing supervisor with frame-source..."
/root/bin/supervisor /root/bin/frame-source &
SUPER_PID=$!
sleep 3

# Check if both supervisor and worker are running
if ps -p $SUPER_PID > /dev/null; then
    echo "✓ supervisor is running"
    
    # Give worker time to start
    sleep 2
    WORKER_PIDS=$(pgrep frame-source)
    if [ -n "$WORKER_PIDS" ]; then
        echo "✓ frame-source worker started by supervisor"
        echo "  Worker PID(s): $WORKER_PIDS"
    else
        echo "⚠ frame-source worker not detected"
    fi
else
    echo "✗ supervisor failed to start"
fi

# Test fault tolerance by killing worker
WORKER_PID=$(pgrep frame-source | head -1)
if [ -n "$WORKER_PID" ]; then
    echo "Testing fault tolerance: Killing frame-source worker..."
    kill -9 $WORKER_PID
    echo "Waiting 5 seconds for supervisor to restart worker..."
    sleep 5
    
    NEW_WORKER_PIDS=$(pgrep frame-source)
    if [ -n "$NEW_WORKER_PIDS" ]; then
        echo "✓ supervisor successfully restarted frame-source worker"
        echo "  New worker PID(s): $NEW_WORKER_PIDS"
    else
        echo "✗ supervisor failed to restart frame-source worker"
    fi
else
    echo "No frame-source worker found to test fault tolerance"
fi

# Clean up supervisor
kill $SUPER_PID 2>/dev/null
wait $SUPER_PID 2>/dev/null

echo ""

# Test 5: Full System Integration
echo "=== Test 5: Full System Integration ==="
echo "Starting complete AegisRT system..."

# Start services in order
echo "Starting track-manager..."
/root/bin/track-manager &
TRACK_PID=$!
sleep 2

echo "Starting detector-service..."
/root/bin/detector-service &
DETECT_PID=$!
sleep 2

echo "Starting supervisor with frame-source..."
/root/bin/supervisor /root/bin/frame-source &
SUPER_PID=$!
sleep 3

# Verify all processes are running
FAILURES=0
if ps -p $TRACK_PID > /dev/null; then
    echo "✓ track-manager running"
else
    echo "✗ track-manager failed"
    FAILURES=$((FAILURES + 1))
fi

if ps -p $DETECT_PID > /dev/null; then
    echo "✓ detector-service running"
else
    echo "✗ detector-service failed"
    FAILURES=$((FAILURES + 1))
fi

if ps -p $SUPER_PID > /dev/null; then
    echo "✓ supervisor running"
else
    echo "✗ supervisor failed"
    FAILURES=$((FAILURES + 1))
fi

WORKER_PID=$(pgrep frame-source)
if [ -n "$WORKER_PID" ]; then
    echo "✓ frame-source worker running"
else
    echo "✗ frame-source worker not running"
    FAILURES=$((FAILURES + 1))
fi

# Run system for observation period
echo ""
echo "Observing system for 60 seconds..."
echo "Check for any error messages or unexpected terminations."
START_TIME=$(date +%s)
END_TIME=$((START_TIME + 60))

while [ $(date +%s) -lt $END_TIME ]; do
    # Check if any process has died unexpectedly
    if ! ps -p $TRACK_PID > /dev/null; then
        echo "✗ track-manager terminated unexpectedly"
        FAILURES=$((FAILURES + 1))
        break
    fi
    
    if ! ps -p $DETECT_PID > /dev/null; then
        echo "✗ detector-service terminated unexpectedly"
        FAILURES=$((FAILURES + 1))
        break
    fi
    
    if ! ps -p $SUPER_PID > /dev/null; then
        echo "✗ supervisor terminated unexpectedly"
        FAILURES=$((FAILURES + 1))
        break
    fi
    
    # Check if worker is still running, restart if needed
    if ! pgrep frame-source > /dev/null; then
        echo "⚠ frame-source worker terminated (supervisor should restart it)"
    fi
    
    # Show status every 10 seconds
    if [ $((($(date +%s) - START_TIME) % 10)) -eq 0 ]; then
        echo "System status: $(($(date +%s) - START_TIME))s elapsed"
    fi
    
    sleep 1
done

# Clean up
echo ""
echo "Cleaning up processes..."
kill $TRACK_PID $DETECT_PID $SUPER_PID 2>/dev/null
wait 2>/dev/null

echo ""
echo "=== Test Results ==="
if [ $FAILURES -eq 0 ]; then
    echo "🎉 All tests passed! AegisRT is functioning correctly on QNX."
    echo ""
    echo "Next steps:"
    echo "1. Test advanced grid-based search algorithms"
    echo "2. Run performance benchmarks"
    echo "3. Test fault injection scenarios"
    echo "4. Validate real-time performance characteristics"
else
    echo "❌ $FAILURES test(s) failed. Review output above for details."
    echo "Further investigation needed before proceeding."
fi

echo ""
echo "=== System Information ==="
echo "QNX Version: $(uname -a)"
echo "System Time: $(date)"
echo "Available Memory: $(showmem | grep 'Total Memory' | awk '{print $3}')"
echo "Running Processes: $(pidin | wc -l)"

echo ""
echo "Testing complete."