#!/bin/sh

# Simple script to verify QNX binaries
# This script checks that our QNX binaries exist and have the correct permissions

echo "=== AegisRT QNX Binary Verification ==="
echo ""

BINARY_DIR="/home/protocolx/Projects/aegisrt/bin"
BINARIES="track-manager detector-service frame-source supervisor sensor-replay"

echo "Checking for QNX binaries in $BINARY_DIR..."
echo ""

ALL_GOOD=true

for binary in $BINARIES; do
    FULL_PATH="$BINARY_DIR/$binary"
    if [ -f "$FULL_PATH" ]; then
        echo "✓ $binary found"
        # Check if executable
        if [ -x "$FULL_PATH" ]; then
            echo "  ✓ $binary is executable"
        else
            echo "  ✗ $binary is not executable"
            ALL_GOOD=false
        fi
        # Show file info
        ls -lh "$FULL_PATH"
    else
        echo "✗ $binary not found"
        ALL_GOOD=false
    fi
    echo ""
done

if [ "$ALL_GOOD" = true ]; then
    echo "🎉 All QNX binaries verified successfully!"
    echo ""
    echo "Next steps:"
    echo "1. Deploy to QNX system"
    echo "2. Test IPC communication"
    echo "3. Run integration tests"
else
    echo "❌ Some binaries missing or not executable"
    echo "Check the build process and file permissions"
fi

echo ""
echo "=== Verification Complete ==="