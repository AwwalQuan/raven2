#!/bin/bash
# Run authentication performance benchmarks

set -e

ROBOT_IP=${1:-robot}
ROBOT_PORT=${2:-36000}

echo "=== Authentication Performance Benchmarks ==="
echo "Robot: $ROBOT_IP:$ROBOT_PORT"
echo ""

# Wait for robot to be ready
echo "Waiting for robot to be ready..."
timeout=30
elapsed=0
while ! nc -z $ROBOT_IP $ROBOT_PORT 2>/dev/null; do
    sleep 1
    elapsed=$((elapsed + 1))
    if [ $elapsed -ge $timeout ]; then
        echo "ERROR: Robot not ready after $timeout seconds"
        exit 1
    fi
done
echo "Robot is ready"
echo ""

# Run benchmark
python3 /home/ubuntu/raven2/test/benchmark_auth.py $ROBOT_IP $ROBOT_PORT

