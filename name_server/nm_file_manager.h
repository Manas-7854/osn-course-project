#ifndef NM_FILE_MANAGER_H
#define NM_FILE_MANAGER_H

#include "../common/common.h"
#include "nm_trie.h"
#include "nm_cache.h"

// Client Info Structure
typedef struct {
    int socket_fd;
    char client_id[MAX_ID_LENGTH];
    struct sockaddr_in address;
    int active;
} ClientInfo;

// Storage Server Info Structure
typedef struct {
    int socket_fd;
    char ss_id[MAX_ID_LENGTH];
    char storage_path[MAX_PATH_LENGTH];
    struct sockaddr_in address;
    int active;
    int file_count;  // Track number of files stored
    int client_port;  // Port for direct client connections
} StorageServerInfo;

// Global data extern declarations
extern ClientInfo clients[MAX_CLIENTS];
extern StorageServerInfo storage_servers[MAX_STORAGE_SERVERS];
extern FileMetadata files[MAX_FILES_TOTAL];
extern AccessRequest access_requests[MAX_ACCESS_REQUESTS];
extern int client_count;
extern int ss_count;
extern int file_count;
extern int access_request_count;
extern int next_request_id;
extern pthread_mutex_t clients_mutex;
extern pthread_mutex_t ss_mutex;
extern pthread_mutex_t files_mutex;
extern pthread_mutex_t requests_mutex;
extern pthread_mutex_t trie_mutex;
extern pthread_mutex_t cache_mutex;
extern TrieNode* trie_root;
extern FILE* nm_log_file;

// Initialization function
void file_manager_init(FILE* log_file);

// Helper functions
int find_client_by_id(const char* client_id);
int find_ss_by_id(const char* ss_id);
int find_ss_by_path(const char* path);
int find_file_by_name(const char* filename);
int has_file_access(FileMetadata* file, const char* username, AccessRights required_access);
int find_available_ss();
int is_ss_active(const char* ss_id);
int find_file_efficient(const char* filename);

#endif // NM_FILE_MANAGER_H
