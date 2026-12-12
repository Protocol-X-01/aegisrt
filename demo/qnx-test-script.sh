#!/bin/sh

# AegisRT QNX Testing Script
# This script will test the core functionality of AegisRT on QNX

echo "=== AegisRT QNX Testing ==="
echo ""

# Check if binaries are present
echo "Checking for AegisRT binaries..."
if [ -f "/root/bin/track-manager" ] && [ -f "/root/bin/detector-service" ] && [ -f "/root/bin/frame-source" ] && [ -f "/root/bin/supervisor" ]; then
    echo "✓ All binaries found"
else
    echo "✗ Missing binaries"
    ls -la /root/bin/
    exit 1
fi

# Test basic execution
echo ""
echo "Testing basic execution..."
echo "Testing track-manager..."
/root/bin/track-manager --help 2>&1 | head -5
echo ""
echo "Testing detector-service..."
/root/bin/detector-service --help 2>&1 | head -5
echo ""
echo "Testing frame-source..."
/root/bin/frame-source --help 2>&1 | head -5
echo ""
echo "Testing supervisor..."
/root/bin/supervisor --help 2>&1 | head -5

# Test simple run
echo ""
echo "=== Simple Functionality Test ==="
echo "Starting track-manager in background..."
/root/bin/track-manager &
TRACK_PID=$!
sleep 2

echo "Starting detector-service in background..."
/root/bin/detector-service &
DETECT_PID=$!
sleep 2

echo "Starting supervisor with frame-source..."
/root/bin/supervisor /root/bin/frame-source &
SUPER_PID=$!
sleep 5

echo "Checking if processes are running..."
if ps -p $TRACK_PID > /dev/null; then
    echo "✓ track-manager is running"
else
    echo "✗ track-manager failed to start"
fi

if ps -p $DETECT_PID > /dev/null; then
    echo "✓ detector-service is running"
else
    echo "✗ detector-service failed to start"
fi

if ps -p $SUPER_PID > /dev/null; then
    echo "✓ supervisor is running"
else
    echo "✗ supervisor failed to start"
fi

# Run for 30 seconds to observe behavior
echo ""
echo "Observing system behavior for 30 seconds..."
sleep 30

# Cleanup
echo ""
echo "Cleaning up..."
kill $TRACK_PID $DETECT_PID $SUPER_PID 2>/dev/null
wait 2>/dev/null

echo ""
echo "=== Test Complete ==="
echo "Check output above for any errors or issues."
echo "If all components started successfully, AegisRT is working correctly on QNX."