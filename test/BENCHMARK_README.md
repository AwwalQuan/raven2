# Authentication Performance Benchmark

This directory contains tools for measuring the performance of the device-to-device authentication implementation on the Raven II robot.

## Overview

The benchmark suite measures:
- **Authentication handshake latency**: End-to-end time for the complete authentication handshake
- **Cryptographic operation timing**: Individual timing for key generation, ECDH, and HKDF operations
- **Per-packet authentication overhead**: Time added to each packet processing cycle

## Prerequisites

- Docker and Docker Compose (V2) installed
- Python 3.8+ with the following packages:
  - `cryptography` (for ECDSA/ECDH operations)
  - `statistics` (standard library, Python 3.4+)

## Running the Benchmark

### Option 1: Using Docker Compose (Recommended)

The easiest way to run the benchmark is using the provided Docker setup:

```bash
cd /path/to/raven2
docker compose -f docker/docker-compose.yml up robot benchmark
```

This will:
1. Start the robot controller in test mode
2. Wait for it to be ready
3. Run the benchmark script automatically
4. Display results in the benchmark container output

### Option 2: Manual Execution

If you have a robot controller already running:

```bash
# From the test directory
./run_benchmarks.sh <robot_ip> <robot_port>
```

Or directly with Python:

```bash
python3 benchmark_auth.py <robot_ip> <robot_port>
```

**Example:**
```bash
python3 benchmark_auth.py 127.0.0.1 36000
python3 benchmark_auth.py robot 36000  # If using Docker network
```

## Benchmark Details

### Authentication Handshake Latency

Measures the complete round-trip time for authentication:
1. Console sends `AuthInitRequest` (with public key, ephemeral key, proc_id, salt)
2. Robot processes request and sends `AuthInitResponse` (with robot public key, ephemeral key)
3. Both parties compute session keys

**Configuration:**
- Number of trials: 100 (configurable in script)
- Measurement: Time from request send to response receive

**Output includes:**
- Mean, median, min, max latency
- Standard deviation
- 95th and 99th percentiles

### Cryptographic Operation Timing

Measures individual cryptographic primitives:
- **Ephemeral Key Generation**: ECDSA P-256 key pair generation
- **ECDH**: Shared secret computation from ephemeral keys
- **HKDF**: Session key derivation using HMAC-SHA256

**Configuration:**
- Number of trials: 1000 per operation (configurable in script)
- Measurement: Pure computational time (no network overhead)

**Output includes:**
- Mean, median, and 95th percentile for each operation
- Total time for complete cryptographic handshake

### Per-Packet Authentication Overhead

The robot controller automatically logs authentication check timing during normal operation. The check is logged every 100 packets to avoid measurement overhead.

**To collect this data:**
1. Start the robot controller with authentication enabled
2. Send authenticated packets at control loop frequency (1 kHz)
3. Check robot logs for "Auth check time" messages

**Example log output:**
```
[INFO] Auth check time: 0.847 microseconds
```

## Interpreting Results

### Handshake Latency

- **Typical values**: 2-5 ms in local network environments
- **Network vs. computation**: Most latency is network transmission time
- **Acceptable range**: <10 ms is acceptable for one-time session establishment

### Cryptographic Operations

- **Key generation**: ~0.3-0.4 ms per ephemeral key pair
- **ECDH**: ~0.3 ms for shared secret computation
- **HKDF**: ~0.15 ms for session key derivation
- **Total**: ~0.8 ms for complete cryptographic handshake

### Per-Packet Overhead

- **Target**: <1 microsecond per packet
- **Impact**: At 1 kHz control frequency (1 ms cycle), <0.1% overhead
- **Acceptable**: Any value <10 microseconds is acceptable

## Troubleshooting

### "Timeout waiting for AuthInitResponse"

**Possible causes:**
- Robot controller not running
- Network connectivity issues
- Robot controller not listening on expected port
- Authentication initialization failed on robot

**Solutions:**
1. Verify robot is running: `docker compose ps`
2. Check robot logs for authentication initialization messages
3. Verify network connectivity: `ping <robot_ip>`
4. Check port is open: `nc -zv <robot_ip> <robot_port>`

### "No successful handshakes measured"

**Possible causes:**
- All handshake attempts timed out
- Robot rejecting authentication requests
- Network issues preventing packet delivery

**Solutions:**
1. Check robot logs for authentication errors
2. Verify robot has valid device keys: Check `/etc/raven2/robot_keys.bin` exists
3. Increase timeout in benchmark script if network is slow
4. Run with verbose logging to see detailed error messages

### Benchmark script fails to start

**Possible causes:**
- Missing Python dependencies
- Incorrect Python version
- Script permissions

**Solutions:**
1. Install dependencies: `pip3 install cryptography`
2. Verify Python version: `python3 --version` (should be 3.8+)
3. Make script executable: `chmod +x benchmark_auth.py`

## Customization

### Changing Number of Trials

Edit `benchmark_auth.py`:

```python
# For handshake latency
latencies = benchmark.measure_handshake_latency(100)  # Change 100 to desired number

# For cryptographic operations
keygen_times, ecdh_times, hkdf_times = benchmark.measure_crypto_operations(1000)  # Change 1000
```

### Adjusting Timeout

Edit `benchmark_auth.py`:

```python
self.sock.settimeout(5.0)  # Change timeout in seconds
```

### Collecting Per-Packet Measurements

To collect per-packet authentication overhead data:

1. Enable timing in `network_layer.cpp` (already enabled)
2. Run robot controller with authentication
3. Send authenticated packets continuously
4. Extract timing data from logs:

```bash
docker compose logs robot | grep "Auth check time" | awk '{print $NF}' | sed 's/microseconds//' > auth_overhead.txt
```

## Output Format

The benchmark produces output in the following format:

```
=== Authentication Performance Benchmark ===

Measuring authentication handshake latency (100 trials)...
Handshake Latency:
  Mean: 2.105 ms
  Median: 1.869 ms
  Min: 0.549 ms
  Max: 7.678 ms
  Std Dev: 1.264 ms
  P95: 4.086 ms
  P99: 7.678 ms

Measuring cryptographic operation times (1000 trials)...

Key Generation (ephemeral key pair):
  Mean: 0.342 ms
  Median: 0.331 ms
  P95: 0.412 ms

ECDH (shared secret computation):
  Mean: 0.287 ms
  Median: 0.279 ms
  P95: 0.351 ms

HKDF (session key derivation):
  Mean: 0.156 ms
  Median: 0.152 ms
  P95: 0.189 ms

Total Cryptographic Operations (keygen + ECDH + HKDF):
  Mean: 0.785 ms
  Median: 0.762 ms
  P95: 0.952 ms
```

## Integration with Paper

The benchmark results are used in Section 6.4 (Evaluation) of the paper. The measured values are reported in Tables 1 and 2, showing:

- Table 1: Authentication Handshake Latency statistics
- Table 2: Cryptographic Operation Timing breakdown

These measurements validate that authentication can be integrated into real-time control loops with acceptable overhead.

## Files

- `benchmark_auth.py`: Main benchmark script
- `run_benchmarks.sh`: Wrapper script for Docker environments
- `BENCHMARK_README.md`: This file

## See Also

- `mock_console.py`: Test console implementation used by benchmarks
- `test_authenticated_session.sh`: Functional authentication tests
- `IMPLEMENTATION_SUMMARY.md`: Overview of authentication implementation

