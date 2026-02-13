#!/bin/bash
# Run all authentication tests

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

# Parse arguments
VERBOSE=false
CATEGORY="all"

while [[ $# -gt 0 ]]; do
    case $1 in
        --verbose|-v)
            VERBOSE=true
            shift
            ;;
        --category|-c)
            CATEGORY="$2"
            shift 2
            ;;
        *)
            echo "Unknown option: $1"
            echo "Usage: $0 [--verbose] [--category <category>]"
            echo "  Categories: unit, integration, system, all"
            exit 1
            ;;
    esac
done

echo "=== Running Authentication Tests ==="
echo "Category: $CATEGORY"
echo "Verbose: $VERBOSE"
echo ""

# Test results
PASSED=0
FAILED=0

run_test() {
    local test_name="$1"
    local test_script="$2"
    
    echo "Running: $test_name..."
    
    if [ "$VERBOSE" = true ]; then
        bash "$test_script" 2>&1 | tee /tmp/test_output.log
    else
        bash "$test_script" > /tmp/test_output.log 2>&1
    fi
    
    if [ $? -eq 0 ]; then
        echo "  ✓ PASSED: $test_name"
        ((PASSED++))
    else
        echo "  ✗ FAILED: $test_name"
        if [ "$VERBOSE" = false ]; then
            echo "    Output:"
            tail -5 /tmp/test_output.log | sed 's/^/      /'
        fi
        ((FAILED++))
    fi
    echo ""
}

# Unit tests
if [ "$CATEGORY" = "unit" ] || [ "$CATEGORY" = "all" ]; then
    echo "=== Unit Tests ==="
    
    if [ -f "$SCRIPT_DIR/run_key_tests.sh" ]; then
        run_test "Key Generation" "$SCRIPT_DIR/run_key_tests.sh"
    fi
fi

# Integration tests
if [ "$CATEGORY" = "integration" ] || [ "$CATEGORY" = "all" ]; then
    echo "=== Integration Tests ==="
    
    # Check if robot is running
    if pgrep -f "r2_control" > /dev/null; then
        echo "Robot controller detected, running integration tests..."
        
        if [ -f "$SCRIPT_DIR/send_unauthenticated_packet.sh" ]; then
            run_test "Unauthenticated Packet Rejection" "$SCRIPT_DIR/send_unauthenticated_packet.sh"
        fi
    else
        echo "  ⚠ SKIPPED: Robot controller not running"
        echo "    Start robot controller to run integration tests"
    fi
fi

# System tests
if [ "$CATEGORY" = "system" ] || [ "$CATEGORY" = "all" ]; then
    echo "=== System Tests ==="
    echo "  System tests require full robot setup"
    echo "  See TESTING_GUIDE.md for manual testing procedures"
fi

# Summary
echo "=== Test Summary ==="
echo "Passed: $PASSED"
echo "Failed: $FAILED"
echo ""

if [ $FAILED -eq 0 ]; then
    echo "✓ All tests passed!"
    exit 0
else
    echo "✗ Some tests failed"
    exit 1
fi

