#include "nm_file_manager.h"

// Global Data (non-static for external access)
ClientInfo clients[MAX_CLIENTS];
StorageServerInfo storage_servers[MAX_STORAGE_SERVERS];
FileMetadata files[MAX_FILES_TOTAL];
AccessRequest access_requests[MAX_ACCESS_REQUESTS];
int client_count = 0;
int ss_count = 0;
int file_count = 0;
int access_request_count = 0;
int next_request_id = 1;
pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t ss_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t files_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t requests_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t trie_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t cache_mutex = PTHREAD_MUTEX_INITIALIZER;
TrieNode* trie_root = NULL;
FILE* nm_log_file = NULL;

// Backup file tracking
BackupFileEntry backup_files[MAX_FILES_TOTAL];
int backup_file_count = 0;
pthread_mutex_t backup_mutex = PTHREAD_MUTEX_INITIALIZER;

// Initialize file manager
void file_manager_init(FILE* log_file) {
    client_count = 0;
    ss_count = 0;
    file_count = 0;
    access_request_count = 0;
    next_request_id = 1;
    nm_log_file = log_file;
    
    // Initialize Trie
    trie_root = create_trie_node();
    
    // Initialize cache
    cache_init();
}

// Helper function to find client by ID
int find_client_by_id(const char* client_id) {
    for (int i = 0; i < client_count; i++) {
        if (strcmp(clients[i].client_id, client_id) == 0) {
            return i;
        }
    }
    return -1;
}

// Helper function to find storage server by ID
int find_ss_by_id(const char* ss_id) {
    for (int i = 0; i < ss_count; i++) {
        if (strcmp(storage_servers[i].ss_id, ss_id) == 0) {
            return i;
        }
    }
    return -1;
}

// Helper function to find storage server by path
int find_ss_by_path(const char* path) {
    for (int i = 0; i < ss_count; i++) {
        if (strcmp(storage_servers[i].storage_path, path) == 0) {
            return i;
        }
    }
    return -1;
}

// Helper function to find file by name
int find_file_by_name(const char* filename) {
    for (int i = 0; i < file_count; i++) {
        if (strcmp(files[i].filename, filename) == 0) {
            return i;
        }
    }
    return -1;
}

// Helper function to check if user has access to file
int has_file_access(FileMetadata* file, const char* username, AccessRights required_access) {
    // Owner has all access
    if (strcmp(file->owner, username) == 0) {
        return 1;
    }
    
    // Check access list
    for (int i = 0; i < file->access_count; i++) {
        if (strcmp(file->access_list[i].username, username) == 0) {
            return (file->access_list[i].rights & required_access) == required_access;
        }
    }
    
    return 0;
}

// Helper function to find storage server with capacity
int find_available_ss() {
    // Try to find an active storage server with available capacity
    for (int i = 0; i < ss_count; i++) {
        if (storage_servers[i].active && storage_servers[i].file_count < MAX_FILES_PER_SS) {
            return i;
        }
    }
    return -1;
}

// Helper function to check if storage server is active
int is_ss_active(const char* ss_id) {
    for (int i = 0; i < ss_count; i++) {
        if (strcmp(storage_servers[i].ss_id, ss_id) == 0) {
            return storage_servers[i].active;
        }
    }
    return 0;
}

