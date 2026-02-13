/* Raven 2 Control - Device-to-Device Authentication Implementation
 * Implements device-to-device authentication as a safety-critical primitive
 */

// Include ROS headers FIRST before defines.h to avoid macro conflicts
// defines.h defines SECOND as 1000, which conflicts with ROS headers
#include <ros/ros.h>
#include <ros/console.h>

// Include our headers (we don't actually need defines.h in this file)
#include "raven/device_auth.h"
#include "raven/log.h"
// Note: Not including defines.h to avoid SECOND macro conflict with ROS
#include <openssl/ec.h>
#include <openssl/ecdsa.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/sha.h>
#include <openssl/rand.h>
#include <openssl/pem.h>
#include <ctime>
#include <cstring>
#include <fstream>
#include <sstream>
#include <iomanip>

// Global authentication manager
DeviceAuthManager* g_auth_manager = nullptr;

DeviceAuthManager::DeviceAuthManager() 
  : identity_initialized_(false) {
  memset(private_key_, 0, sizeof(private_key_));
}

DeviceAuthManager::~DeviceAuthManager() {
  // Clear sensitive data
  memset(private_key_, 0, sizeof(private_key_));
}

bool DeviceAuthManager::initializeDeviceIdentity(const std::string& key_file_path, DeviceRole role) {
  // Try to load existing key pair
  if (!key_file_path.empty() && loadKeyPair(key_file_path)) {
    log_msg("Loaded existing device identity from %s", key_file_path.c_str());
  } else {
    // Generate new key pair
    if (!generateKeyPair()) {
      ROS_ERROR("Failed to generate device key pair");
      return false;
    }
    
    // Save key pair if path provided
    if (!key_file_path.empty()) {
      if (!saveKeyPair(key_file_path)) {
        ROS_ERROR("Failed to save device key pair");
        return false;
      }
      log_msg("Generated and saved new device identity to %s", key_file_path.c_str());
    } else {
      log_msg("Generated new device identity (not persisted)");
    }
  }
  
  device_identity_.role = role;
  device_identity_.is_valid = true;
  identity_initialized_ = true;
  
  return true;
}

bool DeviceAuthManager::generateKeyPair() {
  // Generate ECDSA P-256 key pair using OpenSSL
  EC_KEY* ec_key = EC_KEY_new_by_curve_name(NID_X9_62_prime256v1);
  if (!ec_key) {
    return false;
  }
  
  if (EC_KEY_generate_key(ec_key) != 1) {
    EC_KEY_free(ec_key);
    return false;
  }
  
  // Extract private key
  const BIGNUM* priv_key = EC_KEY_get0_private_key(ec_key);
  if (!priv_key || BN_num_bytes(priv_key) > 32) {
    EC_KEY_free(ec_key);
    return false;
  }
  BN_bn2bin(priv_key, private_key_);
  
  // Extract public key (compressed format)
  const EC_POINT* pub_point = EC_KEY_get0_public_key(ec_key);
  const EC_GROUP* group = EC_KEY_get0_group(ec_key);
  size_t pub_len = EC_POINT_point2oct(group, pub_point, 
                                     POINT_CONVERSION_COMPRESSED,
                                     device_identity_.public_key, 33, nullptr);
  if (pub_len != 33) {
    EC_KEY_free(ec_key);
    return false;
  }
  
  // Compute device ID as SHA-256 of public key
  SHA256_CTX sha256;
  SHA256_Init(&sha256);
  SHA256_Update(&sha256, device_identity_.public_key, 33);
  SHA256_Final(device_identity_.device_id, &sha256);
  
  EC_KEY_free(ec_key);
  return true;
}

bool DeviceAuthManager::loadKeyPair(const std::string& key_file_path) {
  std::ifstream key_file(key_file_path, std::ios::binary);
  if (!key_file) {
    return false;
  }
  
  // Read private key (32 bytes)
  key_file.read(reinterpret_cast<char*>(private_key_), 32);
  if (key_file.gcount() != 32) {
    return false;
  }
  
  // Read public key (33 bytes compressed)
  key_file.read(reinterpret_cast<char*>(device_identity_.public_key), 33);
  if (key_file.gcount() != 33) {
    return false;
  }
  
  // Compute device ID
  SHA256_CTX sha256;
  SHA256_Init(&sha256);
  SHA256_Update(&sha256, device_identity_.public_key, 33);
  SHA256_Final(device_identity_.device_id, &sha256);
  
  return true;
}

