#!/usr/bin/env python3
"""
Benchmark script for measuring authentication performance
"""

import socket
import struct
import time
import sys
import os
import statistics
try:
    from statistics import stdev
except ImportError:
    # Python < 3.8 compatibility
    def stdev(data):
        if len(data) < 2:
            return 0.0
        mean = statistics.mean(data)
        variance = sum((x - mean) ** 2 for x in data) / (len(data) - 1)
        return variance ** 0.5

from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.backends import default_backend

class AuthBenchmark:
    def __init__(self, robot_ip, robot_port):
        self.robot_ip = robot_ip
        self.robot_port = robot_port
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.settimeout(5.0)
        
        # Generate keys
        self.console_private_key = ec.generate_private_key(ec.SECP256R1(), default_backend())
        self.console_public_key = self.console_private_key.public_key()
        
    def measure_handshake_latency(self, num_trials=100):
        """Measure authentication handshake latency"""
        latencies = []
        
        for i in range(num_trials):
            # Generate ephemeral keys
            console_ephemeral_private = ec.generate_private_key(ec.SECP256R1(), default_backend())
            console_ephemeral_public = console_ephemeral_private.public_key()
            
            # Serialize keys
            pub_key_bytes = self.console_public_key.public_bytes(
                encoding=serialization.Encoding.X962,
                format=serialization.PublicFormat.CompressedPoint
            )
            ephemeral_pub_bytes = console_ephemeral_public.public_bytes(
                encoding=serialization.Encoding.X962,
                format=serialization.PublicFormat.CompressedPoint
            )
            
            # Create request
            proc_id = int(time.time() * 1000000) + i  # Unique proc_id
            salt = os.urandom(32)
            
            packet = bytearray(200)
            packet[0] = 0x01  # AUTH_MSG_INIT_REQUEST
            packet[1:34] = pub_key_bytes
            struct.pack_into('Q', packet, 34, proc_id)
            packet[42:75] = ephemeral_pub_bytes
            packet[75:107] = salt
            
            # Measure handshake time
            start_time = time.perf_counter()
            self.sock.sendto(bytes(packet[:107]), (self.robot_ip, self.robot_port))
            
            # Wait for response
            try:
                data, addr = self.sock.recvfrom(200)
                end_time = time.perf_counter()
                
                if len(data) >= 75 and data[0] == 0x02:  # AUTH_MSG_INIT_RESPONSE
                    latency_ms = (end_time - start_time) * 1000
                    latencies.append(latency_ms)
                else:
                    print(f"Trial {i}: Invalid response")
            except socket.timeout:
                print(f"Trial {i}: Timeout")
            
            # Small delay between trials
            time.sleep(0.01)
        
        return latencies
    
    def measure_crypto_operations(self, num_trials=1000):
        """Measure cryptographic operation times"""
        keygen_times = []
        ecdh_times = []
        hkdf_times = []
        
        for i in range(num_trials):
            # Key generation
            start = time.perf_counter()
            priv1 = ec.generate_private_key(ec.SECP256R1(), default_backend())
            pub1 = priv1.public_key()
            priv2 = ec.generate_private_key(ec.SECP256R1(), default_backend())
            pub2 = priv2.public_key()
            keygen_time = (time.perf_counter() - start) * 1000
            keygen_times.append(keygen_time)
            
            # ECDH
            start = time.perf_counter()
            shared_secret = priv1.exchange(ec.ECDH(), pub2)
            ecdh_time = (time.perf_counter() - start) * 1000
            ecdh_times.append(ecdh_time)
            
            # HKDF (simplified)
            import hashlib
            import hmac as hmac_lib
            start = time.perf_counter()
            salt = b'\x00' * 32
            proc_id_bytes = struct.pack('Q', 12345)
            info = proc_id_bytes + b'\x00' * 32
            prk = hmac_lib.new(salt, shared_secret, hashlib.sha256).digest()
            t1_input = bytes([1]) + info
            session_key = hmac_lib.new(prk, t1_input, hashlib.sha256).digest()
            t2_input = session_key + bytes([2]) + info
            mac_key = hmac_lib.new(prk, t2_input, hashlib.sha256).digest()
            hkdf_time = (time.perf_counter() - start) * 1000
            hkdf_times.append(hkdf_time)
        
        return keygen_times, ecdh_times, hkdf_times

def main():
    if len(sys.argv) < 3:
        print("Usage: {} <robot_ip> <robot_port>".format(sys.argv[0]))
        sys.exit(1)
    
    robot_ip = sys.argv[1]
    robot_port = int(sys.argv[2])
    
    print("=== Authentication Performance Benchmark ===\n")
    
    benchmark = AuthBenchmark(robot_ip, robot_port)
    
    # Measure handshake latency
    print("Measuring authentication handshake latency (100 trials)...")
    latencies = benchmark.measure_handshake_latency(100)
    
    if latencies:
        print(f"Handshake Latency:")
        print(f"  Mean: {statistics.mean(latencies):.3f} ms")
        print(f"  Median: {statistics.median(latencies):.3f} ms")
        print(f"  Min: {min(latencies):.3f} ms")
        print(f"  Max: {max(latencies):.3f} ms")
        print(f"  Std Dev: {stdev(latencies):.3f} ms")
        print(f"  P95: {sorted(latencies)[int(len(latencies) * 0.95)]:.3f} ms")
        print(f"  P99: {sorted(latencies)[int(len(latencies) * 0.99)]:.3f} ms")
    else:
        print("No successful handshakes measured")
    
    print("\nMeasuring cryptographic operation times (1000 trials)...")
    keygen_times, ecdh_times, hkdf_times = benchmark.measure_crypto_operations(1000)
    
    print(f"\nKey Generation (ephemeral key pair):")
    print(f"  Mean: {statistics.mean(keygen_times):.3f} ms")
    print(f"  Median: {statistics.median(keygen_times):.3f} ms")
    print(f"  P95: {sorted(keygen_times)[int(len(keygen_times) * 0.95)]:.3f} ms")
    
    print(f"\nECDH (shared secret computation):")
    print(f"  Mean: {statistics.mean(ecdh_times):.3f} ms")
    print(f"  Median: {statistics.median(ecdh_times):.3f} ms")
    print(f"  P95: {sorted(ecdh_times)[int(len(ecdh_times) * 0.95)]:.3f} ms")
    
    print(f"\nHKDF (session key derivation):")
    print(f"  Mean: {statistics.mean(hkdf_times):.3f} ms")
    print(f"  Median: {statistics.median(hkdf_times):.3f} ms")
    print(f"  P95: {sorted(hkdf_times)[int(len(hkdf_times) * 0.95)]:.3f} ms")
    
    total_crypto = [k + e + h for k, e, h in zip(keygen_times, ecdh_times, hkdf_times)]
    print(f"\nTotal Cryptographic Operations (keygen + ECDH + HKDF):")
    print(f"  Mean: {statistics.mean(total_crypto):.3f} ms")
    print(f"  Median: {statistics.median(total_crypto):.3f} ms")
    print(f"  P95: {sorted(total_crypto)[int(len(total_crypto) * 0.95)]:.3f} ms")

if __name__ == "__main__":
    main()

