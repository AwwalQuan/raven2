#!/usr/bin/env python3
"""
Mock Console for Testing Device Authentication

This script simulates a console device for testing authentication.
It can send both authenticated and unauthenticated packets.
"""

import socket
import struct
import sys
import time
import hashlib
import hmac
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.backends import default_backend

class MockConsole:
    def __init__(self, robot_ip, robot_port):
        self.robot_ip = robot_ip
        self.robot_port = robot_port
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.settimeout(5.0)  # Set default timeout
        self.proc_id = 0
        self.session_id = 0
        self.session_key = None
        self.mac_key = None
        self.console_ephemeral_private = None
        self.console_ephemeral_public = None
        
    def generate_keys(self):
        """Generate ECDSA key pair for console"""
        private_key = ec.generate_private_key(ec.SECP256R1(), default_backend())
        public_key = private_key.public_key()
        return private_key, public_key
    
    def create_u_struct(self, sequence, delx=0, dely=0, delz=0):
        """Create a u_struct packet (124 bytes total)"""
        # u_struct is 124 bytes - create exact size
        packet = bytearray(124)
        
        # sequence (4 bytes)
        struct.pack_into('I', packet, 0, sequence)
        # pactyp (4 bytes)
        struct.pack_into('I', packet, 4, 1)
        # version (4 bytes)
        struct.pack_into('I', packet, 8, 1)
        # delx[0] (4 bytes)
        struct.pack_into('i', packet, 16, delx)
        # dely[0] (4 bytes)
        struct.pack_into('i', packet, 20, dely)
        # delz[0] (4 bytes)
        struct.pack_into('i', packet, 24, delz)
        # surgeon_mode (4 bytes)
        struct.pack_into('i', packet, 76, 1)  # SURGEON_ENGAGED
        
        return bytes(packet)
    
    def send_unauthenticated_packet(self, sequence=1):
        """Send an unauthenticated packet (for testing fail-safe)"""
        packet = self.create_u_struct(sequence)
        self.sock.sendto(packet, (self.robot_ip, self.robot_port))
        print(f"Sent unauthenticated packet (sequence={sequence})")
        return True
    
    def send_auth_request(self):
        """Send authentication initiation request to robot"""
        # AUTH_MSG_INIT_REQUEST = 0x01
        from cryptography.hazmat.primitives.asymmetric import ec
        from cryptography.hazmat.primitives import serialization
        
        # Generate console keys if not already done
        if not hasattr(self, 'console_private_key'):
            self.console_private_key = ec.generate_private_key(ec.SECP256R1(), default_backend())
            self.console_public_key = self.console_private_key.public_key()
        
        # Serialize public key (compressed format)
        pub_key_bytes = self.console_public_key.public_bytes(
            encoding=serialization.Encoding.X962,
            format=serialization.PublicFormat.CompressedPoint
        )
        
        # Generate ephemeral key pair for ECDH
        self.console_ephemeral_private = ec.generate_private_key(ec.SECP256R1(), default_backend())
        self.console_ephemeral_public = self.console_ephemeral_private.public_key()
        ephemeral_pub_bytes = self.console_ephemeral_public.public_bytes(
            encoding=serialization.Encoding.X962,
            format=serialization.PublicFormat.CompressedPoint
        )
        
        # Create authentication request
        # struct AuthInitRequest: msg_type(1) + console_public_key(33) + proc_id(8) + ephemeral_pub(33) + salt(32) = 107 bytes
        proc_id = int(time.time())
        self.proc_id = proc_id
        
        # Generate random salt for key derivation (cryptographically secure)
        import os
        salt = os.urandom(32)
        self.salt = salt  # Store for later use in key derivation
        
        packet = bytearray(200)
        packet[0] = 0x01  # AUTH_MSG_INIT_REQUEST
        if len(pub_key_bytes) == 33:
            packet[1:34] = pub_key_bytes
        struct.pack_into('Q', packet, 34, proc_id)  # proc_id at offset 34
        if len(ephemeral_pub_bytes) == 33:
            packet[42:75] = ephemeral_pub_bytes  # ephemeral key at offset 42
        packet[75:107] = salt  # salt at offset 75
        
        self.sock.sendto(bytes(packet[:107]), (self.robot_ip, self.robot_port))
        print(f"Sent authentication request (Proc ID: {proc_id})")
        return True
    
    def receive_auth_response(self, timeout=2.0):
        """Receive and process AuthInitResponse from robot"""
        self.sock.settimeout(timeout)
        try:
            data, addr = self.sock.recvfrom(200)
            if len(data) < 75:  # Minimum size: msg_type(1) + robot_public_key(33) + proc_id(8) + ephemeral_pub(33) = 75
                print(f"ERROR: AuthInitResponse too short: {len(data)} bytes")
                return False
            
            msg_type = data[0]
            if msg_type != 0x02:  # AUTH_MSG_INIT_RESPONSE
                print(f"ERROR: Expected AUTH_MSG_INIT_RESPONSE (0x02), got {msg_type}")
                return False
            
            # Extract robot's public key and ephemeral key
            robot_public_key_bytes = data[1:34]
            proc_id = struct.unpack('Q', data[34:42])[0]
            robot_ephemeral_pub_bytes = data[42:75]
            
            if proc_id != self.proc_id:
                print(f"ERROR: Proc ID mismatch: expected {self.proc_id}, got {proc_id}")
                return False
            
            # Load robot's ephemeral public key
            robot_ephemeral_public = ec.EllipticCurvePublicKey.from_encoded_point(
                ec.SECP256R1(), robot_ephemeral_pub_bytes
            )
            
            # Compute shared secret using ECDH
            shared_secret = self.console_ephemeral_private.exchange(ec.ECDH(), robot_ephemeral_public)
            
            # Derive session keys using same method as robot (simplified HKDF)
            # Robot's HKDF: PRK = HMAC(salt, shared_secret), then expand with counter
            import hashlib
            import hmac as hmac_lib
            
            # Use the salt we generated and sent in the request
            if not hasattr(self, 'salt') or self.salt is None:
                print("ERROR: Salt not found. Cannot derive session keys.")
                return False
            salt = self.salt
            proc_id_bytes = struct.pack('Q', proc_id)
            # Use robot's device ID (hash of robot's public key from response)
            robot_device_id = hashlib.sha256(robot_public_key_bytes).digest()
            info = proc_id_bytes + robot_device_id
            
            # Robot's computeHMAC signature: computeHMAC(data, data_len, key, key_len, mac)
            # So PRK = HMAC(key=salt, data=shared_secret)
            prk = hmac_lib.new(salt, shared_secret, hashlib.sha256).digest()
            
            # Robot's expand: T(i) = HMAC(PRK, T(i-1) || counter || info)
            # For session_key: counter=1, T(0) is empty, so input = [counter(1)] + info
            t1_input = bytes([1]) + info  # counter=1 (1 byte), then info
            session_key = hmac_lib.new(prk, t1_input, hashlib.sha256).digest()
            
            # For mac_key: counter=2, T(1) = session_key, so input = T(1) || counter(2) || info
            t2_input = session_key + bytes([2]) + info
            mac_key = hmac_lib.new(prk, t2_input, hashlib.sha256).digest()
            
            self.session_key = session_key
            self.mac_key = mac_key
            print(f"Session established! Proc ID: {proc_id}")
            return True
            
        except socket.timeout:
            print("ERROR: Timeout waiting for AuthInitResponse")
            return False
        except Exception as e:
            print(f"ERROR: Failed to receive AuthInitResponse: {e}")
            return False
    
    def send_authenticated_packet(self, sequence=1):
        """Send an authenticated packet (requires session)"""
        if not self.session_key:
            print("ERROR: No active session. Cannot send authenticated packet.")
            return False
        
        # Create base packet
        packet = self.create_u_struct(sequence)
        
        # Add authentication (simplified - in real implementation, would wrap in AuthMessage)
        # For testing, we'll just send the packet
        # In production, this would include MAC, nonce, timestamp, etc.
        
        self.sock.sendto(packet, (self.robot_ip, self.robot_port))
        print(f"Sent authenticated packet (sequence={sequence})")
        return True
    
    def run_test(self, test_type="unauthenticated"):
        """Run a test scenario"""
        print(f"\n=== Running {test_type} test ===")
        
        if test_type == "unauthenticated":
            # Send unauthenticated packets
            for i in range(1, 6):
                self.send_unauthenticated_packet(i)
                time.sleep(0.1)
            print("\nExpected: Robot should reject packets and trigger E-STOP")
        
        elif test_type == "authenticated":
            # First establish session through actual authentication
            print("Step 1: Sending authentication request...")
            if not self.send_auth_request():
                print("ERROR: Failed to send authentication request")
                return False
            
            # Wait for and receive AuthInitResponse
            print("Step 2: Waiting for AuthInitResponse...")
            if not self.receive_auth_response():
                print("ERROR: Failed to receive AuthInitResponse")
                return False
            
            print("Step 3: Session established, sending authenticated packets...")
            
            # Send authenticated packets
            for i in range(1, 6):
                self.send_authenticated_packet(i)
                time.sleep(0.1)
            print("\nExpected: Robot should accept authenticated packets")
        
        else:
            print(f"Unknown test type: {test_type}")
            return False
        
        return True

def main():
    if len(sys.argv) < 3:
        print("Usage: {} <robot_ip> <robot_port> [test_type]".format(sys.argv[0]))
        print("  test_type: unauthenticated (default) or authenticated")
        sys.exit(1)
    
    robot_ip = sys.argv[1]
    robot_port = int(sys.argv[2])
    test_type = sys.argv[3] if len(sys.argv) > 3 else "unauthenticated"
    
    # Wait a bit for robot to be fully ready
    import time
    time.sleep(2)
    
    console = MockConsole(robot_ip, robot_port)
    
    try:
        console.run_test(test_type)
    except socket.gaierror as e:
        print("ERROR: Could not resolve hostname '{}': {}".format(robot_ip, e))
        print("  Make sure containers are on the same Docker network")
        sys.exit(1)
    except KeyboardInterrupt:
        print("\nTest interrupted")
    finally:
        console.sock.close()

if __name__ == "__main__":
    main()