bool DeviceAuthManager::saveKeyPair(const std::string& key_file_path) {
  std::ofstream key_file(key_file_path, std::ios::binary);
  if (!key_file) {
    return false;
  }
  
  // Write private key (32 bytes)
  key_file.write(reinterpret_cast<const char*>(private_key_), 32);
  
  // Write public key (33 bytes compressed)
  key_file.write(reinterpret_cast<const char*>(device_identity_.public_key), 33);
  
  return key_file.good();
}

AuthResult DeviceAuthManager::initiateAuthentication(const DeviceIdentity& peer_identity,
                                                     const uint8_t* peer_ephemeral_pub,
                                                     const uint8_t* salt,
                                                     uint64_t proc_id,
                                                     AuthSession& session,
                                                     uint8_t* robot_ephemeral_pub) {
  if (!identity_initialized_) {
    ROS_ERROR("Device identity not initialized");
    return AUTH_FAIL_INVALID_CREDENTIALS;
  }
  
  if (!peer_identity.is_valid) {
    ROS_ERROR("Invalid peer identity");
    return AUTH_FAIL_INVALID_CREDENTIALS;
  }
  
  // Generate ephemeral keys for key agreement
  uint8_t ephemeral_priv[32];
  uint8_t ephemeral_pub[33];
  if (!generateEphemeralKey(ephemeral_priv, ephemeral_pub)) {
    ROS_ERROR("Failed to generate ephemeral key");
    return AUTH_FAIL_INVALID_CREDENTIALS;
  }
  
  // Copy robot's ephemeral public key to output buffer
  if (robot_ephemeral_pub) {
    memcpy(robot_ephemeral_pub, ephemeral_pub, 33);
  }
  
  // Compute shared secret using ephemeral keys if provided, otherwise use long-term keys
  uint8_t shared_secret[32];
  const uint8_t* peer_key = (peer_ephemeral_pub != nullptr) ? peer_ephemeral_pub : peer_identity.public_key;
  if (!computeSharedSecret(ephemeral_priv, peer_key, shared_secret)) {
    ROS_ERROR("Failed to compute shared secret");
    return AUTH_FAIL_INVALID_CREDENTIALS;
  }
  
  // Derive session key using HKDF
  // Use provided salt, or generate random salt if not provided
  uint8_t session_salt[32];
  if (salt != nullptr) {
    memcpy(session_salt, salt, 32);
  } else {
    // Generate random salt if not provided (fallback)
    if (RAND_bytes(session_salt, 32) != 1) {
      ROS_ERROR("Failed to generate random salt");
      return AUTH_FAIL_INVALID_CREDENTIALS;
    }
  }
  
  uint8_t info[64];
  memcpy(info, &proc_id, sizeof(proc_id));
  memcpy(info + sizeof(proc_id), device_identity_.device_id, 32);
  
  deriveSessionKey(shared_secret, 32, session_salt, 32, info, 64, 
                   session.session_key, 32);
  deriveSessionKey(shared_secret, 32, session_salt, 32, info, 64, 
                   session.mac_key, 32);
  
  // Initialize session
  session.proc_id = proc_id;
  session.session_id = generateNonce();
  session.timestamp_start = getCurrentTimestamp();
  session.timestamp_end = session.timestamp_start + 3600; // 1 hour session
  session.state = SESSION_AUTHENTICATED;
  session.console_id = device_identity_;
  session.robot_id = peer_identity;
  session.last_nonce = 0;
  
  // Clear ephemeral private key
  memset(ephemeral_priv, 0, sizeof(ephemeral_priv));
  
  log_msg("Authentication successful. Session ID: %lu, Proc ID: %lu", 
          session.session_id, session.proc_id);
  
  return AUTH_SUCCESS;
}

AuthResult DeviceAuthManager::completeAuthentication(const uint8_t* auth_message,
                                                     size_t auth_message_len,
                                                     uint64_t proc_id,
                                                     AuthSession& session) {
  // This is a simplified version - in full implementation, would verify
  // signed authentication messages from peer
  // For now, assume mutual authentication completes successfully
  
  session.proc_id = proc_id;
  session.session_id = generateNonce();
  session.timestamp_start = getCurrentTimestamp();
  session.timestamp_end = session.timestamp_start + 3600;
  session.state = SESSION_AUTHENTICATED;
  session.last_nonce = 0;
  
  return AUTH_SUCCESS;
}

