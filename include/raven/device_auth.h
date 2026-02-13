/* Raven 2 Control - Device-to-Device Authentication Module
 * Implements device-to-device authentication as a safety-critical primitive
 * Based on: Device-to-Device Authentication as a Safety-Critical Primitive in Telesurgery Systems
 */

#ifndef DEVICE_AUTH_H
#define DEVICE_AUTH_H

#include <cstdint>
#include <cstring>
#include <string>

// Device roles as defined in the paper
enum DeviceRole {
  ROLE_CONSOLE = 0x01,      // Surgeon console
  ROLE_ROBOT_CONTROLLER = 0x02,  // Robot controller
  ROLE_ARM = 0x04,          // Robotic arm
  ROLE_VIDEO = 0x08         // Video subsystem
};

// Session states
enum SessionState {
  SESSION_INVALID = 0,
  SESSION_INITIATING,       // Authentication in progress
  SESSION_AUTHENTICATED,    // Fully authenticated and active
  SESSION_EXPIRED,          // Session expired or revoked
  SESSION_FAILED            // Authentication failed
};

// Authentication result codes
enum AuthResult {
  AUTH_SUCCESS = 0,
  AUTH_FAIL_INVALID_CREDENTIALS,
  AUTH_FAIL_INVALID_SIGNATURE,
  AUTH_FAIL_SESSION_EXPIRED,
  AUTH_FAIL_REPLAY_DETECTED,
  AUTH_FAIL_INVALID_PROCEDURE_ID,
  AUTH_FAIL_DEVICE_NOT_AUTHORIZED
};

// Device identity structure
struct DeviceIdentity {
  uint8_t device_id[32];      // Public key (SHA-256 of public key)
  uint8_t public_key[64];     // ECDSA P-256 public key (compressed format)
  DeviceRole role;             // Device role(s)
  bool is_valid;
  
  DeviceIdentity() : role(ROLE_CONSOLE), is_valid(false) {
    memset(device_id, 0, sizeof(device_id));
    memset(public_key, 0, sizeof(public_key));
  }
};

// Procedure-scoped session structure
struct AuthSession {
  uint64_t proc_id;           // Unique procedure identifier
  uint64_t session_id;         // Unique session identifier
  uint64_t timestamp_start;    // Session start time
  uint64_t timestamp_end;      // Session expiration time
  uint8_t session_key[32];     // Derived session key (AES-256)
  uint8_t mac_key[32];         // MAC key for message authentication
  SessionState state;          // Current session state
  DeviceIdentity console_id;   // Console device identity
  DeviceIdentity robot_id;     // Robot controller identity
  uint64_t last_nonce;         // Last used nonce for replay protection
  
  AuthSession() : proc_id(0), session_id(0), timestamp_start(0), 
                  timestamp_end(0), state(SESSION_INVALID), last_nonce(0) {
    memset(session_key, 0, sizeof(session_key));
    memset(mac_key, 0, sizeof(mac_key));
  }
};

// Message authentication structure
struct AuthMessage {
  uint64_t proc_id;           // Procedure ID
  uint64_t session_id;         // Session ID
  uint64_t nonce;              // Freshness nonce
  uint64_t timestamp;          // Message timestamp
  uint8_t mac[32];             // Message authentication code (HMAC-SHA256)
  uint8_t payload[0];          // Variable-length payload
};

// Forward declarations
class DeviceAuthManager;

// Device Authentication Manager class
class DeviceAuthManager {
public:
  DeviceAuthManager();
  ~DeviceAuthManager();
  
  // Initialize device identity (load or generate keys)
  // Returns true on success
  bool initializeDeviceIdentity(const std::string& key_file_path, DeviceRole role);
  
  // Get current device identity
  const DeviceIdentity& getDeviceIdentity() const { return device_identity_; }
  
