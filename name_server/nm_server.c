#include "../common/common.h"

// Trie Node Structure for efficient file search
#define TRIE_CHILDREN 128  // ASCII characters
typedef struct TrieNode {
    struct TrieNode* children[TRIE_CHILDREN];
    int file_index;  // Index in files array, -1 if not a complete filename
    int is_end;      // 1 if this marks end of a filename
} TrieNode;

// Cache Entry for recent searches
#define CACHE_SIZE 50
typedef struct {
    char filename[MAX_FILENAME_LENGTH];
    int file_index;
    time_t last_accessed;
} CacheEntry;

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
} StorageServerInfo;

// Global Data
ClientInfo clients[MAX_CLIENTS];
StorageServerInfo storage_servers[MAX_STORAGE_SERVERS];
FileMetadata files[MAX_FILES_TOTAL];
int client_count = 0;
int ss_count = 0;
int file_count = 0;
pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t ss_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t files_mutex = PTHREAD_MUTEX_INITIALIZER;
FILE* nm_log_file = NULL;

// Trie and Cache for efficient search
TrieNode* trie_root = NULL;
CacheEntry search_cache[CACHE_SIZE];
int cache_count = 0;
pthread_mutex_t trie_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t cache_mutex = PTHREAD_MUTEX_INITIALIZER;

// Search statistics
int cache_hits = 0;
int trie_hits = 0;
int linear_searches = 0;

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

// ==================== TRIE FUNCTIONS FOR EFFICIENT SEARCH ====================

// Create a new Trie node
TrieNode* create_trie_node() {
    TrieNode* node = (TrieNode*)malloc(sizeof(TrieNode));
    if (node) {
        node->is_end = 0;
        node->file_index = -1;
        for (int i = 0; i < TRIE_CHILDREN; i++) {
            node->children[i] = NULL;
        }
    }
    return node;
}

// Insert a filename into the Trie
void trie_insert(TrieNode* root, const char* filename, int file_idx) {
    if (!root || !filename) return;
    
    TrieNode* current = root;
    
    for (int i = 0; filename[i] != '\0'; i++) {
        unsigned char ch = (unsigned char)filename[i];
        if (ch >= TRIE_CHILDREN) continue;  // Skip invalid characters
        
        if (!current->children[ch]) {
            current->children[ch] = create_trie_node();
            if (!current->children[ch]) return;  // Allocation failed
        }
        current = current->children[ch];
    }
    
    current->is_end = 1;
    current->file_index = file_idx;
}

// Search for a filename in the Trie (exact match)
int trie_search(TrieNode* root, const char* filename) {
    if (!root || !filename) return -1;
    
    TrieNode* current = root;
    
    for (int i = 0; filename[i] != '\0'; i++) {
        unsigned char ch = (unsigned char)filename[i];
        if (ch >= TRIE_CHILDREN) return -1;
        
        if (!current->children[ch]) {
            return -1;  // Character not found
        }
        current = current->children[ch];
    }
    
    if (current && current->is_end) {
        return current->file_index;
    }
    
    return -1;
}

// Delete a filename from the Trie
int trie_delete_helper(TrieNode* node, const char* filename, int depth) {
    if (!node) return 0;
    
    // Base case: reached end of filename
    if (filename[depth] == '\0') {
        if (node->is_end) {
            node->is_end = 0;
            node->file_index = -1;
        }
        
        // Check if node has any children
        for (int i = 0; i < TRIE_CHILDREN; i++) {
            if (node->children[i]) return 0;  // Has children, don't delete
        }
        return 1;  // Can delete this node
    }
    
    unsigned char ch = (unsigned char)filename[depth];
    if (ch >= TRIE_CHILDREN) return 0;
    
    if (trie_delete_helper(node->children[ch], filename, depth + 1)) {
        free(node->children[ch]);
        node->children[ch] = NULL;
        
        // Check if this node can be deleted
        if (!node->is_end) {
            for (int i = 0; i < TRIE_CHILDREN; i++) {
                if (node->children[i]) return 0;
            }
            return 1;
        }
    }
    
    return 0;
}

void trie_delete(TrieNode* root, const char* filename) {
    if (root && filename) {
        trie_delete_helper(root, filename, 0);
    }
}

// Free entire Trie
void free_trie(TrieNode* node) {
    if (!node) return;
    
    for (int i = 0; i < TRIE_CHILDREN; i++) {
        if (node->children[i]) {
            free_trie(node->children[i]);
        }
    }
    free(node);
}

// ==================== CACHE FUNCTIONS ====================

// Search in cache
int cache_search(const char* filename) {
    for (int i = 0; i < cache_count; i++) {
        if (strcmp(search_cache[i].filename, filename) == 0) {
            search_cache[i].last_accessed = time(NULL);
            return search_cache[i].file_index;
        }
    }
    return -1;
}