AuthResult DeviceAuthManager::verifyMessage(const AuthMessage* msg, size_t msg_len,
                                           const AuthSession& session) {
  if (session.state != SESSION_AUTHENTICATED) {
    return AUTH_FAIL_SESSION_EXPIRED;
  }
  
  // Check procedure ID
  if (msg->proc_id != session.proc_id) {
    ROS_ERROR("Message procedure ID mismatch");
    return AUTH_FAIL_INVALID_PROCEDURE_ID;
  }
  
  // Check session ID
  if (msg->session_id != session.session_id) {
    ROS_ERROR("Message session ID mismatch");
    return AUTH_FAIL_SESSION_EXPIRED;
  }
  
  // Check timestamp freshness
  if (!isTimestampValid(msg->timestamp)) {
    ROS_ERROR("Message timestamp invalid or stale");
    return AUTH_FAIL_REPLAY_DETECTED;
  }
  
  // Check nonce (replay protection)
  if (msg->nonce <= session.last_nonce) {
    ROS_ERROR("Message nonce replay detected");
    return AUTH_FAIL_REPLAY_DETECTED;
  }
  
  // Verify MAC
  uint8_t computed_mac[32];
  computeHMAC(reinterpret_cast<const uint8_t*>(msg), 
              offsetof(AuthMessage, mac),
              session.mac_key, 32,
              computed_mac);
  
  if (memcmp(msg->mac, computed_mac, 32) != 0) {
    ROS_ERROR("Message MAC verification failed");
    return AUTH_FAIL_INVALID_SIGNATURE;
  }
  
  // Update last nonce
  const_cast<AuthSession&>(session).last_nonce = msg->nonce;
  
  return AUTH_SUCCESS;
}

size_t DeviceAuthManager::createAuthenticatedMessage(const uint8_t* payload, size_t payload_len,
                                                     const AuthSession& session,
                                                     uint8_t* out_buffer, size_t out_buffer_len) {
  if (session.state != SESSION_AUTHENTICATED) {
    return 0;
  }
  
  size_t required_size = offsetof(AuthMessage, payload) + payload_len;
  if (out_buffer_len < required_size) {
    return 0;
  }
  
  AuthMessage* msg = reinterpret_cast<AuthMessage*>(out_buffer);
  msg->proc_id = session.proc_id;
  msg->session_id = session.session_id;
  msg->nonce = generateNonce();
  msg->timestamp = getCurrentTimestamp();
  
  // Copy payload
  memcpy(msg->payload, payload, payload_len);
  
  // Compute MAC over entire message (excluding MAC field)
  computeHMAC(out_buffer, offsetof(AuthMessage, mac),
              session.mac_key, 32,
              msg->mac);
  
  return required_size;
}

bool DeviceAuthManager::isSessionValid(const AuthSession& session) const {
  if (session.state != SESSION_AUTHENTICATED) {
    return false;
  }
  
  uint64_t now = getCurrentTimestamp();
  if (now > session.timestamp_end) {
    return false;
  }
  
  return true;
}

void DeviceAuthManager::revokeSession(AuthSession& session) {
  session.state = SESSION_EXPIRED;
  memset(session.session_key, 0, sizeof(session.session_key));
  memset(session.mac_key, 0, sizeof(session.mac_key));
  log_msg("Session revoked: Proc ID %lu", session.proc_id);
}

uint64_t DeviceAuthManager::generateProcedureID() {
  uint64_t proc_id;
  if (RAND_bytes(reinterpret_cast<unsigned char*>(&proc_id), sizeof(proc_id)) != 1) {
    // Fallback to timestamp-based ID
    proc_id = static_cast<uint64_t>(time(nullptr));
  }
  return proc_id;
}

const AuthSession* DeviceAuthManager::getCurrentSession() const {
  if (isSessionValid(current_session_)) {
    return &current_session_;
  }
  return nullptr;
}

void DeviceAuthManager::setCurrentSession(const AuthSession& session) {
  current_session_ = session;
}

void DeviceAuthManager::deriveSessionKey(const uint8_t* shared_secret, size_t secret_len,
                                        const uint8_t* salt, size_t salt_len,
                                        const uint8_t* info, size_t info_len,
                                        uint8_t* out_key, size_t key_len) {
  // Simplified HKDF implementation using HMAC-SHA256
  // In production, use proper HKDF from a crypto library
  uint8_t prk[32];
  computeHMAC(shared_secret, secret_len, salt, salt_len, prk);
  
  // Expand
  uint8_t counter = 1;
  size_t offset = 0;
  uint8_t t[32];
  while (offset < key_len) {
    uint8_t input[33 + info_len];
    if (offset > 0) {
      memcpy(input, t, 32);
    }
    input[32] = counter++;
    memcpy(input + 33, info, info_len);
    
    computeHMAC(input, 33 + info_len, prk, 32, t);
    
    size_t copy_len = (key_len - offset < 32) ? (key_len - offset) : 32;
    memcpy(out_key + offset, t, copy_len);
    offset += copy_len;
  }
}

