#!/bin/bash
# Test script for successful authentication

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

# Configuration
ROBOT_IP="${ROBOT_IP:-127.0.0.1}"
ROBOT_PORT="${ROBOT_PORT:-36000}"

echo "=== Testing Successful Authentication ==="
echo "Target: $ROBOT_IP:$ROBOT_PORT"
echo ""

# Send authenticated packets using mock console
python3 "$SCRIPT_DIR/mock_console.py" "$ROBOT_IP" "$ROBOT_PORT" authenticated

echo ""
echo "=== Test Complete ==="
echo "Check robot controller logs for:"
echo "  - 'Packet sequence X authenticated successfully' messages"
echo "  - No 'AUTHENTICATION FAILURE' messages"
echo "  - Packets should be accepted and processed"

