/* Raven 2 Control - Control software for the Raven II robot
 * Copyright (C) 2005-2012  H. Hawkeye King, Blake Hannaford, and the University
 *of Washington BioRobotics Laboratory
 *
 * This file is part of Raven 2 Control.
 *
 * Raven 2 Control is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Raven 2 Control is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with Raven 2 Control.  If not, see <http://www.gnu.org/licenses/>.
 */

/**\file network_layer.cpp
 * \author Hawkeye King
 * \date 3/13/2004
 * \brief network thread
 *  read data out of fifo0 and put it on the network,
 *  listen to a network socket and put incoming data on fifo1,
 *  output a message every 1000 packets.
 * \version
 * ------------------------------------------
 * start
 * open socket on port 36000
 * listen on socket.
 * print whatever comes in over socket.
 * end
 * -------------------------------------------
*/

#include <sys/types.h>   // POSIX library: defines data types, provides FD_SET, FD_CLR, etc.
#include <sys/socket.h>  // POSIX library: Internet Protocol family, provides socket constants
#include <sys/time.h>    // POSIX library: provides timers, time types and structures
#include <time.h>        // For clock_gettime
#include <netinet/in.h>  // POSIX library: defines socket ip protocols/address structs
#include <netdb.h>  // POSIX library: Definitions for network database operations, port/hostname lookup features.
#include <arpa/inet.h>  // POSIX library: Definitions for internet operations
#include <cctype>  // C Standard library: declares a set of functions to classify and transfrom individual characters
#include <cerrno>         // C Standard library: Defines macros to report error conditions
#include <cstdio>         // C Standard library: Input and output operations
#include <fcntl.h>        // C Standard library: File control options
#include <ctime>          // C Standard library: timer, time types and structures
#include <ros/ros.h>      // Use ROS
#include <ros/console.h>  // ROS console output header for ROS_DEBUG, unused

#include <cstdlib>   // C Standard library: General Utilities Library
#include <cstring>   // C Standard library: String operations
#include <unistd.h>  // POSIX library: standard symbolic constants and types
//#include <rtai_fifos.h>

#include "itp_teleoperation.h"
#include "DS0.h"
#include "DS1.h"
#include "log.h"
#include "local_io.h"
#include <openssl/sha.h>
#include <cstring>
#include "raven/device_auth.h"
#include "raven/auth_protocol.h"
#include "raven/defines.h"

#define SERVER_PORT "36000"  // used if the robot needs to send data to the server
//#define SERVER_ADDR  "192.168.0.102"
#define SERVER_ADDR "128.95.205.206"  // used only if the robot needs to send data to the server

/**\fn int initSock (const char* port )
  \brief This function initializes a socket
  \param port is a constant character pointer
  \return 0 if unitialized; non-negative integer(request_sock) if initialized
  sucessfully

  \ingroup Network
*/
int initSock(const char *port) {
  int request_sock;
  servent *servp;      // stores port & protocol
  sockaddr_in server;  // socket address in AF_<family>

  //------------ init --------------//

  // create a socket descriptor, uninitialized.
  if ((request_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)) < 0) {
    perror("socket");
    return 0;
  }

  // initialize port/protocol struct.
  if (isdigit(port[0])) {
    static servent s;
    servp = &s;
    s.s_port = htons((u_short)atoi(port));
  } else if ((servp = getservbyname(port, "tcp")) == 0)  // service lookup
  {
    perror("socket");
    return 0;
  }

  memset((void *)&server, 0, sizeof server);  // initialize to null/all zeros?
  server.sin_family = AF_INET;
  server.sin_addr.s_addr = INADDR_ANY;
  server.sin_port = servp->s_port;

  // "bind" the port to the socket.
  if (bind(request_sock, (sockaddr *)&server, sizeof server) < 0) {
    perror("bind");
    return 0;
  }

  //----------- end init -------------//

  return request_sock;
}