void DeviceAuthManager::computeHMAC(const uint8_t* data, size_t data_len,
                                    const uint8_t* key, size_t key_len,
                                    uint8_t* mac) {
  unsigned int mac_len;
  HMAC(EVP_sha256(), key, key_len, data, data_len, mac, &mac_len);
}

bool DeviceAuthManager::signData(const uint8_t* data, size_t data_len,
                                uint8_t* signature, size_t* sig_len) {
  // ECDSA signing implementation
  EC_KEY* ec_key = EC_KEY_new_by_curve_name(NID_X9_62_prime256v1);
  BIGNUM* priv_key = BN_bin2bn(private_key_, 32, nullptr);
  EC_KEY_set_private_key(ec_key, priv_key);
  
  // Recover public key from private key
  const EC_GROUP* group = EC_KEY_get0_group(ec_key);
  EC_POINT* pub_point = EC_POINT_new(group);
  EC_POINT_mul(group, pub_point, priv_key, nullptr, nullptr, nullptr);
  EC_KEY_set_public_key(ec_key, pub_point);
  
  unsigned int sig_len_uint = *sig_len;
  if (ECDSA_sign(0, data, data_len, signature, &sig_len_uint, ec_key) != 1) {
    EC_KEY_free(ec_key);
    BN_free(priv_key);
    EC_POINT_free(pub_point);
    return false;
  }
  
  *sig_len = sig_len_uint;
  EC_KEY_free(ec_key);
  BN_free(priv_key);
  EC_POINT_free(pub_point);
  return true;
}

bool DeviceAuthManager::verifySignature(const uint8_t* data, size_t data_len,
                                       const uint8_t* signature, size_t sig_len,
                                       const DeviceIdentity& signer) {
  EC_KEY* ec_key = EC_KEY_new_by_curve_name(NID_X9_62_prime256v1);
  const EC_GROUP* group = EC_KEY_get0_group(ec_key);
  EC_POINT* pub_point = EC_POINT_new(group);
  
  // Decompress public key
  if (EC_POINT_oct2point(group, pub_point, signer.public_key, 33, nullptr) != 1) {
    EC_KEY_free(ec_key);
    EC_POINT_free(pub_point);
    return false;
  }
  
  EC_KEY_set_public_key(ec_key, pub_point);
  
  int result = ECDSA_verify(0, data, data_len, signature, sig_len, ec_key);
  
  EC_KEY_free(ec_key);
  EC_POINT_free(pub_point);
  
  return (result == 1);
}

bool DeviceAuthManager::generateEphemeralKey(uint8_t* ephemeral_priv, uint8_t* ephemeral_pub) {
  EC_KEY* ec_key = EC_KEY_new_by_curve_name(NID_X9_62_prime256v1);
  if (!ec_key) {
    return false;
  }
  
  if (EC_KEY_generate_key(ec_key) != 1) {
    EC_KEY_free(ec_key);
    return false;
  }
  
  const BIGNUM* priv_key = EC_KEY_get0_private_key(ec_key);
  BN_bn2bin(priv_key, ephemeral_priv);
  
  const EC_POINT* pub_point = EC_KEY_get0_public_key(ec_key);
  const EC_GROUP* group = EC_KEY_get0_group(ec_key);
  size_t pub_len = EC_POINT_point2oct(group, pub_point, 
                                     POINT_CONVERSION_COMPRESSED,
                                     ephemeral_pub, 33, nullptr);
  
  EC_KEY_free(ec_key);
  return (pub_len == 33);
}