// Enhanced file search using cache and Trie
int find_file_efficient(const char* filename) {
    // First check cache
    pthread_mutex_lock(&cache_mutex);
    int cached_idx = cache_search(filename);
    pthread_mutex_unlock(&cache_mutex);
    
    if (cached_idx != -1) {
        // Verify the cached entry is still valid
        pthread_mutex_lock(&files_mutex);
        if (cached_idx < file_count && 
            strcmp(files[cached_idx].filename, filename) == 0) {
            pthread_mutex_unlock(&files_mutex);
            
            CacheStats stats = cache_get_stats();
            char log_msg[256];
            snprintf(log_msg, sizeof(log_msg), "Cache hit for file: %s (total cache hits: %d)", 
                     filename, stats.cache_hits);
            log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
            
            return cached_idx;
        }
        pthread_mutex_unlock(&files_mutex);
        
        // Cache entry invalid, remove it
        pthread_mutex_lock(&cache_mutex);
        cache_invalidate(filename);
        pthread_mutex_unlock(&cache_mutex);
    }
    
    // Search in Trie
    pthread_mutex_lock(&trie_mutex);
    int trie_idx = trie_search(trie_root, filename);
    pthread_mutex_unlock(&trie_mutex);
    
    if (trie_idx != -1) {
        // Verify the Trie entry is still valid
        pthread_mutex_lock(&files_mutex);
        if (trie_idx < file_count && 
            strcmp(files[trie_idx].filename, filename) == 0) {
            pthread_mutex_unlock(&files_mutex);
            
            // Add to cache
            pthread_mutex_lock(&cache_mutex);
            cache_add(filename, trie_idx);
            cache_increment_trie_hits();
            pthread_mutex_unlock(&cache_mutex);
            
            CacheStats stats = cache_get_stats();
            char log_msg[256];
            snprintf(log_msg, sizeof(log_msg), "Trie hit for file: %s (total trie hits: %d)", 
                     filename, stats.trie_hits);
            log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
            
            return trie_idx;
        }
        pthread_mutex_unlock(&files_mutex);
    }
    
    // Fallback to linear search (shouldn't happen if Trie is maintained properly)
    pthread_mutex_lock(&files_mutex);
    int result = find_file_by_name(filename);
    pthread_mutex_unlock(&files_mutex);
    
    if (result != -1) {
        pthread_mutex_lock(&cache_mutex);
        cache_increment_linear_searches();
        pthread_mutex_unlock(&cache_mutex);
        
        CacheStats stats = cache_get_stats();
        char log_msg[256];
        snprintf(log_msg, sizeof(log_msg), "Linear search fallback for file: %s (total linear: %d)", 
                 filename, stats.linear_searches);
        log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
    }
    
    return result;
}

// Add a backup file entry
int add_backup_file_entry(const char* filename, const char* original_ss_id, const char* backup_ss_id) {
    pthread_mutex_lock(&backup_mutex);
    
    if (backup_file_count >= MAX_FILES_TOTAL) {
        pthread_mutex_unlock(&backup_mutex);
        return -1;
    }
    
    // Add new entry
    strncpy(backup_files[backup_file_count].filename, filename, MAX_FILENAME_LENGTH - 1);
    strncpy(backup_files[backup_file_count].original_ss_id, original_ss_id, MAX_ID_LENGTH - 1);
    strncpy(backup_files[backup_file_count].backup_ss_id, backup_ss_id, MAX_ID_LENGTH - 1);
    backup_file_count++;
    
    pthread_mutex_unlock(&backup_mutex);
    return 0;
}

// Remove all backup file entries for a specific server
void remove_backup_files_for_ss(const char* ss_id) {
    pthread_mutex_lock(&backup_mutex);
    
    int i = 0;
    while (i < backup_file_count) {
        if (strcmp(backup_files[i].original_ss_id, ss_id) == 0) {
            // Remove this entry by shifting remaining entries
            for (int j = i; j < backup_file_count - 1; j++) {
                backup_files[j] = backup_files[j + 1];
            }
            backup_file_count--;
            // Don't increment i, check this position again
        } else {
            i++;
        }
    }
    
    pthread_mutex_unlock(&backup_mutex);
}

// Get all backup files for a specific server
int get_backup_files_for_ss(const char* ss_id, BackupFileEntry* result_array, int max_results) {
    pthread_mutex_lock(&backup_mutex);
    
    int count = 0;
    for (int i = 0; i < backup_file_count && count < max_results; i++) {
        if (strcmp(backup_files[i].original_ss_id, ss_id) == 0) {
            result_array[count] = backup_files[i];
            count++;
        }
    }
    
    pthread_mutex_unlock(&backup_mutex);
    return count;
}

// Find a suitable backup server (not the same as original)
int find_backup_server(const char* original_ss_id) {
    for (int i = 0; i < ss_count; i++) {
        if (storage_servers[i].active && 
            strcmp(storage_servers[i].ss_id, original_ss_id) != 0) {
            return i;
        }
    }
    return -1;
}
