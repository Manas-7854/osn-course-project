#ifndef SS_MANAGER_H
#define SS_MANAGER_H

#include "../common/structures.h"
#include "../common/protocol.h"

// Initialize SS manager
// Returns: 0 on success, -1 on failure
int init_ss_manager();

// Cleanup SS manager
void cleanup_ss_manager();

// Register a new storage server
// Returns: 0 on success, -1 on failure
int register_storage_server(const char *server_id, const char *ip, 
                            uint16_t nm_port, uint16_t client_port,
                            char **files, uint32_t file_count);

// Get SS info by server_id
// Returns: pointer to StorageServerInfo on success, NULL if not found
StorageServerInfo* get_storage_server(const char *server_id);

// Get SS hosting a specific file
// Returns: pointer to StorageServerInfo on success, NULL if not found
StorageServerInfo* get_ss_for_file(const char *filename);

// Update SS heartbeat timestamp
// Returns: 0 on success, -1 on failure
int update_ss_heartbeat(const char *server_id);

// Mark SS as inactive (failed)
// Returns: 0 on success, -1 on failure
int mark_ss_inactive(const char *server_id);

// Get all active storage servers
// Returns: array of StorageServerInfo pointers, count in out parameter
StorageServerInfo** get_all_active_ss(uint32_t *count);

// Add file to SS mapping
// Returns: 0 on success, -1 on failure
int add_file_to_ss(const char *filename, const char *server_id);

// Remove file from SS mapping
// Returns: 0 on success, -1 on failure
int remove_file_from_ss(const char *filename);

// Check for failed storage servers (heartbeat timeout)
// Returns: number of servers marked as failed
int check_ss_heartbeats();

#endif