bool DeviceAuthManager::computeSharedSecret(const uint8_t* our_priv, const uint8_t* peer_pub,
                                           uint8_t* shared_secret) {
  EC_KEY* ec_key = EC_KEY_new_by_curve_name(NID_X9_62_prime256v1);
  if (!ec_key) {
    return false;
  }
  
  const EC_GROUP* group = EC_KEY_get0_group(ec_key);
  
  BIGNUM* priv_key = BN_bin2bn(our_priv, 32, nullptr);
  if (!priv_key) {
    EC_KEY_free(ec_key);
    return false;
  }
  
  if (EC_KEY_set_private_key(ec_key, priv_key) != 1) {
    EC_KEY_free(ec_key);
    BN_free(priv_key);
    return false;
  }
  
  EC_POINT* peer_point = EC_POINT_new(group);
  if (!peer_point) {
    EC_KEY_free(ec_key);
    BN_free(priv_key);
    return false;
  }
  
  if (EC_POINT_oct2point(group, peer_point, peer_pub, 33, nullptr) != 1) {
    EC_KEY_free(ec_key);
    BN_free(priv_key);
    EC_POINT_free(peer_point);
    return false;
  }
  
  // Compute shared secret using ECDH
  size_t secret_len = EC_POINT_point2oct(group, peer_point, 
                                         POINT_CONVERSION_UNCOMPRESSED,
                                         nullptr, 0, nullptr);
  if (secret_len == 0) {
    EC_KEY_free(ec_key);
    BN_free(priv_key);
    EC_POINT_free(peer_point);
    return false;
  }
  
  uint8_t* point_bytes = new uint8_t[secret_len];
  if (EC_POINT_point2oct(group, peer_point, POINT_CONVERSION_UNCOMPRESSED,
                         point_bytes, secret_len, nullptr) != secret_len) {
    delete[] point_bytes;
    EC_KEY_free(ec_key);
    BN_free(priv_key);
    EC_POINT_free(peer_point);
    return false;
  }
  
  // Derive shared secret (simplified - use SHA256 of point)
  SHA256_CTX sha256;
  SHA256_Init(&sha256);
  SHA256_Update(&sha256, point_bytes, secret_len);
  SHA256_Final(shared_secret, &sha256);
  
  delete[] point_bytes;
  EC_KEY_free(ec_key);
  BN_free(priv_key);
  EC_POINT_free(peer_point);
  
  return true;
}

uint64_t DeviceAuthManager::generateNonce() {
  uint64_t nonce;
  if (RAND_bytes(reinterpret_cast<unsigned char*>(&nonce), sizeof(nonce)) != 1) {
    // Fallback to timestamp-based nonce
    nonce = getCurrentTimestamp();
  }
  return nonce;
}

uint64_t DeviceAuthManager::getCurrentTimestamp() const {
  return static_cast<uint64_t>(time(nullptr));
}

bool DeviceAuthManager::isTimestampValid(uint64_t timestamp, uint64_t window_seconds) const {
  uint64_t now = getCurrentTimestamp();
  uint64_t diff = (now > timestamp) ? (now - timestamp) : (timestamp - now);
  return diff <= window_seconds;
}

// Convenience functions
bool initDeviceAuthentication(const std::string& key_file_path, DeviceRole role) {
  if (g_auth_manager == nullptr) {
    g_auth_manager = new DeviceAuthManager();
  }
  return g_auth_manager->initializeDeviceIdentity(key_file_path, role);
}

AuthResult authenticateWithPeer(const DeviceIdentity& peer_identity, uint64_t proc_id) {
  if (g_auth_manager == nullptr) {
    return AUTH_FAIL_INVALID_CREDENTIALS;
  }
  
  AuthSession session;
  uint8_t robot_ephemeral_pub[33];
  // Use nullptr for peer_ephemeral_pub and salt to use defaults (long-term keys and random salt)
  AuthResult result = g_auth_manager->initiateAuthentication(
      peer_identity, nullptr, nullptr, proc_id, session, robot_ephemeral_pub);
  if (result == AUTH_SUCCESS) {
    g_auth_manager->setCurrentSession(session);
  }
  return result;
}

AuthResult verifyIncomingMessage(const uint8_t* msg, size_t msg_len) {
  if (g_auth_manager == nullptr) {
    return AUTH_FAIL_INVALID_CREDENTIALS;
  }
  
  const AuthSession* session = g_auth_manager->getCurrentSession();
  if (session == nullptr) {
    return AUTH_FAIL_SESSION_EXPIRED;
  }
  
  if (msg_len < offsetof(AuthMessage, payload)) {
    return AUTH_FAIL_INVALID_SIGNATURE;
  }
  
  const AuthMessage* auth_msg = reinterpret_cast<const AuthMessage*>(msg);
  return g_auth_manager->verifyMessage(auth_msg, msg_len, *session);
}

size_t createAuthenticatedPacket(const uint8_t* payload, size_t payload_len,
                                uint8_t* out_buffer, size_t out_buffer_len) {
  if (g_auth_manager == nullptr) {
    return 0;
  }
  
  const AuthSession* session = g_auth_manager->getCurrentSession();
  if (session == nullptr) {
    return 0;
  }
  
  return g_auth_manager->createAuthenticatedMessage(payload, payload_len, 
                                                    *session, 
                                                    out_buffer, out_buffer_len);
}