// Add to cache (LRU eviction)
void cache_add(const char* filename, int file_idx) {
    // Check if already in cache
    for (int i = 0; i < cache_count; i++) {
        if (strcmp(search_cache[i].filename, filename) == 0) {
            search_cache[i].file_index = file_idx;
            search_cache[i].last_accessed = time(NULL);
            return;
        }
    }
    
    // Add new entry
    if (cache_count < CACHE_SIZE) {
        strncpy(search_cache[cache_count].filename, filename, MAX_FILENAME_LENGTH - 1);
        search_cache[cache_count].file_index = file_idx;
        search_cache[cache_count].last_accessed = time(NULL);
        cache_count++;
    } else {
        // Evict least recently used entry
        int lru_idx = 0;
        time_t oldest_time = search_cache[0].last_accessed;
        
        for (int i = 1; i < CACHE_SIZE; i++) {
            if (search_cache[i].last_accessed < oldest_time) {
                oldest_time = search_cache[i].last_accessed;
                lru_idx = i;
            }
        }
        
        // Replace LRU entry
        strncpy(search_cache[lru_idx].filename, filename, MAX_FILENAME_LENGTH - 1);
        search_cache[lru_idx].file_index = file_idx;
        search_cache[lru_idx].last_accessed = time(NULL);
    }
}

// Invalidate cache entry
void cache_invalidate(const char* filename) {
    for (int i = 0; i < cache_count; i++) {
        if (strcmp(search_cache[i].filename, filename) == 0) {
            // Shift remaining entries
            for (int j = i; j < cache_count - 1; j++) {
                search_cache[j] = search_cache[j + 1];
            }
            cache_count--;
            break;
        }
    }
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
            
            cache_hits++;
            char log_msg[256];
            snprintf(log_msg, sizeof(log_msg), "Cache hit for file: %s (total cache hits: %d)", filename, cache_hits);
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
            pthread_mutex_unlock(&cache_mutex);
            
            trie_hits++;
            char log_msg[256];
            snprintf(log_msg, sizeof(log_msg), "Trie hit for file: %s (total trie hits: %d)", filename, trie_hits);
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
        linear_searches++;
        char log_msg[256];
        snprintf(log_msg, sizeof(log_msg), "Linear search fallback for file: %s (total linear: %d)", filename, linear_searches);
        log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
    }
    
    return result;
}

// ==================== END OF TRIE AND CACHE FUNCTIONS ====================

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

