#!/bin/bash
# Script to send an unauthenticated packet to test fail-safe behavior

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

# Configuration
ROBOT_IP="${ROBOT_IP:-127.0.0.1}"
ROBOT_PORT="${ROBOT_PORT:-36000}"

echo "=== Sending Unauthenticated Packet Test ==="
echo "Target: $ROBOT_IP:$ROBOT_PORT"
echo ""

# Create a simple u_struct packet (unauthenticated)
# This simulates what an attacker might send
cat > /tmp/send_packet.py << 'PYTHON_EOF'
#!/usr/bin/env python3
import socket
import struct
import sys

# u_struct format (simplified)
# sequence (4 bytes), pactyp (4), version (4), delx[2] (8), dely[2] (8), etc.
# For testing, we'll send a minimal packet

def create_u_struct():
    # Create a minimal u_struct
    packet = bytearray(200)  # Approximate size
    
    # Set sequence number
    struct.pack_into('I', packet, 0, 1)
    
    # Set some command values
    struct.pack_into('i', packet, 16, 100)  # delx[0]
    struct.pack_into('i', packet, 20, 200)  # dely[0]
    
    return bytes(packet)

def main():
    if len(sys.argv) < 3:
        print("Usage: {} <ip> <port>".format(sys.argv[0]))
        sys.exit(1)
    
    ip = sys.argv[1]
    port = int(sys.argv[2])
    
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    
    try:
        packet = create_u_struct()
        sock.sendto(packet, (ip, port))
        print("Sent unauthenticated packet to {}:{}".format(ip, port))
        print("Expected: Robot should reject packet and trigger E-STOP")
    except Exception as e:
        print("Error: {}".format(e))
        sys.exit(1)
    finally:
        sock.close()

if __name__ == "__main__":
    main()
PYTHON_EOF

chmod +x /tmp/send_packet.py

# Send the packet
echo "Sending unauthenticated packet..."
python3 /tmp/send_packet.py "$ROBOT_IP" "$ROBOT_PORT"

echo ""
echo "=== Test Complete ==="
echo "Check robot controller logs for:"
echo "  - 'Authentication failure' message"
echo "  - 'triggering E-STOP' message"
echo "  - System entering E-STOP runlevel"

# Cleanup
rm -f /tmp/send_packet.py