  // Initiate mutual authentication with peer device
  // peer_ephemeral_pub: peer's ephemeral public key (33 bytes, can be nullptr for simplified mode)
  // salt: salt for key derivation (32 bytes, can be nullptr to generate random salt)
  // robot_ephemeral_pub: output buffer for robot's ephemeral public key (33 bytes)
  // Returns AUTH_SUCCESS on successful authentication
  AuthResult initiateAuthentication(const DeviceIdentity& peer_identity, 
                                    const uint8_t* peer_ephemeral_pub,
                                    const uint8_t* salt,
                                    uint64_t proc_id,
                                    AuthSession& session,
                                    uint8_t* robot_ephemeral_pub);
  
  // Complete authentication handshake (called by peer)
  AuthResult completeAuthentication(const uint8_t* auth_message, 
                                    size_t auth_message_len,
                                    uint64_t proc_id,
                                    AuthSession& session);
  
  // Verify message authenticity and freshness
  AuthResult verifyMessage(const AuthMessage* msg, size_t msg_len, 
                          const AuthSession& session);
  
  // Generate authenticated message (adds MAC)
  // Returns size of authenticated message, or 0 on error
  size_t createAuthenticatedMessage(const uint8_t* payload, size_t payload_len,
                                    const AuthSession& session,
                                    uint8_t* out_buffer, size_t out_buffer_len);
  
  // Check if session is valid and active
  bool isSessionValid(const AuthSession& session) const;
  
  // Revoke session (fail-safe behavior)
  void revokeSession(AuthSession& session);
  
  // Generate procedure ID (should be unique per procedure)
  static uint64_t generateProcedureID();
  
  // Get current session (if any)
  const AuthSession* getCurrentSession() const;
  
  // Set current session (for convenience functions)
  void setCurrentSession(const AuthSession& session);
  
private:
  DeviceIdentity device_identity_;
  AuthSession current_session_;
  uint8_t private_key_[32];    // ECDSA P-256 private key (stored securely)
  bool identity_initialized_;
  
  // Cryptographic operations
  bool generateKeyPair();
  bool loadKeyPair(const std::string& key_file_path);
  bool saveKeyPair(const std::string& key_file_path);
  
  // Key derivation function (HKDF)
  void deriveSessionKey(const uint8_t* shared_secret, size_t secret_len,
                       const uint8_t* salt, size_t salt_len,
                       const uint8_t* info, size_t info_len,
                       uint8_t* out_key, size_t key_len);
  
  // HMAC-SHA256 computation
  void computeHMAC(const uint8_t* data, size_t data_len,
                   const uint8_t* key, size_t key_len,
                   uint8_t* mac);
  
  // ECDSA signature operations
  bool signData(const uint8_t* data, size_t data_len, uint8_t* signature, size_t* sig_len);
  bool verifySignature(const uint8_t* data, size_t data_len,
                      const uint8_t* signature, size_t sig_len,
                      const DeviceIdentity& signer);
  
  // Ephemeral key generation for key agreement
  bool generateEphemeralKey(uint8_t* ephemeral_priv, uint8_t* ephemeral_pub);
  bool computeSharedSecret(const uint8_t* our_priv, const uint8_t* peer_pub,
                          uint8_t* shared_secret);
  
  // Nonce generation
  uint64_t generateNonce();
  
  // Timestamp utilities
  uint64_t getCurrentTimestamp() const;
  bool isTimestampValid(uint64_t timestamp, uint64_t window_seconds = 5) const;
};

// Global authentication manager instance
extern DeviceAuthManager* g_auth_manager;

// Convenience functions for integration
bool initDeviceAuthentication(const std::string& key_file_path, DeviceRole role);
AuthResult authenticateWithPeer(const DeviceIdentity& peer_identity, uint64_t proc_id);
AuthResult verifyIncomingMessage(const uint8_t* msg, size_t msg_len);
size_t createAuthenticatedPacket(const uint8_t* payload, size_t payload_len,
                                uint8_t* out_buffer, size_t out_buffer_len);

#endif // DEVICE_AUTH_H

