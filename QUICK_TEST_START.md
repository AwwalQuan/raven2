# Quick Start: Testing Authentication

## Answer: Yes, Dockerization Works!

Docker is an excellent way to test the authentication implementation because:
- ✅ Isolated environment (doesn't affect host system)
- ✅ Easy to set up multiple devices (robot + console)
- ✅ Reproducible test conditions
- ✅ Can be integrated into CI/CD pipelines

## Three Ways to Test

### 1. Quick Manual Test (No Docker)

```bash
# 1. Start robot controller
cd /home/ubuntu/raven2
source devel/setup.bash
rosrun raven_2 r2_control

# 2. In another terminal, send unauthenticated packet
./test/send_unauthenticated_packet.sh

# 3. Check robot logs - should see:
#    - "Authentication failure"
#    - "triggering E-STOP"
#    - System enters E-STOP runlevel
```

### 2. Docker Test (Recommended)

```bash
# 1. Build containers
cd /home/ubuntu/raven2
docker compose -f docker/docker-compose.yml build

# 2. Run test
docker compose -f docker/docker-compose.yml up

# 3. Watch logs
docker compose -f docker/docker-compose.yml logs -f robot
```

**What happens:**
- Robot container starts and initializes authentication
- Console container sends test packets
- Test runner executes automated tests
- All logs are visible in terminal

### 3. Automated Test Suite

```bash
# Run all tests
./test/run_all_tests.sh

# Run specific category
./test/run_all_tests.sh --category unit
./test/run_all_tests.sh --category integration
```

## What Gets Tested

✅ **Key Generation**: Devices can create cryptographic identities  
✅ **Session Management**: Sessions are created and validated  
✅ **Message Authentication**: Messages are authenticated  
✅ **Fail-Safe Behavior**: E-STOP triggered on failures  
✅ **Replay Protection**: Old packets are rejected  

## Expected Results

### Successful Test
```
✓ Key generation successful
✓ Session established
✓ Authenticated packets accepted
```

### Authentication Failure Test
```
✗ Authentication failure detected
→ E-STOP triggered
→ System enters safe state
→ Unauthenticated packets rejected
```

## Troubleshooting

**Docker not installed?**
```bash
sudo apt-get install docker.io docker-compose-plugin
```

**Permission denied?**
```bash
sudo chmod +x test/*.sh docker/*.sh
```

**Keys not found?**
```bash
sudo mkdir -p /etc/raven2
sudo chown $USER:$USER /etc/raven2
```

## Next Steps

1. **Try Docker test first** (easiest, most isolated)
2. **Check logs** to see authentication in action
3. **Modify test scripts** to test specific scenarios
4. **Read TESTING_GUIDE.md** for detailed procedures

## Files Created for Testing

- `test/run_key_tests.sh` - Test key generation
- `test/send_unauthenticated_packet.sh` - Test fail-safe
- `test/mock_console.py` - Mock console for testing
- `test/run_all_tests.sh` - Run all tests
- `docker/docker-compose.yml` - Docker setup
- `docker/Dockerfile.robot` - Robot container
- `docker/Dockerfile.console` - Console container

All test files are executable and ready to use!