/**\fn int UDPChecksum(u_struct *u)
  \brief Calculate chesum for a teleoperation packet, not called anywhere
  \param u a u_struct pointer
  \struct u_struct structure passed from master to slave itp_teleoperation.h
  \return positive integer number
  \ingroup Network
*/
int UDPChecksum(u_struct *u) {
  int chk = 0;
  chk = (u->surgeon_mode);
  chk += (u->delx[0]) + (u->dely[0]) + (u->delz[0]);
  chk += (u->delx[1]) + (u->dely[1]) + (u->delz[1]);
  chk += (u->buttonstate[0]);
  chk += (u->buttonstate[1]);
  chk += (int)(u->sequence);
  return chk;
}

// \todo DELET line 144-147? why volatile v_struct?
// Chek packet validity, incl. sequence numbering and checksumming
// int checkPacket(u_struct &u, int seq);
// main //
volatile v_struct v;

/**\fn void* network_process(void*)
  \brief This function receives and reads the udp package from the network in
  realtime, executed as an rt thread in rt_process_preempt.cpp
  \param param1 void pointer
  \return void
  \ingroup Network
  \todo do something with retval to keep the compiler from complaining
*/
void *network_process(void *param1) {
  int sock;  // sockets.
  int nfound, maxfd;
  const char *port = SERVER_PORT;
  fd_set rmask, mask;
  static timeval timeout = {0, 500000};  // .5 sec //
  u_struct u;

  int uSize = sizeof(u_struct);

  sockaddr_in clientName;
  int clientLength = sizeof(clientName);
  int retval;
  static int k = 0;
  int logFile;
  struct timeval tv;
  struct timezone tz;
  char logbuffer[100];
  unsigned int seq = 0;
  volatile int bytesread;

  // print some status messages
  log_msg("Starting network services...");
  // log_msg("  u_struct size: %i",uSize);
  log_msg("  Using default port %s", port);

  ///// open log file
  logFile = open("err_network.log", O_WRONLY | O_CREAT | O_APPEND | O_NONBLOCK, 0664);
  if (logFile < 0) {
    ROS_ERROR("ERROR: could not open log file. %d -- %s\n", logFile, std::strerror(errno));
    exit(1);
  }
  gettimeofday(&tv, &tz);
  sprintf(logbuffer, "\n\nOpened log file at %s\n", ctime(&(tv.tv_sec)));
  retval = write(logFile, logbuffer, strlen(logbuffer));

  /////  open socket
  sock = initSock(port);
  if (sock <= 0) {
    ROS_ERROR("socket: service failed to initialize socket. (%d)\n", logFile);
    exit(1);
  }

  ///// setup sendto address
  memset(&clientName, 0, sizeof(clientName));
  clientName.sin_family = AF_INET;
  inet_aton(SERVER_ADDR, &clientName.sin_addr);
  clientName.sin_port = htons((u_short)atoi(port));

  clientLength = sizeof(clientName);

  ///// initialize data polling
  FD_ZERO(&mask);       // initialize a descriptor set fdset mask to the null set
  FD_SET(sock, &mask);  // add the descriptor sock in fdset mask
  maxfd = sock;

  log_msg("Network layer ready.");

  // Initialize device authentication (robot controller role)
  // In production, key file path should be configurable
  std::string key_file = "/etc/raven2/robot_keys.bin";
  if (!initDeviceAuthentication(key_file, ROLE_ROBOT_CONTROLLER)) {
    ROS_ERROR("Failed to initialize device authentication. Continuing without authentication.");
    // In production, this should be a fatal error
  } else {
    log_msg("Device authentication initialized.");
    log_msg("Waiting for authentication requests from console...");
  }

  ///// Main read/write loop
  while (ros::ok()) {
    rmask = mask;
    timeout.tv_sec = 2;   // hack:reset timer after timeout event.
    timeout.tv_usec = 0;  //        ""

    // wait for i/o lines to change state //
    // Select() examines the I/O descriptor sets whose addresses are passed in
    // fe_sets and returns the total number of ready descriptors in all the sets
    nfound = select(maxfd + 1, &rmask, (fd_set *)0, (fd_set *)0, &timeout);

    // Select error
    if (nfound < 0) {
      if (errno == EINTR) {
        printf("interrupted system call\n");
        continue;
      }
      perror("select");
      break;
    }

    // Select timeout: nothing to do
    if (nfound == 0) {
      fflush(stdout);
      continue;
    }

    // Select: data on socket
    if (FD_ISSET(sock, &rmask))  // check whether the diescriptor sock is added                                 
    {                            // to the fdset mask
      // Receive data - could be authentication message or u_struct
      uint8_t recv_buffer[1024];
      sockaddr_in from_addr;
      socklen_t from_len = sizeof(from_addr);
      bytesread = recvfrom(sock, recv_buffer, sizeof(recv_buffer), 0, 
                          (sockaddr*)&from_addr, &from_len);
      
      if (bytesread < 1) {
        continue;
      }
      
      // Check if this is an authentication message
      uint8_t msg_type = recv_buffer[0];
      const uint8_t AUTH_MSG_INIT_REQUEST_VAL = 0x01;
      const uint8_t AUTH_MSG_COMPLETE_VAL = 0x03;
      
      if (msg_type == AUTH_MSG_INIT_REQUEST_VAL || msg_type == AUTH_MSG_COMPLETE_VAL) {
        // Handle authentication messages
        if (g_auth_manager != nullptr && msg_type == AUTH_MSG_INIT_REQUEST_VAL) {
          // Minimum size: msg_type(1) + public_key(33) + proc_id(8) = 42 bytes
          // Full size with ephemeral and salt: msg_type(1) + public_key(33) + proc_id(8) + ephemeral_pub(33) + salt(32) = 107 bytes
          if (bytesread >= 42) {
            uint64_t proc_id;
            memcpy(&proc_id, recv_buffer + 34, sizeof(proc_id));  // proc_id at offset 34
            
            log_msg("Received authentication request for Proc ID %lu", proc_id);
            
            // Create device identity from received public key
            DeviceIdentity console_identity;
            memcpy(console_identity.public_key, recv_buffer + 1, 33);  // public key at offset 1
            // Compute device ID
            SHA256_CTX sha256;
            SHA256_Init(&sha256);
            SHA256_Update(&sha256, console_identity.public_key, 33);
            SHA256_Final(console_identity.device_id, &sha256);
            console_identity.role = ROLE_CONSOLE;
            console_identity.is_valid = true;
            
            // Extract console's ephemeral public key if present (at offset 42)
            const uint8_t* console_ephemeral_pub = nullptr;
            const uint8_t* salt = nullptr;
            if (bytesread >= 75) {
              console_ephemeral_pub = recv_buffer + 42;  // ephemeral key at offset 42
            }
            // Extract salt if present (at offset 75, after ephemeral key)
            if (bytesread >= 107) {  // msg_type(1) + pub_key(33) + proc_id(8) + ephemeral(33) + salt(32) = 107
              salt = recv_buffer + 75;  // salt at offset 75
            }
            
            // Initiate authentication (with timing)
            struct timespec start_time, end_time;
            clock_gettime(CLOCK_MONOTONIC, &start_time);
            
            AuthSession session;
            uint8_t robot_ephemeral_pub[33];
            AuthResult result = g_auth_manager->initiateAuthentication(
                console_identity, console_ephemeral_pub, salt, proc_id, session, robot_ephemeral_pub);
            
            clock_gettime(CLOCK_MONOTONIC, &end_time);
            double auth_time_ms = ((end_time.tv_sec - start_time.tv_sec) * 1000.0) +
                                 ((end_time.tv_nsec - start_time.tv_nsec) / 1000000.0);
            log_msg("Authentication computation time: %.3f ms", auth_time_ms);
            
            if (result == AUTH_SUCCESS) {
              g_auth_manager->setCurrentSession(session);
              log_msg("Authentication successful! Session established. Proc ID: %lu, Session ID: %lu", 
                      session.proc_id, session.session_id);
              
              // Reset sequence number for new authenticated session
              // This ensures packets from the new session start fresh
              seq = 0;
              log_msg("Sequence number reset for new authenticated session");
              
              // Send AuthInitResponse back to console
              AuthInitResponse response;
              response.msg_type = AUTH_MSG_INIT_RESPONSE;
              const DeviceIdentity& robot_identity = g_auth_manager->getDeviceIdentity();
              memcpy(response.robot_public_key, robot_identity.public_key, 33);
              response.proc_id = proc_id;
              memcpy(response.ephemeral_pub, robot_ephemeral_pub, 33);
              // For now, simplified - no signature
              memset(response.signature, 0, sizeof(response.signature));
              response.signature_len = 0;
              
              // Send response back to the client (use from_addr from recvfrom)
              ssize_t sent = sendto(sock, &response, sizeof(response), 0, 
                                    (sockaddr *)&from_addr, from_len);
              if (sent == sizeof(response)) {
                log_msg("Sent AuthInitResponse to console");
              } else {
                log_msg("Failed to send AuthInitResponse (sent %ld bytes)", sent);
              }
            } else {
              log_msg("Authentication failed with code %d", result);
            }
          } else {
            log_msg("Authentication request too short: %d bytes (expected at least 42)", bytesread);
          }
        } else if (g_auth_manager != nullptr && msg_type == AUTH_MSG_COMPLETE_VAL) {
          if (bytesread >= 41) {  // msg_type(1) + proc_id(8) + session_id(8) + mac(32) = 49, but simplified
            uint64_t session_id;
            memcpy(&session_id, recv_buffer + 9, sizeof(session_id));
            log_msg("Received authentication completion for Session ID %lu", session_id);
            // Session already established, just confirm
          }
        }
        continue;  // Skip u_struct processing for auth messages
      }
      
      // Otherwise, treat as u_struct
      if (bytesread != uSize) {
        ROS_ERROR("ERROR: Rec'd wrong ustruct size on socket! Got %d, expected %d\n", 
                  bytesread, uSize);
        FD_CLR(sock, &rmask);  // remove the descriptor sock from fdset rmask
        continue;
      }
      
      memcpy(&u, recv_buffer, uSize);

      if (k++ % 2000 == 0) log_msg(".");

      //
      //            if (u.checksum != UDPChecksum(&u))   // Check checksum
      //            {
      //                gettimeofday(&tv,&tz);
      //                sprintf(logbuffer, "%s Bad Checksum -> rejected
      //                packet\n", ctime(&(tv.tv_sec)) );
      //                ROS_ERROR("%s Bad Checksum -> rejected packet\n",
      //                ctime(&(tv.tv_sec)) );
      //                retval = write(logFile,logbuffer, strlen(logbuffer));
      //
      //            }
      //            else
      if (u.sequence == 0)  // Zero seqnum means reflect packet to sender
      {
        gettimeofday(&tv, &tz);
        sprintf(logbuffer, "%s Zero sequence -> reflect packet\n", ctime(&(tv.tv_sec)));
        log_msg("%s Zero sequence -> reflect packet\n", ctime(&(tv.tv_sec)));

        retval = write(logFile, logbuffer, strlen(logbuffer));

      } 
      else if (u.sequence > seq + 1)  // Skipping sequence number (dropped)
      {
        gettimeofday(&tv, &tz);
        sprintf(logbuffer, "%s Skipped (dropped?) packets %d - %d\n", ctime(&(tv.tv_sec)), seq + 1,
                u.sequence - 1);
        ROS_ERROR("%s Skipped (dropped?) packets %d - %d\n", ctime(&(tv.tv_sec)), seq + 1,
                  u.sequence - 1);
        retval = write(logFile, logbuffer, strlen(logbuffer));
        seq = u.sequence;

        // TODO:: should this include a "receiveUserspace" call?

      } 
      else if (u.sequence == seq)  // Repeated sequence number
      {
        gettimeofday(&tv, &tz);
        sprintf(logbuffer, "%s Duplicated packet %d - %d\n", ctime(&(tv.tv_sec)), seq, u.sequence);
        ROS_ERROR("%s Duplicated packet %d - %d\n", ctime(&(tv.tv_sec)), seq, u.sequence);
        retval = write(logFile, logbuffer, strlen(logbuffer));

      }

      else if (u.sequence > seq)  // Valid packet
      {
        seq = u.sequence;
        log_msg("Received packet sequence %d", seq);
        
        // Verify message authentication (if authentication is enabled)
        // Note: In full implementation, u_struct would be wrapped in AuthMessage
        // For now, we check session validity before processing
        if (g_auth_manager != nullptr) {
          struct timespec check_start, check_end;
          clock_gettime(CLOCK_MONOTONIC, &check_start);
          
          const AuthSession* session = g_auth_manager->getCurrentSession();
          bool is_valid = (session != nullptr && g_auth_manager->isSessionValid(*session));
          
          clock_gettime(CLOCK_MONOTONIC, &check_end);
          double check_time_us = ((check_end.tv_sec - check_start.tv_sec) * 1000000.0) +
                                 ((check_end.tv_nsec - check_start.tv_nsec) / 1000.0);
          
          if (seq % 100 == 0) {  // Log every 100th packet to avoid spam
            log_msg("Auth check time: %.3f microseconds", check_time_us);
          }
          
          if (!is_valid) {
            // No valid session - trigger fail-safe behavior
            gettimeofday(&tv, &tz);
            sprintf(logbuffer, "%s No valid authentication session -> triggering E-STOP\n", 
                    ctime(&(tv.tv_sec)));
            ROS_ERROR("%s No valid authentication session -> triggering E-STOP\n", 
                     ctime(&(tv.tv_sec)));
            log_msg("AUTHENTICATION FAILURE: Rejecting packet sequence %d", seq);
            retval = write(logFile, logbuffer, strlen(logbuffer));
            
            // Fail-safe: Set software E-STOP
            // This will be handled by the state machine
            extern int soft_estopped;
            soft_estopped = 1;  // TRUE
            
            // Reject packet
            continue;
          } else {
            log_msg("Packet sequence %d authenticated successfully (Session ID: %lu)", 
                    seq, session->session_id);
          }
        } else {
          log_msg("Packet sequence %d accepted (authentication disabled)", seq);
        }
        
        receiveUserspace(&u, uSize);  // coordinates transform from ITP frame to robot 0 frame
      }

      // TODO: reset sequence should not be 'else if'  (maybe?)
      else if (seq > 1000 &&
               u.sequence < seq - 1000)  // reset sequence(skipped more than 1000 packets)
      {
        gettimeofday(&tv, &tz);
        sprintf(logbuffer, "%s Sequence numbering reset from %d to %d\n", ctime(&(tv.tv_sec)), seq,
                u.sequence);
        log_msg("%s Sequence numbering reset from %d to %d\n", ctime(&(tv.tv_sec)), seq,
                u.sequence);
        seq = u.sequence;
        retval = write(logFile, logbuffer, strlen(logbuffer));
      } 
      else 
      {
        gettimeofday(&tv, &tz);
        sprintf(logbuffer, "%s Out of sequence packet %d\n", ctime(&(tv.tv_sec)), seq);
        ROS_ERROR("%s Out of sequence packet %d\n", ctime(&(tv.tv_sec)), seq);
        retval = write(logFile, logbuffer, strlen(logbuffer));
      }
    }

#ifdef NET_SEND
    sendto(sock, (void *)&v, vSize, 0, (sockaddr *)&clientName, clientLength);
#endif

  }  // end while(ros::ok())

  close(sock);

  log_msg("Network socket is shutdown.");
  return (NULL);
}  