# Device-to-Device Authentication Implementation

This document describes the implementation of device-to-device authentication as a safety-critical primitive in the Raven 2 telesurgery system, based on the paper "Device-to-Device Authentication as a Safety-Critical Primitive in Telesurgery Systems."

## Overview

The authentication system provides:
- **Device Identity**: Each device has a unique cryptographic identity (ECDSA P-256 key pair)
- **Mutual Authentication**: Devices authenticate each other before establishing sessions
- **Procedure-Scoped Sessions**: Sessions are bound to specific surgical procedures
- **Message Authentication**: All messages are authenticated using HMAC-SHA256
- **Replay Protection**: Nonces and timestamps prevent replay attacks
- **Fail-Safe Behavior**: Authentication failures trigger E-STOP

## Architecture

### Components

1. **DeviceAuthManager** (`include/raven/device_auth.h`, `src/raven/device_auth.cpp`)
   - Manages device identities and cryptographic credentials
   - Handles mutual authentication and session establishment
   - Verifies message authenticity and freshness

2. **Network Layer Integration** (`src/raven/network_layer.cpp`)
   - Verifies authentication before processing incoming commands
   - Triggers fail-safe behavior on authentication failures

3. **State Machine Integration** (`src/raven/state_machine.cpp`)
   - Handles E-STOP transitions triggered by authentication failures

## Key Features

### Device Identity Model

Each device has:
- A private key (`sk_d`) stored securely (hardware-protected in production)
- A public key (`pk_d`) used as device identity (`ID_d`)
- A role (Console, Robot Controller, Arm, Video)

### Session Establishment

1. **Key Agreement**: Devices use ECDH (Elliptic Curve Diffie-Hellman) to establish a shared secret
2. **Key Derivation**: Session keys are derived using HKDF (HMAC-based Key Derivation Function)
3. **Session Scoping**: Sessions are bound to procedure IDs (`ProcID`)

### Message Authentication

All messages include:
- Procedure ID (`ProcID`)
- Session ID
- Nonce (for replay protection)
- Timestamp (for freshness)
- HMAC-SHA256 (Message Authentication Code)

### Fail-Safe Behavior

When authentication fails:
1. Current session is revoked
2. Software E-STOP is triggered
3. All incoming unauthenticated packets are rejected
4. System transitions to safe state (E-STOP runlevel)

## Usage

### Initialization

The authentication system is automatically initialized when the network layer starts. Device keys are loaded from `/etc/raven2/robot_keys.bin` (configurable).

### Configuration

1. **Generate Device Keys**:
   ```bash
   # Keys are automatically generated on first run if not present
   # Or use a key management system to provision keys
   ```

2. **Set Key File Path**:
   Modify `network_layer.cpp` to change the key file path:
   ```cpp
   std::string key_file = "/path/to/device_keys.bin";
   ```

3. **Device Roles**:
   - Robot Controller: `ROLE_ROBOT_CONTROLLER`
   - Console: `ROLE_CONSOLE` (for console-side implementation)

### Authentication Flow

1. **Device Initialization**:
   - Device loads or generates cryptographic keys
   - Device identity is established

2. **Session Establishment**:
   - Console initiates authentication with robot controller
   - Mutual authentication completes
   - Session keys are derived
   - Session is bound to procedure ID

3. **Message Exchange**:
   - All messages are authenticated using session MAC key
   - Nonces prevent replay attacks
   - Timestamps ensure freshness

4. **Session Termination**:
   - Sessions expire after configured time (default: 1 hour)
   - Authentication failures trigger immediate session revocation

## Implementation Status

### Completed
- ✅ Device identity management (key generation, storage)
- ✅ Session management (procedure-scoped sessions)
- ✅ Message authentication framework
- ✅ Fail-safe behavior (E-STOP on auth failures)
- ✅ Network layer integration

### Pending (for full implementation)
- ⏳ Complete mutual authentication handshake protocol
- ⏳ Authenticated message wrapping for `u_struct` packets
- ⏳ Console-side authentication implementation
- ⏳ Key provisioning and management system
- ⏳ Hardware security module (HSM) integration for key storage
- ⏳ Session rekeying during long procedures

## Security Considerations

1. **Key Storage**: In production, private keys should be stored in hardware security modules (HSM) or trusted platform modules (TPM)

2. **Key Management**: Implement a secure key provisioning system for device enrollment

3. **Session Lifetime**: Configure appropriate session lifetimes based on procedure duration

4. **Clock Synchronization**: Ensure devices have synchronized clocks for timestamp validation

5. **Nonce Management**: Implement proper nonce generation and tracking to prevent reuse

## Dependencies

- OpenSSL (for cryptographic operations)
- ROS (for logging and system integration)

## Building

The authentication module is automatically included when building the project. Ensure OpenSSL is installed:

```bash
sudo apt-get install libssl-dev
```

## Testing

To test the authentication system:

1. **Generate test keys** for robot controller
2. **Start robot controller** - authentication will initialize
3. **Send unauthenticated packets** - should trigger E-STOP
4. **Establish authenticated session** - packets should be accepted

## Future Work

1. Complete mutual authentication handshake
2. Implement authenticated packet format for `u_struct`
3. Add console-side authentication
4. Integrate with hardware security modules
5. Add comprehensive logging and audit trails
6. Implement session rekeying for long procedures

## References

- Paper: "Device-to-Device Authentication as a Safety-Critical Primitive in Telesurgery Systems"
- OpenSSL Documentation: https://www.openssl.org/docs/
- ECDSA: Elliptic Curve Digital Signature Algorithm
- HKDF: RFC 5869 - HMAC-based Extract-and-Expand Key Derivation Function

