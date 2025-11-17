#ifndef CLIENT_MANAGER_H
#define CLIENT_MANAGER_H

#include <stdint.h>
#include <time.h>

// Initialize client manager
int init_client_manager();

// Cleanup client manager
void cleanup_client_manager();

// Register a new client
int register_client(const char *username, const char *ip_address, 
                   uint16_t nm_port, uint16_t ss_port);

// Unregister a client
int unregister_client(const char *username);

// Check if client exists
int client_exists(const char *username);

// Get client IP address
const char* get_client_ip(const char *username);

// Update client last activity timestamp
void update_client_activity(const char *username);

// Get all registered usernames (for LIST command)
char** get_all_usernames(uint32_t *count);

// Check inactive clients and cleanup (timeout mechanism)
void check_client_timeouts();

#endif // CLIENT_MANAGER_H
