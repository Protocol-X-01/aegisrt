#!/bin/bash

# AegisRT Performance Testing Execution Script

echo "AEGISRT PERFORMANCE TESTING"
echo "=========================="

# Create testing directory
mkdir -p /home/protocolx/Projects/aegisrt/testing

# Make Python scripts executable
chmod +x /home/protocolx/Projects/aegisrt/testing/*.py

# Run all tests
echo "Starting comprehensive performance testing..."
python3 /home/protocolx/Projects/aegisrt/testing/run_all_tests.py

# Check if tests completed successfully
if [ $? -eq 0 ]; then
    echo "Performance tests completed successfully!"
    
    # Generate visualizations
    echo "Generating visualizations..."
    python3 /home/protocolx/Projects/aegisrt/testing/visualize_results.py
    
    echo "All testing and visualization complete!"
    echo "Results are available in /home/protocolx/Projects/aegisrt/testing/"
else
    echo "Performance tests failed!"
    exit 1
fi