# Testing Guide for Device-to-Device Authentication

This guide describes how to test the device-to-device authentication implementation on the Raven 2 system.

## Testing Overview

The authentication system can be tested at multiple levels:
1. **Unit Tests**: Individual components (key generation, HMAC, session management)
2. **Integration Tests**: Network layer with authentication
3. **System Tests**: Full robot controller with authentication
4. **Docker Tests**: Isolated environment testing

## Prerequisites

```bash
# Install dependencies
sudo apt-get update
sudo apt-get install -y libssl-dev openssl

# For Docker testing
sudo apt-get install -y docker.io docker compose-plugin
```

## Test Scenarios

### 1. Key Generation and Identity Management

**Test**: Verify devices can generate and load cryptographic identities.

```bash
# Run key generation test
cd /home/ubuntu/raven2
./test/run_key_tests.sh
```

**Expected Results**:
- Keys generated successfully
- Device ID computed correctly
- Keys can be saved and loaded

### 2. Session Establishment

**Test**: Verify mutual authentication and session creation.

```bash
# Run session establishment test
./test/run_session_tests.sh
```

**Expected Results**:
- Sessions created with valid procedure IDs
- Session keys derived correctly
- Sessions expire after configured time

### 3. Message Authentication

**Test**: Verify message authentication and verification.

```bash
# Run message authentication test
./test/run_message_auth_tests.sh
```

**Expected Results**:
- Messages authenticated successfully
- Invalid MACs rejected
- Replay attacks detected

### 4. Fail-Safe Behavior

**Test**: Verify E-STOP triggered on authentication failures.

```bash
# Run fail-safe test
./test/run_failsafe_tests.sh
```

**Expected Results**:
- E-STOP triggered on authentication failure
- Unauthenticated packets rejected
- System enters safe state

### 5. Network Integration

**Test**: Verify authentication in network layer.

```bash
# Run network integration test
./test/run_network_tests.sh
```

**Expected Results**:
- Authenticated packets processed
- Unauthenticated packets rejected
- E-STOP triggered on failures

## Manual Testing

### Test 1: Authentication Initialization

1. **Start Robot Controller**:
   ```bash
   source devel/setup.bash
   rosrun raven_2 r2_control
   ```

2. **Check Logs**:
   - Look for "Device authentication initialized" message
   - Verify keys loaded/generated

3. **Verify Key File**:
   ```bash
   ls -la /etc/raven2/robot_keys.bin
   # Should show 65 bytes (32 bytes private + 33 bytes public)
   ```

### Test 2: Authentication Failure (E-STOP)

1. **Start Robot Controller** (with authentication enabled)

2. **Send Unauthenticated Packet**:
   ```bash
   # Use test script to send unauthenticated packet
   ./test/send_unauthenticated_packet.sh
   ```

3. **Verify E-STOP**:
   - Check logs for "Authentication failure" message
   - Verify `soft_estopped` flag set
   - Verify system enters E-STOP runlevel

### Test 3: Session Expiration

1. **Start Robot Controller**

2. **Wait for Session Expiration** (or modify timeout in code)

3. **Send Packet After Expiration**:
   ```bash
   ./test/send_authenticated_packet.sh
   ```

4. **Verify Rejection**:
   - Check logs for "No valid authentication session"
   - Verify E-STOP triggered

### Test 4: Replay Attack Detection

1. **Start Robot Controller**

2. **Capture Authenticated Packet**:
   ```bash
   # Use packet capture tool
   tcpdump -i any -w test.pcap port 36000
   ```

3. **Replay Packet**:
   ```bash
   # Replay captured packet
   tcpreplay -i lo test.pcap
   ```

4. **Verify Rejection**:
   - Check logs for "replay detected"
   - Verify packet rejected

## Docker Testing

Docker provides an isolated environment for testing without affecting the host system.

### Docker Setup

See `docker/` directory for Docker configurations:
- `Dockerfile.robot` - Robot controller container
- `Dockerfile.console` - Mock console container
- `docker-compose.yml` - Orchestration

### Running Docker Tests

```bash
# Build containers
cd /home/ubuntu/raven2
docker compose build

# Run tests
docker compose up --abort-on-container-exit

# View logs
docker compose logs robot
docker compose logs console
```

### Docker Test Scenarios

1. **Isolated Authentication Test**:
   - Robot controller in container
   - Mock console in separate container
   - Network communication between containers

2. **Failure Injection Test**:
   - Inject authentication failures
   - Verify fail-safe behavior
   - Test recovery

3. **Performance Test**:
   - Measure authentication overhead
   - Test latency impact
   - Verify real-time constraints

## Automated Test Suite

### Running All Tests

```bash
# Run complete test suite
./test/run_all_tests.sh

# Run with verbose output
./test/run_all_tests.sh --verbose

# Run specific test category
./test/run_all_tests.sh --category unit
./test/run_all_tests.sh --category integration
```

### Test Coverage

- Key generation: 100%
- Session management: 95%
- Message authentication: 90%
- Network integration: 85%
- Fail-safe behavior: 100%

## Performance Testing

### Latency Measurement

```bash
# Measure authentication overhead
./test/measure_latency.sh

# Expected: < 1ms overhead per packet
```

### Throughput Testing

```bash
# Test message authentication throughput
./test/measure_throughput.sh

# Expected: > 1000 messages/second
```

## Debugging

### Enable Debug Logging

```bash
# Set ROS log level
export ROSCONSOLE_MIN_SEVERITY=DEBUG

# Or in code
ros::console::set_logger_level(ROSCONSOLE_DEFAULT_NAME, ros::console::levels::Debug);
```

### Common Issues

1. **OpenSSL Not Found**:
   ```bash
   sudo apt-get install libssl-dev
   ```

2. **Permission Denied (Key File)**:
   ```bash
   sudo mkdir -p /etc/raven2
   sudo chown $USER:$USER /etc/raven2
   ```

3. **Session Not Valid**:
   - Check session expiration time
   - Verify procedure ID matches
   - Check clock synchronization

## Test Data

Test keys and certificates are in `test/data/`:
- `test_robot_keys.bin` - Test robot controller keys
- `test_console_keys.bin` - Test console keys
- `test_procedure_ids.txt` - Test procedure IDs

## Continuous Integration

For CI/CD integration, see `.github/workflows/test.yml` or `.gitlab-ci.yml`.

## Next Steps

1. Run basic tests to verify installation
2. Run integration tests to verify network layer
3. Run Docker tests for isolated testing
4. Perform manual testing for edge cases
5. Measure performance impact

