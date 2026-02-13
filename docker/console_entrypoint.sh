#!/bin/bash
# Entrypoint script for console container

set -e

echo "=== Mock Console (Docker) ==="
echo "Waiting for robot controller..."

# Wait for robot to be ready (check if port is accessible)
max_attempts=30
attempt=0
while [ $attempt -lt $max_attempts ]; do
  if nc -z robot 36000 2>/dev/null; then
    echo "Robot controller is ready!"
    break
  fi
  attempt=$((attempt + 1))
  echo "Waiting for robot... ($attempt/$max_attempts)"
  sleep 1
done

if [ $attempt -eq $max_attempts ]; then
  echo "WARNING: Robot controller may not be ready, continuing anyway..."
fi

# Execute command
exec "$@"

