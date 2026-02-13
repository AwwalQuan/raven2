# Docker Testing Guide

Docker provides an isolated environment for testing the authentication implementation without affecting your host system.

## Quick Start

### Prerequisites

```bash
# Install Docker (Compose V2 is included in Docker Desktop and newer Docker Engine)
sudo apt-get update
sudo apt-get install -y docker.io docker compose-plugin

# Add user to docker group (optional, to run without sudo)
sudo usermod -aG docker $USER
# Log out and back in for group change to take effect
```

### Build and Run

```bash
cd /home/ubuntu/raven2

# Build containers
docker compose -f docker/docker-compose.yml build

# Run all services (robot + console + tests)
docker compose -f docker/docker-compose.yml up

# Or run in background
docker compose -f docker/docker-compose.yml up -d
```

### View Logs

```bash
# All logs
docker compose -f docker/docker-compose.yml logs

# Robot logs only
docker compose -f docker/docker-compose.yml logs robot

# Console logs only
docker compose -f docker/docker-compose.yml logs console

# Follow logs in real-time
docker compose -f docker/docker-compose.yml logs -f robot
```

### Stop Containers

```bash
# Stop and remove containers
docker compose -f docker/docker-compose.yml down

# Stop and remove containers + volumes (removes keys)
docker compose -f docker/docker-compose.yml down -v
```

## Test Scenarios

### 1. Basic Authentication Test

```bash
# Start robot controller
docker compose -f docker/docker-compose.yml up robot

# In another terminal, send unauthenticated packet
docker compose -f docker/docker-compose.yml run --rm console \
  python3 /console/test/mock_console.py robot 36000 unauthenticated
```

**Expected**: Robot should log authentication failure and trigger E-STOP.

### 2. Isolated Testing

```bash
# Run complete test suite in isolated environment
docker compose -f docker/docker-compose.yml up test_runner

# Check test results
docker compose -f docker/docker-compose.yml logs test_runner
```

### 3. Interactive Testing

```bash
# Start robot in one terminal
docker compose -f docker/docker-compose.yml up robot

# In another terminal, run interactive console
docker compose -f docker/docker-compose.yml run --rm -it console bash

# Inside container, run tests
python3 /console/test/mock_console.py robot 36000 unauthenticated
```

## Docker Architecture

```
┌─────────────────────────────────────────┐
│         Docker Network (bridge)          │
│                                          │
│  ┌──────────────┐      ┌─────────────┐ │
│  │   Robot      │◄─────►│   Console   │ │
│  │  Container   │  UDP  │  Container  │ │
│  │  Port 36000  │       │             │ │
│  └──────────────┘       └─────────────┘ │
│         │                      │        │
│         └──────────┬───────────┘        │
│                    │                    │
│            ┌──────────────┐             │
│            │ Test Runner  │             │
│            │  Container   │             │
│            └──────────────┘             │
└─────────────────────────────────────────┘
```

## Container Details

### Robot Controller Container

- **Image**: Built from `docker/Dockerfile.robot`
- **Ports**: 36000/udp (exposed to host)
- **Volumes**:
  - Source code: `/catkin_ws/src/raven_2`
  - Device keys: `/etc/raven2` (persistent volume)
- **Environment**: ROS Noetic, OpenSSL

### Console Container

- **Image**: Built from `docker/Dockerfile.console`
- **Purpose**: Mock console for testing
- **Tools**: Python 3, OpenSSL, test scripts
- **Volumes**: Test scripts, console keys

### Test Runner Container

- **Image**: Same as console
- **Purpose**: Automated test execution
- **Behavior**: Runs after robot and console are ready

## Volume Management

### Persistent Keys

Keys are stored in Docker volumes:
- `robot_keys`: Robot controller keys
- `console_keys`: Console keys

### Backup Keys

```bash
# Backup robot keys
docker run --rm -v raven2_robot_keys:/data -v $(pwd):/backup \
  ubuntu tar czf /backup/robot_keys_backup.tar.gz -C /data .

# Restore robot keys
docker run --rm -v raven2_robot_keys:/data -v $(pwd):/backup \
  ubuntu tar xzf /backup/robot_keys_backup.tar.gz -C /data
```

## Troubleshooting

### Container Won't Start

```bash
# Check logs
docker compose -f docker/docker-compose.yml logs

# Check container status
docker compose -f docker/docker-compose.yml ps

# Rebuild containers
docker compose -f docker/docker-compose.yml build --no-cache
```

### Permission Issues

```bash
# Fix key directory permissions
docker compose -f docker/docker-compose.yml run --rm robot \
  chmod 755 /etc/raven2
```

### Network Issues

```bash
# Test connectivity between containers
docker compose -f docker/docker-compose.yml run --rm console \
  ping -c 3 robot

# Check port binding
docker compose -f docker/docker-compose.yml run --rm console \
  nc -zv robot 36000
```

### Clean Start

```bash
# Remove everything and start fresh
docker compose -f docker/docker-compose.yml down -v
docker compose -f docker/docker-compose.yml build --no-cache
docker compose -f docker/docker-compose.yml up
```

## Performance Testing

### Measure Latency

```bash
# Run latency test in container
docker compose -f docker/docker-compose.yml run --rm console \
  python3 /console/test/measure_latency.py robot 36000
```

### Load Testing

```bash
# Send multiple packets
docker compose -f docker/docker-compose.yml run --rm console \
  python3 /console/test/load_test.py robot 36000 --count 1000
```

## Integration with CI/CD

### GitHub Actions Example

```yaml
name: Test Authentication
on: [push, pull_request]
jobs:
  test:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v2
      - name: Build and test
        run: |
          docker compose -f docker/docker-compose.yml build
          docker compose -f docker/docker-compose.yml up --abort-on-container-exit
```

## Advantages of Docker Testing

1. **Isolation**: Tests don't affect host system
2. **Reproducibility**: Same environment every time
3. **Clean State**: Fresh containers for each test run
4. **Multi-Device**: Easy to test multiple devices
5. **CI/CD Ready**: Can be integrated into pipelines

## Limitations

1. **Hardware Access**: Cannot access USB devices (for real robot hardware)
2. **Real-time**: May not meet strict real-time requirements
3. **Network**: Docker networking may add latency

## Next Steps

1. Build containers: `docker compose build`
2. Run basic test: `docker compose up`
3. Check logs: `docker compose logs`
4. Run specific test: See test scenarios above