// Function to handle client connections
void* handle_client(void* arg) {
    int client_socket = *(int*)arg;
    free(arg);
    
    Message msg;
    int bytes_received = recv(client_socket, &msg, sizeof(Message), 0);
    
    if (bytes_received <= 0) {
        log_error("NM_SERVER", "Failed to receive client registration");
        log_to_file(nm_log_file, "NM_SERVER", "ERROR", "Failed to receive client registration");
        close(client_socket);
        return NULL;
    }
    
    if (msg.type == MSG_CLIENT_REGISTER) {
        pthread_mutex_lock(&clients_mutex);
        
        // Check for duplicate client ID
        int existing_idx = find_client_by_id(msg.client_id);
        if (existing_idx >= 0) {
            Message response;
            response.type = MSG_ERROR;
            snprintf(response.message, sizeof(response.message), 
                     "Client with ID '%s' already exists. Use -reconnect flag to reconnect.", msg.client_id);
            send(client_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), "Rejected duplicate client ID: %s", msg.client_id);
            log_error("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
            
            pthread_mutex_unlock(&clients_mutex);
            close(client_socket);
            return NULL;
        }
        
        // Check if client limit reached
        if (client_count >= MAX_CLIENTS) {
            Message response;
            response.type = MSG_ERROR;
            strcpy(response.message, "Maximum clients reached");
            send(client_socket, &response, sizeof(Message), 0);
            
            log_to_file(nm_log_file, "NM_SERVER", "ERROR", "Maximum clients reached");
            pthread_mutex_unlock(&clients_mutex);
            close(client_socket);
            return NULL;
        }
        
        // Add client to the list
        clients[client_count].socket_fd = client_socket;
        strncpy(clients[client_count].client_id, msg.client_id, MAX_ID_LENGTH - 1);
        clients[client_count].active = 1;
        client_count++;
        
        char log_msg[256];
        snprintf(log_msg, sizeof(log_msg), "Client '%s' registered successfully (Total: %d)", 
                 msg.client_id, client_count);
        log_message("NM_SERVER", log_msg);
        log_to_file(nm_log_file, "NM_SERVER", "REQUEST", "Client registration request received");
        log_to_file(nm_log_file, "NM_SERVER", "ACK", log_msg);
        
        // Send acknowledgment
        Message response;
        response.type = MSG_CLIENT_REGISTER_ACK;
        snprintf(response.message, sizeof(response.message), 
                 "Client '%s' connected successfully to Name Server", msg.client_id);
        send(client_socket, &response, sizeof(Message), 0);
        
        pthread_mutex_unlock(&clients_mutex);
    } else if (msg.type == MSG_CLIENT_RECONNECT) {
        pthread_mutex_lock(&clients_mutex);
        
        // Find existing client
        int existing_idx = find_client_by_id(msg.client_id);
        if (existing_idx < 0) {
            Message response;
            response.type = MSG_ERROR;
            snprintf(response.message, sizeof(response.message), 
                     "Client with ID '%s' not found. Use -new flag for first connection.", msg.client_id);
            send(client_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), "Client reconnect failed: %s not found", msg.client_id);
            log_error("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
            
            pthread_mutex_unlock(&clients_mutex);
            close(client_socket);
            return NULL;
        }
        
        // Update socket and mark as active
        close(clients[existing_idx].socket_fd);
        clients[existing_idx].socket_fd = client_socket;
        clients[existing_idx].active = 1;
        
        char log_msg[256];
        snprintf(log_msg, sizeof(log_msg), "Client '%s' reconnected successfully", msg.client_id);
        log_message("NM_SERVER", log_msg);
        log_to_file(nm_log_file, "NM_SERVER", "REQUEST", "Client reconnection request received");
        log_to_file(nm_log_file, "NM_SERVER", "ACK", log_msg);
        
        // Send acknowledgment
        Message response;
        response.type = MSG_CLIENT_RECONNECT_ACK;
        snprintf(response.message, sizeof(response.message), 
                 "Client '%s' reconnected successfully to Name Server", msg.client_id);
        send(client_socket, &response, sizeof(Message), 0);
        
        pthread_mutex_unlock(&clients_mutex);
    }
    
    // Keep connection alive (for future commands)
    while (1) {
        Message cmd_msg;
        int bytes = recv(client_socket, &cmd_msg, sizeof(Message), 0);
        
        if (bytes <= 0) {
            // Client disconnected
            char log_msg[256];
            snprintf(log_msg, sizeof(log_msg), "Client disconnected");
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
            break;
        }
        
        // Handle different message types
        if (cmd_msg.type == MSG_CREATE_FILE) {
            // Handle CREATE FILE request
            pthread_mutex_lock(&files_mutex);
            pthread_mutex_lock(&ss_mutex);
            
            Message response;
            
            // Check if file already exists using efficient search
            pthread_mutex_unlock(&files_mutex);  // Release before efficient search
            int existing_idx = find_file_efficient(cmd_msg.filename);
            pthread_mutex_lock(&files_mutex);  // Reacquire
            
            if (existing_idx >= 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: File '%s' already exists", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), "CREATE failed: File '%s' already exists", cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Try to create file on available storage servers
            int ss_idx = -1;
            int success = 0;
            
            // Try each active storage server with available capacity
            for (int i = 0; i < ss_count && !success; i++) {
                if (!storage_servers[i].active || storage_servers[i].file_count >= MAX_FILES_PER_SS) {
                    continue;  // Skip inactive or full servers
                }
                
                ss_idx = i;
                
                // Send CREATE request to storage server
                Message ss_msg;
                memset(&ss_msg, 0, sizeof(Message));
                ss_msg.type = MSG_CREATE_FILE;
                strncpy(ss_msg.filename, cmd_msg.filename, MAX_FILENAME_LENGTH - 1);
                strncpy(ss_msg.owner, cmd_msg.owner, MAX_USERNAME_LENGTH - 1);
                
                if (send(storage_servers[ss_idx].socket_fd, &ss_msg, sizeof(Message), 0) < 0) {
                    // Mark server as inactive if send fails
                    storage_servers[ss_idx].active = 0;
                    char log_msg[512];
                    snprintf(log_msg, sizeof(log_msg), 
                             "Failed to send CREATE request to SS '%s' (marked inactive), trying next", 
                             storage_servers[ss_idx].ss_id);
                    log_error("NM_SERVER", log_msg);
                    log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                    continue;  // Try next storage server
                }
                
                // Wait for acknowledgment from storage server with timeout
                Message ss_ack;
                int ss_bytes = recv(storage_servers[ss_idx].socket_fd, &ss_ack, sizeof(Message), 0);
                
                if (ss_bytes <= 0) {
                    // Mark server as inactive if recv fails (disconnected)
                    storage_servers[ss_idx].active = 0;
                    char log_msg[512];
                    snprintf(log_msg, sizeof(log_msg), 
                             "SS '%s' disconnected during CREATE (marked inactive), trying next", 
                             storage_servers[ss_idx].ss_id);
                    log_error("NM_SERVER", log_msg);
                    log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                    continue;  // Try next storage server
                }
                
                if (ss_ack.type != MSG_CREATE_FILE_ACK) {
                    char log_msg[512];
                    snprintf(log_msg, sizeof(log_msg), 
                             "SS '%s' returned error for CREATE, trying next", 
                             storage_servers[ss_idx].ss_id);
                    log_error("NM_SERVER", log_msg);
                    log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                    continue;  // Try next storage server
                }
                
                // File created successfully
                success = 1;
            }
            
            if (!success) {
                response.type = MSG_ERROR;
                if (ss_count == 0 || ss_idx == -1) {
                    strcpy(response.message, "Error: No storage servers available");
                } else {
                    strcpy(response.message, "Error: All active storage servers failed to create file or are at full capacity");
                }
                send(client_socket, &response, sizeof(Message), 0);
                
                log_error("NM_SERVER", response.message);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", response.message);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Add file metadata
            FileMetadata* new_file = &files[file_count];
            strncpy(new_file->filename, cmd_msg.filename, MAX_FILENAME_LENGTH - 1);
            strncpy(new_file->owner, cmd_msg.owner, MAX_USERNAME_LENGTH - 1);
            strncpy(new_file->ss_id, storage_servers[ss_idx].ss_id, MAX_ID_LENGTH - 1);
            new_file->access_count = 0;
            new_file->created_time = time(NULL);
            new_file->last_accessed = new_file->created_time;
            new_file->file_size = 0;
            new_file->word_count = 0;
            new_file->char_count = 0;
            
            int new_file_idx = file_count;
            file_count++;
            storage_servers[ss_idx].file_count++;
            
            // Add to Trie for efficient search
            pthread_mutex_lock(&trie_mutex);
            trie_insert(trie_root, cmd_msg.filename, new_file_idx);
            pthread_mutex_unlock(&trie_mutex);
            
            // Add to cache
            pthread_mutex_lock(&cache_mutex);
            cache_add(cmd_msg.filename, new_file_idx);
            pthread_mutex_unlock(&cache_mutex);
            
            // Send success response to client
            response.type = MSG_CREATE_FILE_ACK;
            snprintf(response.message, sizeof(response.message), 
                     "File '%s' created successfully on storage server '%s'", 
                     cmd_msg.filename, storage_servers[ss_idx].ss_id);
            send(client_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), 
                     "File '%s' created by '%s' on SS '%s' (Total files: %d, SS files: %d)", 
                     cmd_msg.filename, cmd_msg.owner, storage_servers[ss_idx].ss_id, 
                     file_count, storage_servers[ss_idx].file_count);
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "SUCCESS", log_msg);
            
            pthread_mutex_unlock(&ss_mutex);
            pthread_mutex_unlock(&files_mutex);
            
        } else if (cmd_msg.type == MSG_VIEW_FILES) {
            // Handle VIEW FILES request
            pthread_mutex_lock(&files_mutex);
            pthread_mutex_lock(&ss_mutex);
            
            Message response;
            memset(&response, 0, sizeof(Message));
            response.type = MSG_VIEW_FILES_RESPONSE;
            response.view_flags = cmd_msg.view_flags;
            response.file_count = 0;
            
            // Filter files based on flags
            for (int i = 0; i < file_count; i++) {
                int include = 0;
                
                // Check if the storage server hosting this file is active
                if (!is_ss_active(files[i].ss_id)) {
                    continue;  // Skip files from inactive storage servers
                }
                
                if (cmd_msg.view_flags.show_all) {
                    // Show all files
                    include = 1;
                } else {
                    // Show only files user has access to
                    include = has_file_access(&files[i], cmd_msg.client_id, ACCESS_READ);
                }
                
                if (include && response.file_count < 10) {
                    response.files[response.file_count] = files[i];
                    response.file_count++;
                }
            }
            
            pthread_mutex_unlock(&ss_mutex);
            
            send(client_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), 
                     "VIEW request from '%s' (flags: %s%s) - returned %d files", 
                     cmd_msg.client_id, 
                     cmd_msg.view_flags.show_all ? "a" : "",
                     cmd_msg.view_flags.show_details ? "l" : "",
                     response.file_count);
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "SUCCESS", log_msg);
            
            pthread_mutex_unlock(&files_mutex);
        } else if (cmd_msg.type == MSG_DELETE_FILE) {
            // Handle DELETE FILE request
            Message response;
            memset(&response, 0, sizeof(Message));
            strncpy(response.client_id, cmd_msg.client_id, MAX_USERNAME_LENGTH - 1);
            strncpy(response.filename, cmd_msg.filename, MAX_FILENAME_LENGTH - 1);
            
            // Find the file using efficient search (handles its own locking)
            int file_idx = find_file_efficient(cmd_msg.filename);
            
            if (file_idx == -1) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                        "Error: File '%s' not found", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "DELETE request from '%s' for file '%s' - file not found", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                continue;
            }
            
            pthread_mutex_lock(&files_mutex);
            pthread_mutex_lock(&ss_mutex);
            
            // Check if the user is the owner of the file
            if (strcmp(files[file_idx].owner, cmd_msg.client_id) != 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                        "Error: Only the owner can delete this file");
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "DELETE request from '%s' for file '%s' - access denied (not owner)", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Find the storage server
            int ss_idx = -1;
            for (int i = 0; i < MAX_STORAGE_SERVERS; i++) {
                if (storage_servers[i].socket_fd > 0 && 
                    strcmp(storage_servers[i].ss_id, files[file_idx].ss_id) == 0) {
                    ss_idx = i;
                    break;
                }
            }
            
            if (ss_idx == -1 || !storage_servers[ss_idx].active) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                        "Error: Storage server for this file is not available");
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "DELETE request from '%s' for file '%s' - storage server unavailable", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Send delete request to storage server
            Message ss_msg;
            memset(&ss_msg, 0, sizeof(Message));
            ss_msg.type = MSG_DELETE_FILE;
            strncpy(ss_msg.filename, cmd_msg.filename, MAX_FILENAME_LENGTH - 1);
            
            if (send(storage_servers[ss_idx].socket_fd, &ss_msg, sizeof(Message), 0) < 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                        "Error: Failed to communicate with storage server");
                send(client_socket, &response, sizeof(Message), 0);
                
                // Mark server as inactive
                storage_servers[ss_idx].active = 0;
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "DELETE request from '%s' for file '%s' - SS communication failed", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Wait for acknowledgment from storage server
            Message ss_ack;
            int ss_bytes = recv(storage_servers[ss_idx].socket_fd, &ss_ack, sizeof(Message), 0);
            
            if (ss_bytes <= 0 || ss_ack.type != MSG_DELETE_FILE_ACK) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                        "Error: Storage server failed to delete file");
                send(client_socket, &response, sizeof(Message), 0);
                
                if (ss_bytes <= 0) {
                    storage_servers[ss_idx].active = 0;
                }
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "DELETE request from '%s' for file '%s' - SS delete failed", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Remove file from metadata
            char deleted_filename[MAX_FILENAME_LENGTH];
            strncpy(deleted_filename, files[file_idx].filename, MAX_FILENAME_LENGTH - 1);
            
            // Remove from Trie
            pthread_mutex_lock(&trie_mutex);
            trie_delete(trie_root, deleted_filename);
            pthread_mutex_unlock(&trie_mutex);
            
            // Remove from cache
            pthread_mutex_lock(&cache_mutex);
            cache_invalidate(deleted_filename);
            pthread_mutex_unlock(&cache_mutex);
            
            // Remove from files array by shifting remaining files
            for (int i = file_idx; i < file_count - 1; i++) {
                files[i] = files[i + 1];
            }
            file_count--;
            storage_servers[ss_idx].file_count--;
            
            // Send success response to client
            response.type = MSG_DELETE_FILE_ACK;
            snprintf(response.message, sizeof(response.message), 
                    "Success: File '%s' deleted successfully", deleted_filename);
            send(client_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), 
                     "DELETE request from '%s' for file '%s' - success", 
                     cmd_msg.client_id, deleted_filename);
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "SUCCESS", log_msg);
            
            pthread_mutex_unlock(&ss_mutex);
            pthread_mutex_unlock(&files_mutex);
            
        } else if (cmd_msg.type == MSG_READ_FILE) {
            // Handle READ FILE request
            Message response;
            memset(&response, 0, sizeof(Message));
            strncpy(response.client_id, cmd_msg.client_id, MAX_USERNAME_LENGTH - 1);
            strncpy(response.filename, cmd_msg.filename, MAX_FILENAME_LENGTH - 1);
            
            // Find the file using efficient search (handles its own locking)
            int file_idx = find_file_efficient(cmd_msg.filename);
            
            if (file_idx == -1) {
                response.type = MSG_ERROR;
                response.status = 0;
                snprintf(response.message, sizeof(response.message), 
                        "Error: File '%s' not found", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "READ request from '%s' for file '%s' - file not found", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                continue;
            }
            
            pthread_mutex_lock(&files_mutex);
            pthread_mutex_lock(&ss_mutex);
            
            // Find the storage server
            int ss_idx = -1;
            for (int i = 0; i < MAX_STORAGE_SERVERS; i++) {
                if (storage_servers[i].socket_fd > 0 && 
                    strcmp(storage_servers[i].ss_id, files[file_idx].ss_id) == 0) {
                    ss_idx = i;
                    break;
                }
            }
            
            if (ss_idx == -1 || !storage_servers[ss_idx].active) {
                response.type = MSG_ERROR;
                response.status = 0;
                snprintf(response.message, sizeof(response.message), 
                        "Error: Storage server for this file is not available");
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "READ request from '%s' for file '%s' - storage server unavailable", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Send read request to storage server
            Message ss_msg;
            memset(&ss_msg, 0, sizeof(Message));
            ss_msg.type = MSG_READ_FILE;
            strncpy(ss_msg.filename, cmd_msg.filename, MAX_FILENAME_LENGTH - 1);
            
            if (send(storage_servers[ss_idx].socket_fd, &ss_msg, sizeof(Message), 0) < 0) {
                response.type = MSG_ERROR;
                response.status = 0;
                snprintf(response.message, sizeof(response.message), 
                        "Error: Failed to communicate with storage server");
                send(client_socket, &response, sizeof(Message), 0);
                
                // Mark server as inactive
                storage_servers[ss_idx].active = 0;
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "READ request from '%s' for file '%s' - SS communication failed", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Wait for response from storage server (contains file content)
            Message ss_response;
            int ss_bytes = recv(storage_servers[ss_idx].socket_fd, &ss_response, sizeof(Message), 0);
            
            if (ss_bytes <= 0 || ss_response.type != MSG_READ_FILE_RESPONSE) {
                response.type = MSG_ERROR;
                response.status = 0;
                snprintf(response.message, sizeof(response.message), 
                        "Error: Storage server failed to read file");
                send(client_socket, &response, sizeof(Message), 0);
                
                if (ss_bytes <= 0) {
                    storage_servers[ss_idx].active = 0;
                }
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "READ request from '%s' for file '%s' - SS read failed", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Update last accessed time
            files[file_idx].last_accessed = time(NULL);
            
            // Forward the file content to client
            send(client_socket, &ss_response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), 
                     "READ request from '%s' for file '%s' - success", 
                     cmd_msg.client_id, cmd_msg.filename);
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "SUCCESS", log_msg);
            
            pthread_mutex_unlock(&ss_mutex);
            pthread_mutex_unlock(&files_mutex);
            
        } else if (cmd_msg.type == MSG_INFO_FILE) {
            // Handle INFO FILE request
            Message response;
            memset(&response, 0, sizeof(Message));
            response.type = MSG_INFO_FILE_RESPONSE;
            strncpy(response.client_id, cmd_msg.client_id, MAX_USERNAME_LENGTH - 1);
            strncpy(response.filename, cmd_msg.filename, MAX_FILENAME_LENGTH - 1);
            
            // Find the file using efficient search (handles its own locking)
            int file_idx = find_file_efficient(cmd_msg.filename);
            
            if (file_idx == -1) {
                response.status = 0;  // File not found
                snprintf(response.message, sizeof(response.message), 
                        "File '%s' not found", cmd_msg.filename);
            } else {
                // Lock only when accessing file data
                pthread_mutex_lock(&files_mutex);
                
                // INFO is accessible to all users - no access check needed
                response.status = 1;  // Success
                response.file_info = files[file_idx];
                snprintf(response.message, sizeof(response.message), 
                        "File information retrieved successfully");
                
                pthread_mutex_unlock(&files_mutex);
            }
            
            send(client_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), 
                     "INFO request from '%s' for file '%s' - %s", 
                     cmd_msg.client_id, cmd_msg.filename,
                     response.status ? "success" : "failed");
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", 
                       response.status ? "SUCCESS" : "FAILURE", log_msg);
        } else if (cmd_msg.type == MSG_LIST_USERS) {
            // Handle LIST USERS request
            pthread_mutex_lock(&clients_mutex);
            
            Message response;
            memset(&response, 0, sizeof(Message));
            response.type = MSG_LIST_USERS_RESPONSE;
            strncpy(response.client_id, cmd_msg.client_id, MAX_USERNAME_LENGTH - 1);
            response.user_count = 0;
            
            // Collect all registered users
            for (int i = 0; i < MAX_CLIENTS && response.user_count < 100; i++) {
                if (clients[i].socket_fd > 0 && strlen(clients[i].client_id) > 0) {
                    strncpy(response.user_list[response.user_count], 
                           clients[i].client_id, MAX_USERNAME_LENGTH - 1);
                    response.user_count++;
                }
            }
            
            pthread_mutex_unlock(&clients_mutex);
            
            send(client_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), 
                     "LIST request from '%s' - returned %d users", 
                     cmd_msg.client_id, response.user_count);
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "SUCCESS", log_msg);
        }
    }
    
    return NULL;
}

