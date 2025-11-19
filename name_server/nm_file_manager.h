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
    // Fault tolerance fields
    int has_backup;  // Whether this server's files are backed up
    char backup_ss_id[MAX_ID_LENGTH];  // ID of server holding backup files
} StorageServerInfo;

// Backup File Entry - tracks files that need to be restored
typedef struct {
    char filename[MAX_FILENAME_LENGTH];
    char original_ss_id[MAX_ID_LENGTH];  // Original server that went offline
    char backup_ss_id[MAX_ID_LENGTH];    // Server where file is backed up
} BackupFileEntry;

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

// Backup file tracking
extern BackupFileEntry backup_files[MAX_FILES_TOTAL];
extern int backup_file_count;
extern pthread_mutex_t backup_mutex;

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

// Fault tolerance helper functions
int add_backup_file_entry(const char* filename, const char* original_ss_id, const char* backup_ss_id);
void remove_backup_files_for_ss(const char* ss_id);
int get_backup_files_for_ss(const char* ss_id, BackupFileEntry* result_array, int max_results);
int find_backup_server(const char* original_ss_id);

#endif // NM_FILE_MANAGER_H