// Function to handle storage server connections
void* handle_storage_server(void* arg) {
    int ss_socket = *(int*)arg;
    free(arg);
    
    Message msg;
    int bytes_received = recv(ss_socket, &msg, sizeof(Message), 0);
    
    if (bytes_received <= 0) {
        log_error("NM_SERVER", "Failed to receive storage server registration");
        log_to_file(nm_log_file, "NM_SERVER", "ERROR", "Failed to receive storage server registration");
        close(ss_socket);
        return NULL;
    }
    
    if (msg.type == MSG_SS_REGISTER) {
        pthread_mutex_lock(&ss_mutex);
        
        // Check for duplicate storage server ID
        int existing_idx = find_ss_by_id(msg.ss_id);
        if (existing_idx >= 0) {
            Message response;
            response.type = MSG_ERROR;
            snprintf(response.message, sizeof(response.message), 
                     "Storage Server with ID '%s' already exists. Use -reconnect flag to reconnect.", msg.ss_id);
            send(ss_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), "Rejected duplicate storage server ID: %s", msg.ss_id);
            log_error("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
            
            pthread_mutex_unlock(&ss_mutex);
            close(ss_socket);
            return NULL;
        }
        
        // Check for duplicate storage path
        int path_idx = find_ss_by_path(msg.storage_path);
        if (path_idx >= 0) {
            Message response;
            response.type = MSG_ERROR;
            snprintf(response.message, sizeof(response.message), 
                     "Storage Server with path '%s' already exists (owned by '%s').", 
                     msg.storage_path, storage_servers[path_idx].ss_id);
            send(ss_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), "Rejected duplicate storage path: %s", msg.storage_path);
            log_error("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
            
            pthread_mutex_unlock(&ss_mutex);
            close(ss_socket);
            return NULL;
        }
        
        // Check if storage server limit reached
        if (ss_count >= MAX_STORAGE_SERVERS) {
            Message response;
            response.type = MSG_ERROR;
            strcpy(response.message, "Maximum storage servers reached");
            send(ss_socket, &response, sizeof(Message), 0);
            
            log_to_file(nm_log_file, "NM_SERVER", "ERROR", "Maximum storage servers reached");
            pthread_mutex_unlock(&ss_mutex);
            close(ss_socket);
            return NULL;
        }
        
        // Add storage server to the list
        storage_servers[ss_count].socket_fd = ss_socket;
        strncpy(storage_servers[ss_count].ss_id, msg.ss_id, MAX_ID_LENGTH - 1);
        strncpy(storage_servers[ss_count].storage_path, msg.storage_path, MAX_PATH_LENGTH - 1);
        storage_servers[ss_count].active = 1;
        storage_servers[ss_count].file_count = 0;
        ss_count++;
        
        char log_msg[512];
        snprintf(log_msg, sizeof(log_msg), 
                 "Storage Server '%s' registered successfully with path '%s' (Total: %d)", 
                 msg.ss_id, msg.storage_path, ss_count);
        log_message("NM_SERVER", log_msg);
        log_to_file(nm_log_file, "NM_SERVER", "REQUEST", "Storage server registration request received");
        log_to_file(nm_log_file, "NM_SERVER", "ACK", log_msg);
        
        // Send acknowledgment
        Message response;
        response.type = MSG_SS_REGISTER_ACK;
        snprintf(response.message, sizeof(response.message), 
                 "Storage Server '%s' connected successfully to Name Server", msg.ss_id);
        send(ss_socket, &response, sizeof(Message), 0);
        
        pthread_mutex_unlock(&ss_mutex);
    } else if (msg.type == MSG_SS_RECONNECT) {
        pthread_mutex_lock(&ss_mutex);
        
        // Find existing storage server
        int existing_idx = find_ss_by_id(msg.ss_id);
        if (existing_idx < 0) {
            Message response;
            response.type = MSG_ERROR;
            snprintf(response.message, sizeof(response.message), 
                     "Storage Server with ID '%s' not found. Use -new flag for first connection.", msg.ss_id);
            send(ss_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), "Storage server reconnect failed: %s not found", msg.ss_id);
            log_error("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
            
            pthread_mutex_unlock(&ss_mutex);
            close(ss_socket);
            return NULL;
        }
        
        // Update socket and mark as active
        close(storage_servers[existing_idx].socket_fd);
        storage_servers[existing_idx].socket_fd = ss_socket;
        storage_servers[existing_idx].active = 1;
        
        char log_msg[512];
        snprintf(log_msg, sizeof(log_msg), "Storage Server '%s' reconnected successfully", msg.ss_id);
        log_message("NM_SERVER", log_msg);
        log_to_file(nm_log_file, "NM_SERVER", "REQUEST", "Storage server reconnection request received");
        log_to_file(nm_log_file, "NM_SERVER", "ACK", log_msg);
        
        // Send acknowledgment with the stored path
        Message response;
        response.type = MSG_SS_RECONNECT_ACK;
        snprintf(response.message, sizeof(response.message), 
                 "Storage Server '%s' reconnected successfully to Name Server", msg.ss_id);
        strncpy(response.storage_path, storage_servers[existing_idx].storage_path, MAX_PATH_LENGTH - 1);
        send(ss_socket, &response, sizeof(Message), 0);
        
        pthread_mutex_unlock(&ss_mutex);
    }
    
    // Keep connection alive and monitor for disconnection
    // We'll receive commands from NM to SS here in the future
    // For now, we just monitor the connection
    char ss_id_copy[MAX_ID_LENGTH];
    pthread_mutex_lock(&ss_mutex);
    int ss_idx = -1;
    for (int i = 0; i < ss_count; i++) {
        if (storage_servers[i].socket_fd == ss_socket) {
            ss_idx = i;
            strncpy(ss_id_copy, storage_servers[i].ss_id, MAX_ID_LENGTH - 1);
            break;
        }
    }
    pthread_mutex_unlock(&ss_mutex);
    
    // Monitor connection - poll for disconnection
    while (1) {
        char check_buf[1];
        int result = recv(ss_socket, check_buf, sizeof(check_buf), MSG_PEEK | MSG_DONTWAIT);
        
        if (result == 0 || (result < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
            // Connection closed or error
            pthread_mutex_lock(&ss_mutex);
            if (ss_idx >= 0) {
                storage_servers[ss_idx].active = 0;
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "Storage Server '%s' disconnected - marked as inactive", 
                         ss_id_copy);
                log_message("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
            }
            pthread_mutex_unlock(&ss_mutex);
            break;
        }
        
        sleep(1);
    }
    
    close(ss_socket);
    return NULL;
}

int main() {
    int server_socket;
    struct sockaddr_in server_addr, client_addr;
    socklen_t addr_len = sizeof(client_addr);
    
    log_message("NM_SERVER", "Starting Name Server...");
    
    // Initialize Trie for efficient file search
    trie_root = create_trie_node();
    if (!trie_root) {
        log_error("NM_SERVER", "Failed to initialize Trie");
        exit(EXIT_FAILURE);
    }
    log_message("NM_SERVER", "Trie initialized for efficient file search");
    
    // Initialize cache
    cache_count = 0;
    log_message("NM_SERVER", "Search cache initialized");
    
    // Open log file
    nm_log_file = fopen("nm_server.log", "a");
    if (nm_log_file == NULL) {
        log_error("NM_SERVER", "Failed to open log file");
    } else {
        log_to_file(nm_log_file, "NM_SERVER", "INFO", "Name Server starting...");
        log_to_file(nm_log_file, "NM_SERVER", "INFO", "Trie and cache initialized");
    }
    
    // Create socket
    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket < 0) {
        log_error("NM_SERVER", "Failed to create socket");
        log_to_file(nm_log_file, "NM_SERVER", "ERROR", "Failed to create socket");
        if (nm_log_file) fclose(nm_log_file);
        exit(EXIT_FAILURE);
    }
    
    // Set socket options to reuse address
    int opt = 1;
    if (setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        log_error("NM_SERVER", "Failed to set socket options");
        log_to_file(nm_log_file, "NM_SERVER", "ERROR", "Failed to set socket options");
        close(server_socket);
        if (nm_log_file) fclose(nm_log_file);
        exit(EXIT_FAILURE);
    }
    
    // Setup server address
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(NM_PORT);
    
    // Bind socket
    if (bind(server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        log_error("NM_SERVER", "Failed to bind socket");
        log_to_file(nm_log_file, "NM_SERVER", "ERROR", "Failed to bind socket");
        close(server_socket);
        if (nm_log_file) fclose(nm_log_file);
        exit(EXIT_FAILURE);
    }
    
    // Listen for connections
    if (listen(server_socket, 10) < 0) {
        log_error("NM_SERVER", "Failed to listen on socket");
        log_to_file(nm_log_file, "NM_SERVER", "ERROR", "Failed to listen on socket");
        close(server_socket);
        if (nm_log_file) fclose(nm_log_file);
        exit(EXIT_FAILURE);
    }
    
    char log_msg[256];
    snprintf(log_msg, sizeof(log_msg), "Name Server listening on port %d", NM_PORT);
    log_message("NM_SERVER", log_msg);
    log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
    
    // Accept connections
    while (1) {
        int* client_socket = malloc(sizeof(int));
        *client_socket = accept(server_socket, (struct sockaddr*)&client_addr, &addr_len);
        
        if (*client_socket < 0) {
            log_error("NM_SERVER", "Failed to accept connection");
            log_to_file(nm_log_file, "NM_SERVER", "ERROR", "Failed to accept connection");
            free(client_socket);
            continue;
        }
        
        char conn_log[256];
        snprintf(conn_log, sizeof(conn_log), "New connection from %s:%d", 
                 inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));
        log_message("NM_SERVER", conn_log);
        log_to_file(nm_log_file, "NM_SERVER", "INFO", conn_log);
        
        // Peek at the message type to determine if it's a client or storage server
        Message peek_msg;
        int peek_bytes = recv(*client_socket, &peek_msg, sizeof(Message), MSG_PEEK);
        
        if (peek_bytes > 0) {
            pthread_t thread_id;
            if (peek_msg.type == MSG_CLIENT_REGISTER || peek_msg.type == MSG_CLIENT_RECONNECT) {
                pthread_create(&thread_id, NULL, handle_client, client_socket);
            } else if (peek_msg.type == MSG_SS_REGISTER || peek_msg.type == MSG_SS_RECONNECT) {
                pthread_create(&thread_id, NULL, handle_storage_server, client_socket);
            } else {
                log_error("NM_SERVER", "Unknown connection type");
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", "Unknown connection type");
                close(*client_socket);
                free(client_socket);
            }
            pthread_detach(thread_id);
        } else {
            close(*client_socket);
            free(client_socket);
        }
    }
    
    close(server_socket);
    
    // Cleanup Trie
    if (trie_root) {
        free_trie(trie_root);
        log_message("NM_SERVER", "Trie cleaned up");
    }
    
    if (nm_log_file) fclose(nm_log_file);
    return 0;
}
