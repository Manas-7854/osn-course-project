#include "../common/common.h"
#include "nm_file_manager.h"
#include "nm_trie.h"
#include "nm_cache.h"
#include "nm_server_handlers.h"

// All global variables are now accessible via nm_file_manager.h extern declarations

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
            
            // Check access control: user must have read access
            if (!has_file_access(&files[file_idx], cmd_msg.client_id, ACCESS_READ)) {
                response.type = MSG_ERROR;
                response.status = 0;
                snprintf(response.message, sizeof(response.message), 
                        "Error: Access denied. You don't have permission to read file '%s'", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "READ request from '%s' for file '%s' - access denied (no read permission)", 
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
            
        } else if (cmd_msg.type == MSG_WRITE_FILE) {
            // Handle WRITE FILE request (lock acquisition)
            Message response;
            memset(&response, 0, sizeof(Message));
            strncpy(response.client_id, cmd_msg.client_id, MAX_USERNAME_LENGTH - 1);
            strncpy(response.filename, cmd_msg.filename, MAX_FILENAME_LENGTH - 1);
            response.sentence_number = cmd_msg.sentence_number;
            
            // Find the file using efficient search
            int file_idx = find_file_efficient(cmd_msg.filename);
            
            if (file_idx == -1) {
                response.type = MSG_ERROR;
                response.status = 0;
                snprintf(response.message, sizeof(response.message), 
                        "Error: File '%s' not found", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "WRITE request from '%s' for file '%s' - file not found", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                continue;
            }
            
            pthread_mutex_lock(&files_mutex);
            pthread_mutex_lock(&ss_mutex);
            
            // Check write access
            if (!has_file_access(&files[file_idx], cmd_msg.client_id, ACCESS_WRITE)) {
                response.type = MSG_WRITE_FILE_DENIED;
                response.status = 0;
                snprintf(response.message, sizeof(response.message), 
                        "Error: You don't have write permission for file '%s'", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "WRITE request from '%s' for file '%s' - permission denied", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "DENIED", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Find storage server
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
                         "WRITE request from '%s' for file '%s' - storage server unavailable", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Forward lock request to storage server
            Message ss_msg;
            memset(&ss_msg, 0, sizeof(Message));
            ss_msg.type = MSG_WRITE_LOCK_SENTENCE;
            strncpy(ss_msg.filename, cmd_msg.filename, MAX_FILENAME_LENGTH - 1);
            strncpy(ss_msg.client_id, cmd_msg.client_id, MAX_USERNAME_LENGTH - 1);
            ss_msg.sentence_number = cmd_msg.sentence_number;
            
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
                         "WRITE request from '%s' for file '%s' - SS communication failed", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Wait for lock response from SS
            Message ss_response;
            int ss_bytes = recv(storage_servers[ss_idx].socket_fd, &ss_response, sizeof(Message), 0);
            
            if (ss_bytes <= 0) {
                response.type = MSG_ERROR;
                response.status = 0;
                snprintf(response.message, sizeof(response.message), 
                        "Error: Storage server failed to respond");
                send(client_socket, &response, sizeof(Message), 0);
                
                storage_servers[ss_idx].active = 0;
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "WRITE request from '%s' for file '%s' - SS no response", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Forward SS response to client
            send(client_socket, &ss_response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg),
                     "WRITE lock request from '%s' for file '%s' sentence %d - %s",
                     cmd_msg.client_id, cmd_msg.filename, cmd_msg.sentence_number,
                     ss_response.type == MSG_WRITE_LOCK_ACK ? "granted" : "denied");
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", 
                       ss_response.type == MSG_WRITE_LOCK_ACK ? "SUCCESS" : "DENIED", log_msg);
            
            pthread_mutex_unlock(&ss_mutex);
            pthread_mutex_unlock(&files_mutex);
            
        } else if (cmd_msg.type == MSG_WRITE_UPDATE_WORD) {
            // Forward word update to storage server
            int file_idx = find_file_efficient(cmd_msg.filename);
            
            if (file_idx == -1) {
                Message response;
                memset(&response, 0, sizeof(Message));
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                        "Error: File '%s' not found", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "WRITE UPDATE from '%s' for file '%s' - file not found", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                continue;
            }
            
            pthread_mutex_lock(&files_mutex);
            pthread_mutex_lock(&ss_mutex);
            
            // Find storage server
            int ss_idx = -1;
            for (int i = 0; i < MAX_STORAGE_SERVERS; i++) {
                if (storage_servers[i].socket_fd > 0 && 
                    strcmp(storage_servers[i].ss_id, files[file_idx].ss_id) == 0) {
                    ss_idx = i;
                    break;
                }
            }
            
            if (ss_idx != -1 && storage_servers[ss_idx].active) {
                // Forward to SS
                if (send(storage_servers[ss_idx].socket_fd, &cmd_msg, sizeof(Message), 0) < 0) {
                    storage_servers[ss_idx].active = 0;
                    
                    Message response;
                    memset(&response, 0, sizeof(Message));
                    response.type = MSG_ERROR;
                    snprintf(response.message, sizeof(response.message), 
                            "Error: Failed to communicate with storage server");
                    send(client_socket, &response, sizeof(Message), 0);
                    
                    char log_msg[512];
                    snprintf(log_msg, sizeof(log_msg), 
                             "WRITE UPDATE from '%s' - SS communication failed", 
                             cmd_msg.client_id);
                    log_error("NM_SERVER", log_msg);
                    log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                } else {
                    // Wait for response and forward to client
                    Message ss_response;
                    int ss_bytes = recv(storage_servers[ss_idx].socket_fd, &ss_response, sizeof(Message), 0);
                    
                    if (ss_bytes > 0) {
                        send(client_socket, &ss_response, sizeof(Message), 0);
                        
                        // Update last accessed time
                        files[file_idx].last_accessed = time(NULL);
                        
                        char log_msg[512];
                        snprintf(log_msg, sizeof(log_msg),
                                 "WRITE UPDATE from '%s' for file '%s' sentence %d word %d - %s",
                                 cmd_msg.client_id, cmd_msg.filename, 
                                 cmd_msg.sentence_number, cmd_msg.word_index,
                                 ss_response.type == MSG_WRITE_UPDATE_ACK ? "success" : "failed");
                        log_message("NM_SERVER", log_msg);
                        log_to_file(nm_log_file, "NM_SERVER", 
                                   ss_response.type == MSG_WRITE_UPDATE_ACK ? "SUCCESS" : "ERROR", 
                                   log_msg);
                    } else {
                        storage_servers[ss_idx].active = 0;
                        
                        Message response;
                        memset(&response, 0, sizeof(Message));
                        response.type = MSG_ERROR;
                        snprintf(response.message, sizeof(response.message), 
                                "Error: Storage server failed to respond");
                        send(client_socket, &response, sizeof(Message), 0);
                    }
                }
            } else {
                Message response;
                memset(&response, 0, sizeof(Message));
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                        "Error: Storage server not available");
                send(client_socket, &response, sizeof(Message), 0);
            }
            
            pthread_mutex_unlock(&ss_mutex);
            pthread_mutex_unlock(&files_mutex);
            
        } else if (cmd_msg.type == MSG_WRITE_ADD_SENTENCE) {
            // Forward add sentence request to storage server
            int file_idx = find_file_efficient(cmd_msg.filename);
            
            if (file_idx == -1) {
                Message response;
                memset(&response, 0, sizeof(Message));
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                        "Error: File '%s' not found", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "ADD_SENTENCE from '%s' for file '%s' - file not found", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                continue;
            }
            
            pthread_mutex_lock(&files_mutex);
            pthread_mutex_lock(&ss_mutex);
            
            // Find storage server
            int ss_idx = -1;
            for (int i = 0; i < MAX_STORAGE_SERVERS; i++) {
                if (storage_servers[i].socket_fd > 0 && 
                    strcmp(storage_servers[i].ss_id, files[file_idx].ss_id) == 0) {
                    ss_idx = i;
                    break;
                }
            }
            
            if (ss_idx != -1 && storage_servers[ss_idx].active) {
                // Forward to SS
                if (send(storage_servers[ss_idx].socket_fd, &cmd_msg, sizeof(Message), 0) < 0) {
                    storage_servers[ss_idx].active = 0;
                    
                    Message response;
                    memset(&response, 0, sizeof(Message));
                    response.type = MSG_ERROR;
                    snprintf(response.message, sizeof(response.message), 
                            "Error: Failed to communicate with storage server");
                    send(client_socket, &response, sizeof(Message), 0);
                    
                    char log_msg[512];
                    snprintf(log_msg, sizeof(log_msg), 
                             "ADD_SENTENCE from '%s' - SS communication failed", 
                             cmd_msg.client_id);
                    log_error("NM_SERVER", log_msg);
                    log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                } else {
                    // Wait for response and forward to client
                    Message ss_response;
                    int ss_bytes = recv(storage_servers[ss_idx].socket_fd, &ss_response, sizeof(Message), 0);
                    
                    if (ss_bytes > 0) {
                        send(client_socket, &ss_response, sizeof(Message), 0);
                        
                        // Update last accessed time
                        files[file_idx].last_accessed = time(NULL);
                        
                        char log_msg[512];
                        snprintf(log_msg, sizeof(log_msg),
                                 "ADD_SENTENCE from '%s' for file '%s' with delimiter '%c' - %s",
                                 cmd_msg.client_id, cmd_msg.filename, cmd_msg.delimiter,
                                 ss_response.type == MSG_WRITE_ADD_SENTENCE_ACK ? "success" : "failed");
                        log_message("NM_SERVER", log_msg);
                        log_to_file(nm_log_file, "NM_SERVER", 
                                   ss_response.type == MSG_WRITE_ADD_SENTENCE_ACK ? "SUCCESS" : "ERROR", 
                                   log_msg);
                    } else {
                        storage_servers[ss_idx].active = 0;
                        
                        Message response;
                        memset(&response, 0, sizeof(Message));
                        response.type = MSG_ERROR;
                        snprintf(response.message, sizeof(response.message), 
                                "Error: Storage server failed to respond");
                        send(client_socket, &response, sizeof(Message), 0);
                    }
                }
            } else {
                Message response;
                memset(&response, 0, sizeof(Message));
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                        "Error: Storage server not available");
                send(client_socket, &response, sizeof(Message), 0);
            }
            
            pthread_mutex_unlock(&ss_mutex);
            pthread_mutex_unlock(&files_mutex);
            
        } else if (cmd_msg.type == MSG_WRITE_RELEASE_LOCK) {
            // Forward lock release to storage server
            int file_idx = find_file_efficient(cmd_msg.filename);
            
            if (file_idx == -1) {
                Message response;
                memset(&response, 0, sizeof(Message));
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                        "Error: File '%s' not found", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "WRITE RELEASE from '%s' for file '%s' - file not found", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                continue;
            }
            
            pthread_mutex_lock(&files_mutex);
            pthread_mutex_lock(&ss_mutex);
            
            // Find storage server
            int ss_idx = -1;
            for (int i = 0; i < MAX_STORAGE_SERVERS; i++) {
                if (storage_servers[i].socket_fd > 0 && 
                    strcmp(storage_servers[i].ss_id, files[file_idx].ss_id) == 0) {
                    ss_idx = i;
                    break;
                }
            }
            
            if (ss_idx != -1 && storage_servers[ss_idx].active) {
                // Forward to SS
                if (send(storage_servers[ss_idx].socket_fd, &cmd_msg, sizeof(Message), 0) < 0) {
                    storage_servers[ss_idx].active = 0;
                    
                    Message response;
                    memset(&response, 0, sizeof(Message));
                    response.type = MSG_ERROR;
                    snprintf(response.message, sizeof(response.message), 
                            "Error: Failed to communicate with storage server");
                    send(client_socket, &response, sizeof(Message), 0);
                    
                    char log_msg[512];
                    snprintf(log_msg, sizeof(log_msg), 
                             "WRITE RELEASE from '%s' - SS communication failed", 
                             cmd_msg.client_id);
                    log_error("NM_SERVER", log_msg);
                    log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                } else {
                    // Wait for response and forward to client
                    Message ss_response;
                    int ss_bytes = recv(storage_servers[ss_idx].socket_fd, &ss_response, sizeof(Message), 0);
                    
                    if (ss_bytes > 0) {
                        send(client_socket, &ss_response, sizeof(Message), 0);
                        
                        char log_msg[512];
                        snprintf(log_msg, sizeof(log_msg),
                                 "WRITE RELEASE from '%s' for file '%s' sentence %d - %s",
                                 cmd_msg.client_id, cmd_msg.filename, cmd_msg.sentence_number,
                                 ss_response.type == MSG_WRITE_RELEASE_ACK ? "success" : "failed");
                        log_message("NM_SERVER", log_msg);
                        log_to_file(nm_log_file, "NM_SERVER", 
                                   ss_response.type == MSG_WRITE_RELEASE_ACK ? "SUCCESS" : "ERROR", 
                                   log_msg);
                        
                        // After successful release, expect file statistics update from SS
                        if (ss_response.type == MSG_WRITE_RELEASE_ACK) {
                            Message stats_msg;
                            int stats_bytes = recv(storage_servers[ss_idx].socket_fd, &stats_msg, sizeof(Message), 0);
                            
                            if (stats_bytes > 0 && stats_msg.type == MSG_UPDATE_FILE_STATS) {
                                // Update file statistics
                                files[file_idx].word_count = stats_msg.file_info.word_count;
                                files[file_idx].char_count = stats_msg.file_info.char_count;
                                files[file_idx].file_size = stats_msg.file_info.file_size;
                                files[file_idx].last_accessed = stats_msg.file_info.last_accessed;
                                
                                char stats_log[512];
                                snprintf(stats_log, sizeof(stats_log),
                                         "Updated stats for '%s': words=%d, chars=%d",
                                         stats_msg.filename, stats_msg.file_info.word_count,
                                         stats_msg.file_info.char_count);
                                log_to_file(nm_log_file, "NM_SERVER", "INFO", stats_log);
                            }
                        }
                    } else {
                        storage_servers[ss_idx].active = 0;
                        
                        Message response;
                        memset(&response, 0, sizeof(Message));
                        response.type = MSG_ERROR;
                        snprintf(response.message, sizeof(response.message), 
                                "Error: Storage server failed to respond");
                        send(client_socket, &response, sizeof(Message), 0);
                    }
                }
            } else {
                Message response;
                memset(&response, 0, sizeof(Message));
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                        "Error: Storage server not available");
                send(client_socket, &response, sizeof(Message), 0);
            }
            
            pthread_mutex_unlock(&ss_mutex);
            pthread_mutex_unlock(&files_mutex);
        } else if (cmd_msg.type == MSG_STREAM_FILE) {
            // Handle STREAM FILE request
            pthread_mutex_lock(&files_mutex);
            pthread_mutex_lock(&ss_mutex);
            
            Message response;
            memset(&response, 0, sizeof(Message));
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), "STREAM request from client '%s' for file '%s'", 
                     cmd_msg.client_id, cmd_msg.filename);
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "REQUEST", log_msg);
            
            // Find file using efficient search
            pthread_mutex_unlock(&files_mutex);
            int file_idx = find_file_efficient(cmd_msg.filename);
            pthread_mutex_lock(&files_mutex);
            
            if (file_idx < 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: File '%s' not found", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                snprintf(log_msg, sizeof(log_msg), "STREAM failed: File '%s' not found", cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Check if user has read access
            if (!has_file_access(&files[file_idx], cmd_msg.client_id, ACCESS_READ)) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: You don't have read access to file '%s'", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                snprintf(log_msg, sizeof(log_msg), 
                         "STREAM denied: User '%s' lacks read access to file '%s'", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Find the storage server that has this file
            int ss_idx = find_ss_by_id(files[file_idx].ss_id);
            
            if (ss_idx < 0 || !storage_servers[ss_idx].active) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: Storage server for file '%s' is not available", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                snprintf(log_msg, sizeof(log_msg), 
                         "STREAM failed: Storage server for file '%s' is not available", 
                         cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Update last accessed time
            files[file_idx].last_accessed = time(NULL);
            
            // Send storage server connection info to client
            response.type = MSG_STREAM_FILE_RESPONSE;
            response.status = 1;
            strncpy(response.ss_id, storage_servers[ss_idx].ss_id, MAX_ID_LENGTH - 1);
            response.port = storage_servers[ss_idx].client_port;
            strncpy(response.filename, cmd_msg.filename, MAX_FILENAME_LENGTH - 1);
            
            // Get SS IP address (from the storage server's socket connection)
            struct sockaddr_in ss_addr;
            socklen_t addr_len = sizeof(ss_addr);
            if (getpeername(storage_servers[ss_idx].socket_fd, (struct sockaddr*)&ss_addr, &addr_len) == 0) {
                strncpy(response.ss_ip, inet_ntoa(ss_addr.sin_addr), INET_ADDRSTRLEN - 1);
            } else {
                // Fallback to localhost
                strncpy(response.ss_ip, "127.0.0.1", INET_ADDRSTRLEN - 1);
            }
            
            send(client_socket, &response, sizeof(Message), 0);
            
            snprintf(log_msg, sizeof(log_msg), 
                     "STREAM request approved: Client '%s' directed to SS '%s' at %s:%d for file '%s'", 
                     cmd_msg.client_id, storage_servers[ss_idx].ss_id, 
                     response.ss_ip, response.port, cmd_msg.filename);
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "SUCCESS", log_msg);
            
            pthread_mutex_unlock(&ss_mutex);
            pthread_mutex_unlock(&files_mutex);
        } else if (cmd_msg.type == MSG_EXEC_FILE) {
            // Handle EXEC FILE request
            pthread_mutex_lock(&files_mutex);
            pthread_mutex_lock(&ss_mutex);
            
            Message response;
            memset(&response, 0, sizeof(Message));
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), "EXEC request from client '%s' for file '%s'", 
                     cmd_msg.client_id, cmd_msg.filename);
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "REQUEST", log_msg);
            
            // Find file using efficient search
            pthread_mutex_unlock(&files_mutex);
            int file_idx = find_file_efficient(cmd_msg.filename);
            pthread_mutex_lock(&files_mutex);
            
            if (file_idx < 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: File '%s' not found", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                snprintf(log_msg, sizeof(log_msg), "EXEC failed: File '%s' not found", cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Check if user has read access (required for execute)
            if (!has_file_access(&files[file_idx], cmd_msg.client_id, ACCESS_READ)) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: You don't have read access to file '%s'", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                snprintf(log_msg, sizeof(log_msg), 
                         "EXEC denied: User '%s' lacks read access to file '%s'", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Find the storage server that has this file
            int ss_idx = find_ss_by_id(files[file_idx].ss_id);
            
            if (ss_idx < 0 || !storage_servers[ss_idx].active) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: Storage server for file '%s' is not available", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                snprintf(log_msg, sizeof(log_msg), 
                         "EXEC failed: Storage server for file '%s' is not available", 
                         cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Request file content from storage server
            Message ss_msg;
            memset(&ss_msg, 0, sizeof(Message));
            ss_msg.type = MSG_READ_FILE;
            strncpy(ss_msg.filename, cmd_msg.filename, MAX_FILENAME_LENGTH - 1);
            
            if (send(storage_servers[ss_idx].socket_fd, &ss_msg, sizeof(Message), 0) < 0) {
                storage_servers[ss_idx].active = 0;
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: Failed to communicate with storage server");
                send(client_socket, &response, sizeof(Message), 0);
                
                log_error("NM_SERVER", "Failed to send READ request to SS for EXEC");
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", "Failed to communicate with SS");
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Receive file content from storage server
            Message ss_response;
            int ss_bytes = recv(storage_servers[ss_idx].socket_fd, &ss_response, sizeof(Message), 0);
            
            if (ss_bytes <= 0 || ss_response.type != MSG_READ_FILE_RESPONSE) {
                if (ss_bytes <= 0) {
                    storage_servers[ss_idx].active = 0;
                }
                
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: Failed to retrieve file content from storage server");
                send(client_socket, &response, sizeof(Message), 0);
                
                log_error("NM_SERVER", "Failed to receive file content from SS for EXEC");
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", "Failed to retrieve file content");
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Update last accessed time
            files[file_idx].last_accessed = time(NULL);
            
            pthread_mutex_unlock(&ss_mutex);
            pthread_mutex_unlock(&files_mutex);
            
            // Execute the file content as shell commands on the name server
            snprintf(log_msg, sizeof(log_msg), 
                     "Executing file '%s' content for client '%s'", 
                     cmd_msg.filename, cmd_msg.client_id);
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
            
            // Use popen to execute commands and capture output
            FILE* pipe = popen(ss_response.message, "r");
            if (pipe == NULL) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: Failed to execute commands: %s", strerror(errno));
                send(client_socket, &response, sizeof(Message), 0);
                
                snprintf(log_msg, sizeof(log_msg), "EXEC failed: popen error - %s", strerror(errno));
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                continue;
            }
            
            // Read output from the executed commands
            char exec_output[BUFFER_SIZE];
            memset(exec_output, 0, sizeof(exec_output));
            size_t total_read = 0;
            char buffer[256];
            
            while (fgets(buffer, sizeof(buffer), pipe) != NULL && total_read < BUFFER_SIZE - 1) {
                size_t len = strlen(buffer);
                if (total_read + len < BUFFER_SIZE - 1) {
                    strcat(exec_output, buffer);
                    total_read += len;
                } else {
                    // Buffer full, truncate
                    strncat(exec_output, buffer, BUFFER_SIZE - total_read - 1);
                    break;
                }
            }
            
            int exit_status = pclose(pipe);
            
            // Send execution output to client
            memset(&response, 0, sizeof(Message));  // Re-initialize response
            response.type = MSG_EXEC_FILE_RESPONSE;
            response.status = (exit_status == 0) ? 1 : 0;
            
            if (total_read == 0) {
                strcpy(response.message, "(No output)");
            } else {
                strncpy(response.message, exec_output, BUFFER_SIZE - 1);
                response.message[BUFFER_SIZE - 1] = '\0';
            }
            
            send(client_socket, &response, sizeof(Message), 0);
            
            snprintf(log_msg, sizeof(log_msg), 
                     "EXEC completed for file '%s' (exit status: %d, output size: %zu bytes)", 
                     cmd_msg.filename, exit_status, total_read);
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "SUCCESS", log_msg);
        } else if (cmd_msg.type == MSG_ADDACCESS) {
            // Handle ADDACCESS request
            printf("Received ADDACCESS request from client '%s' for file '%s' to add user '%s' with rights %d\n",
                   cmd_msg.client_id, cmd_msg.filename, cmd_msg.target_username, cmd_msg.access_rights);
            pthread_mutex_lock(&files_mutex);

            Message response;
            memset(&response, 0, sizeof(Message));

            // Find the file
            pthread_mutex_unlock(&files_mutex);
            int file_idx = find_file_efficient(cmd_msg.filename);
            pthread_mutex_lock(&files_mutex);

            if (file_idx < 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: File '%s' not found", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), "ADDACCESS failed: File '%s' not found", cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            FileMetadata* file = &files[file_idx];
            
            // Check if requester is the owner
            if (strcmp(file->owner, cmd_msg.client_id) != 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: Only the file owner (%s) can modify access permissions", file->owner);
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "ADDACCESS denied: User '%s' is not owner of '%s' (owner: %s)", 
                         cmd_msg.client_id, cmd_msg.filename, file->owner);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&files_mutex);
                continue;
            }

            // Check if trying to add access to self (owner)
            if (strcmp(cmd_msg.target_username, file->owner) == 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: Owner already has full access to the file");
                send(client_socket, &response, sizeof(Message), 0);
                
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Check if user already has access - update if exists
            int found = 0;
            for (int i = 0; i < file->access_count; i++) {
                if (strcmp(file->access_list[i].username, cmd_msg.target_username) == 0) {
                    // Update existing access
                    file->access_list[i].rights = cmd_msg.access_rights;
                    found = 1;
                    break;
                }
            }
            
            // Add new access entry if not found
            if (!found) {
                if (file->access_count >= MAX_ACCESS_USERS) {
                    response.type = MSG_ERROR;
                    snprintf(response.message, sizeof(response.message), 
                             "Error: Maximum access list size reached for file '%s'", cmd_msg.filename);
                    send(client_socket, &response, sizeof(Message), 0);
                    
                    pthread_mutex_unlock(&files_mutex);
                    continue;
                }
                
                strncpy(file->access_list[file->access_count].username, 
                        cmd_msg.target_username, MAX_USERNAME_LENGTH - 1);
                file->access_list[file->access_count].rights = cmd_msg.access_rights;
                file->access_count++;
            }
            
            // Send success response
            response.type = MSG_ADDACCESS_ACK;
            const char* rights_str = (cmd_msg.access_rights == ACCESS_READ) ? "read" : "read/write";
            snprintf(response.message, sizeof(response.message), 
                     "Access granted successfully! User '%s' now has %s access to '%s'", 
                     cmd_msg.target_username, rights_str, cmd_msg.filename);
            send(client_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), 
                     "ADDACCESS: User '%s' granted %s access to file '%s' by owner '%s'", 
                     cmd_msg.target_username, rights_str, cmd_msg.filename, cmd_msg.client_id);
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "SUCCESS", log_msg);
            
            pthread_mutex_unlock(&files_mutex);
        } else if (cmd_msg.type == MSG_REMACCESS) {
            // Handle REMACCESS request
            pthread_mutex_lock(&files_mutex);
            
            Message response;
            memset(&response, 0, sizeof(Message));
            
            // Find the file
            pthread_mutex_unlock(&files_mutex);
            int file_idx = find_file_efficient(cmd_msg.filename);
            pthread_mutex_lock(&files_mutex);
            
            if (file_idx < 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: File '%s' not found", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), "REMACCESS failed: File '%s' not found", cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            FileMetadata* file = &files[file_idx];
            
            // Check if requester is the owner
            if (strcmp(file->owner, cmd_msg.client_id) != 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: Only the file owner (%s) can modify access permissions", file->owner);
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "REMACCESS denied: User '%s' is not owner of '%s' (owner: %s)", 
                         cmd_msg.client_id, cmd_msg.filename, file->owner);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Check if trying to remove access from self (owner)
            if (strcmp(cmd_msg.target_username, file->owner) == 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: Cannot remove access from the file owner");
                send(client_socket, &response, sizeof(Message), 0);
                
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Find and remove the user from access list
            int found = 0;
            for (int i = 0; i < file->access_count; i++) {
                if (strcmp(file->access_list[i].username, cmd_msg.target_username) == 0) {
                    // Remove by shifting remaining entries
                    for (int j = i; j < file->access_count - 1; j++) {
                        file->access_list[j] = file->access_list[j + 1];
                    }
                    file->access_count--;
                    found = 1;
                    break;
                }
            }
            
            if (!found) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: User '%s' does not have access to file '%s'", 
                         cmd_msg.target_username, cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Send success response
            response.type = MSG_REMACCESS_ACK;
            snprintf(response.message, sizeof(response.message), 
                     "Access removed successfully! User '%s' no longer has access to '%s'", 
                     cmd_msg.target_username, cmd_msg.filename);
            send(client_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), 
                     "REMACCESS: Access removed for user '%s' from file '%s' by owner '%s'", 
                     cmd_msg.target_username, cmd_msg.filename, cmd_msg.client_id);
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "SUCCESS", log_msg);
            
            pthread_mutex_unlock(&files_mutex);
        } else if (cmd_msg.type == MSG_REQUESTACCESS) {
            // Handle REQUESTACCESS - user requests access to a file
            pthread_mutex_lock(&requests_mutex);
            
            Message response;
            memset(&response, 0, sizeof(Message));
            
            // Find the file (handles its own locking)
            int file_idx = find_file_efficient(cmd_msg.filename);
            
            pthread_mutex_lock(&files_mutex);
            
            if (file_idx < 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: File '%s' not found", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                pthread_mutex_unlock(&requests_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            FileMetadata* file = &files[file_idx];
            
            // Check if requester is the owner
            if (strcmp(file->owner, cmd_msg.client_id) == 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: You already own this file");
                send(client_socket, &response, sizeof(Message), 0);
                
                pthread_mutex_unlock(&requests_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Check if user already has access
            if (has_file_access(file, cmd_msg.client_id, cmd_msg.access_rights)) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: You already have the requested access to '%s'", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                pthread_mutex_unlock(&requests_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Check if there's already a pending request from this user for this file
            for (int i = 0; i < access_request_count; i++) {
                if (strcmp(access_requests[i].requester, cmd_msg.client_id) == 0 &&
                    strcmp(access_requests[i].filename, cmd_msg.filename) == 0) {
                    response.type = MSG_ERROR;
                    snprintf(response.message, sizeof(response.message), 
                             "Error: You already have a pending request for '%s'", cmd_msg.filename);
                    send(client_socket, &response, sizeof(Message), 0);
                    
                    pthread_mutex_unlock(&requests_mutex);
                    pthread_mutex_unlock(&files_mutex);
                    continue;
                }
            }
            
            // Check if request limit reached
            if (access_request_count >= MAX_ACCESS_REQUESTS) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: Maximum number of access requests reached");
                send(client_socket, &response, sizeof(Message), 0);
                
                pthread_mutex_unlock(&requests_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Create new access request
            AccessRequest* new_req = &access_requests[access_request_count];
            new_req->request_id = next_request_id++;
            strncpy(new_req->requester, cmd_msg.client_id, MAX_USERNAME_LENGTH - 1);
            strncpy(new_req->filename, cmd_msg.filename, MAX_FILENAME_LENGTH - 1);
            strncpy(new_req->owner, file->owner, MAX_USERNAME_LENGTH - 1);
            new_req->requested_rights = cmd_msg.access_rights;
            new_req->request_time = time(NULL);
            access_request_count++;
            
            // Send success response
            response.type = MSG_REQUESTACCESS_ACK;
            const char* rights_str = (cmd_msg.access_rights == ACCESS_READ) ? "read" : "read/write";
            snprintf(response.message, sizeof(response.message), 
                     "Access request submitted! Request ID: %d. The owner (%s) will review your %s access request for '%s'.", 
                     new_req->request_id, file->owner, rights_str, cmd_msg.filename);
            send(client_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), 
                     "REQUESTACCESS: User '%s' requested %s access to file '%s' (owner: %s, request_id: %d)", 
                     cmd_msg.client_id, rights_str, cmd_msg.filename, file->owner, new_req->request_id);
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "SUCCESS", log_msg);
            
            pthread_mutex_unlock(&requests_mutex);
            pthread_mutex_unlock(&files_mutex);
        } else if (cmd_msg.type == MSG_VIEWREQUESTS) {
            // Handle VIEWREQUESTS - show all pending requests for files owned by this user
            pthread_mutex_lock(&requests_mutex);
            
            Message response;
            memset(&response, 0, sizeof(Message));
            response.type = MSG_VIEWREQUESTS_RESPONSE;
            response.request_count = 0;
            
            // Filter requests for files owned by this user
            for (int i = 0; i < access_request_count && response.request_count < 20; i++) {
                if (strcmp(access_requests[i].owner, cmd_msg.client_id) == 0) {
                    response.requests[response.request_count] = access_requests[i];
                    response.request_count++;
                }
            }
            
            send(client_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), 
                     "VIEWREQUESTS: User '%s' viewed %d pending access requests", 
                     cmd_msg.client_id, response.request_count);
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "SUCCESS", log_msg);
            
            pthread_mutex_unlock(&requests_mutex);
        } else if (cmd_msg.type == MSG_APPROVEREQUEST) {
            // Handle APPROVEREQUEST - owner approves an access request
            pthread_mutex_lock(&requests_mutex);
            
            Message response;
            memset(&response, 0, sizeof(Message));
            
            // Find the request
            int req_idx = -1;
            for (int i = 0; i < access_request_count; i++) {
                if (access_requests[i].request_id == cmd_msg.request_id) {
                    req_idx = i;
                    break;
                }
            }
            
            if (req_idx < 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: Request ID %d not found", cmd_msg.request_id);
                send(client_socket, &response, sizeof(Message), 0);
                
                pthread_mutex_unlock(&requests_mutex);
                continue;
            }
            
            AccessRequest* req = &access_requests[req_idx];
            
            // Verify that the current user is the owner
            if (strcmp(req->owner, cmd_msg.client_id) != 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: You are not the owner of file '%s'", req->filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                pthread_mutex_unlock(&requests_mutex);
                continue;
            }
            
            // Find the file (handles its own locking)
            int file_idx = find_file_efficient(req->filename);
            
            pthread_mutex_lock(&files_mutex);
            
            if (file_idx < 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: File '%s' no longer exists", req->filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                // Remove the request
                for (int j = req_idx; j < access_request_count - 1; j++) {
                    access_requests[j] = access_requests[j + 1];
                }
                access_request_count--;
                
                pthread_mutex_unlock(&files_mutex);
                pthread_mutex_unlock(&requests_mutex);
                continue;
            }
            
            FileMetadata* file = &files[file_idx];
            
            // Add access (similar to ADDACCESS logic)
            int found = 0;
            for (int i = 0; i < file->access_count; i++) {
                if (strcmp(file->access_list[i].username, req->requester) == 0) {
                    // Update existing access
                    file->access_list[i].rights = req->requested_rights;
                    found = 1;
                    break;
                }
            }
            
            if (!found) {
                if (file->access_count >= MAX_ACCESS_USERS) {
                    response.type = MSG_ERROR;
                    snprintf(response.message, sizeof(response.message), 
                             "Error: Maximum access list size reached for file '%s'", req->filename);
                    send(client_socket, &response, sizeof(Message), 0);
                    
                    pthread_mutex_unlock(&requests_mutex);
                    pthread_mutex_unlock(&files_mutex);
                    continue;
                }
                
                strncpy(file->access_list[file->access_count].username, 
                        req->requester, MAX_USERNAME_LENGTH - 1);
                file->access_list[file->access_count].rights = req->requested_rights;
                file->access_count++;
            }
            
            // Send success response
            response.type = MSG_APPROVEREQUEST_ACK;
            const char* rights_str = (req->requested_rights == ACCESS_READ) ? "read" : "read/write";
            snprintf(response.message, sizeof(response.message), 
                     "Request approved! User '%s' now has %s access to '%s'", 
                     req->requester, rights_str, req->filename);
            send(client_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), 
                     "APPROVEREQUEST: Owner '%s' approved %s access for user '%s' to file '%s' (request_id: %d)", 
                     cmd_msg.client_id, rights_str, req->requester, req->filename, req->request_id);
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "SUCCESS", log_msg);
            
            // Remove the request from the list
            for (int j = req_idx; j < access_request_count - 1; j++) {
                access_requests[j] = access_requests[j + 1];
            }
            access_request_count--;
            
            pthread_mutex_unlock(&requests_mutex);
            pthread_mutex_unlock(&files_mutex);
        } else if (cmd_msg.type == MSG_REJECTREQUEST) {
            // Handle REJECTREQUEST - owner rejects an access request
            pthread_mutex_lock(&requests_mutex);
            
            Message response;
            memset(&response, 0, sizeof(Message));
            
            // Find the request
            int req_idx = -1;
            for (int i = 0; i < access_request_count; i++) {
                if (access_requests[i].request_id == cmd_msg.request_id) {
                    req_idx = i;
                    break;
                }
            }
            
            if (req_idx < 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: Request ID %d not found", cmd_msg.request_id);
                send(client_socket, &response, sizeof(Message), 0);
                
                pthread_mutex_unlock(&requests_mutex);
                continue;
            }
            
            AccessRequest* req = &access_requests[req_idx];
            
            // Verify that the current user is the owner
            if (strcmp(req->owner, cmd_msg.client_id) != 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Error: You are not the owner of file '%s'", req->filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                pthread_mutex_unlock(&requests_mutex);
                continue;
            }
            
            // Send success response
            response.type = MSG_REJECTREQUEST_ACK;
            snprintf(response.message, sizeof(response.message), 
                     "Request rejected! User '%s' will not be granted access to '%s'", 
                     req->requester, req->filename);
            send(client_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), 
                     "REJECTREQUEST: Owner '%s' rejected access request from user '%s' for file '%s' (request_id: %d)", 
                     cmd_msg.client_id, req->requester, req->filename, req->request_id);
            log_message("NM_SERVER", log_msg);
            log_to_file(nm_log_file, "NM_SERVER", "SUCCESS", log_msg);
            
            // Remove the request from the list
            for (int j = req_idx; j < access_request_count - 1; j++) {
                access_requests[j] = access_requests[j + 1];
            }
            access_request_count--;
            
            pthread_mutex_unlock(&requests_mutex);
            
        } else if (cmd_msg.type == MSG_UNDO_FILE) {
            // Handle UNDO request - revert last change to a file
            Message response;
            memset(&response, 0, sizeof(Message));
            strncpy(response.client_id, cmd_msg.client_id, MAX_USERNAME_LENGTH - 1);
            strncpy(response.filename, cmd_msg.filename, MAX_FILENAME_LENGTH - 1);
            
            // Find the file
            int file_idx = find_file_efficient(cmd_msg.filename);
            
            if (file_idx == -1) {
                response.type = MSG_ERROR;
                response.status = 0;
                snprintf(response.message, sizeof(response.message), 
                        "Error: File '%s' not found", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "UNDO request from '%s' for file '%s' - file not found", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                continue;
            }
            
            pthread_mutex_lock(&files_mutex);
            pthread_mutex_lock(&ss_mutex);
            
            // Check write access (user must have write permission to undo)
            if (!has_file_access(&files[file_idx], cmd_msg.client_id, ACCESS_WRITE)) {
                response.type = MSG_ERROR;
                response.status = 0;
                snprintf(response.message, sizeof(response.message), 
                        "Error: You don't have write permission for file '%s'", cmd_msg.filename);
                send(client_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "UNDO request from '%s' for file '%s' - permission denied", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "DENIED", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Find storage server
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
                         "UNDO request from '%s' for file '%s' - storage server unavailable", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Forward undo request to storage server
            Message ss_msg;
            memset(&ss_msg, 0, sizeof(Message));
            ss_msg.type = MSG_UNDO_FILE;
            strncpy(ss_msg.filename, cmd_msg.filename, MAX_FILENAME_LENGTH - 1);
            strncpy(ss_msg.client_id, cmd_msg.client_id, MAX_USERNAME_LENGTH - 1);
            
            if (send(storage_servers[ss_idx].socket_fd, &ss_msg, sizeof(Message), 0) < 0) {
                response.type = MSG_ERROR;
                response.status = 0;
                snprintf(response.message, sizeof(response.message), 
                        "Error: Failed to communicate with storage server");
                send(client_socket, &response, sizeof(Message), 0);
                
                storage_servers[ss_idx].active = 0;
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "UNDO request from '%s' for file '%s' - SS communication failed", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Wait for undo response from SS
            Message ss_response;
            int ss_bytes = recv(storage_servers[ss_idx].socket_fd, &ss_response, sizeof(Message), 0);
            
            if (ss_bytes <= 0) {
                response.type = MSG_ERROR;
                response.status = 0;
                snprintf(response.message, sizeof(response.message), 
                        "Error: Storage server failed to respond");
                send(client_socket, &response, sizeof(Message), 0);
                
                storage_servers[ss_idx].active = 0;
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "UNDO request from '%s' for file '%s' - SS no response", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                
                pthread_mutex_unlock(&ss_mutex);
                pthread_mutex_unlock(&files_mutex);
                continue;
            }
            
            // Forward response to client
            send(client_socket, &ss_response, sizeof(Message), 0);
            
            char log_msg[512];
            if (ss_response.type == MSG_UNDO_FILE_ACK) {
                // After successful undo, expect file statistics update from SS
                Message stats_msg;
                int stats_bytes = recv(storage_servers[ss_idx].socket_fd, &stats_msg, sizeof(Message), 0);
                
                if (stats_bytes > 0 && stats_msg.type == MSG_UPDATE_FILE_STATS) {
                    // Update file statistics
                    files[file_idx].word_count = stats_msg.file_info.word_count;
                    files[file_idx].char_count = stats_msg.file_info.char_count;
                    files[file_idx].file_size = stats_msg.file_info.file_size;
                    files[file_idx].last_accessed = stats_msg.file_info.last_accessed;
                    
                    char stats_log[512];
                    snprintf(stats_log, sizeof(stats_log),
                             "Updated stats after UNDO for '%s': words=%d, chars=%d",
                             stats_msg.filename, stats_msg.file_info.word_count,
                             stats_msg.file_info.char_count);
                    log_to_file(nm_log_file, "NM_SERVER", "INFO", stats_log);
                }
                
                snprintf(log_msg, sizeof(log_msg), 
                         "UNDO request from '%s' for file '%s' - SUCCESS", 
                         cmd_msg.client_id, cmd_msg.filename);
                log_message("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "SUCCESS", log_msg);
            } else {
                snprintf(log_msg, sizeof(log_msg), 
                         "UNDO request from '%s' for file '%s' - FAILED: %s", 
                         cmd_msg.client_id, cmd_msg.filename, ss_response.message);
                log_error("NM_SERVER", log_msg);
                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
            }
            
            pthread_mutex_unlock(&ss_mutex);
            pthread_mutex_unlock(&files_mutex);
        }
    }
    
    return NULL;
}

// Helper function to copy a file from one storage server to another using cp command
int copy_file_between_servers(const char* filename, int source_ss_idx, int dest_ss_idx) {
    char log_msg[512];
    char copy_command[BUFFER_SIZE];
    
    // Build the cp command
    // Source path: storage_servers[source_ss_idx].storage_path/filename
    // Dest path: storage_servers[dest_ss_idx].storage_path/filename
    snprintf(copy_command, sizeof(copy_command),
             "cp '%s/%s' '%s/%s' 2>&1",
             storage_servers[source_ss_idx].storage_path, filename,
             storage_servers[dest_ss_idx].storage_path, filename);
    
    snprintf(log_msg, sizeof(log_msg),
             "Copying file '%s' from SS '%s' (%s) to SS '%s' (%s)",
             filename, 
             storage_servers[source_ss_idx].ss_id, storage_servers[source_ss_idx].storage_path,
             storage_servers[dest_ss_idx].ss_id, storage_servers[dest_ss_idx].storage_path);
    log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
    
    // Execute the copy command
    FILE* pipe = popen(copy_command, "r");
    if (!pipe) {
        snprintf(log_msg, sizeof(log_msg),
                 "Failed to execute copy command for file '%s'", filename);
        log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
        return -1;
    }
    
    // Read any error output
    char error_output[256] = {0};
    if (fgets(error_output, sizeof(error_output), pipe) != NULL) {
        // There was output, likely an error
        snprintf(log_msg, sizeof(log_msg),
                 "Copy command error for file '%s': %s", filename, error_output);
        log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
        pclose(pipe);
        return -1;
    }
    
    int exit_status = pclose(pipe);
    if (exit_status != 0) {
        snprintf(log_msg, sizeof(log_msg),
                 "Copy command failed for file '%s' with exit status %d", filename, exit_status);
        log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
        return -1;
    }
    
    snprintf(log_msg, sizeof(log_msg),
             "Successfully copied file '%s' from SS '%s' to SS '%s'",
             filename, storage_servers[source_ss_idx].ss_id,
             storage_servers[dest_ss_idx].ss_id);
    log_to_file(nm_log_file, "NM_SERVER", "SUCCESS", log_msg);
    
    return 0;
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
        storage_servers[ss_count].client_port = msg.port;  // Store client connection port
        ss_count++;
        
        char log_msg[512];
        snprintf(log_msg, sizeof(log_msg), 
                 "Storage Server '%s' registered successfully with path '%s' and client port %d (Total: %d)", 
                 msg.ss_id, msg.storage_path, msg.port, ss_count);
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
        storage_servers[existing_idx].client_port = msg.port;  // Update client connection port
        
        char log_msg[512];
        snprintf(log_msg, sizeof(log_msg), "Storage Server '%s' reconnected successfully with client port %d", 
                 msg.ss_id, msg.port);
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
        
        // Check if this server had backed up files that need to be restored
        if (storage_servers[existing_idx].has_backup) {
            pthread_mutex_lock(&files_mutex);
            
            snprintf(log_msg, sizeof(log_msg),
                     "Storage Server '%s' has backed up files - initiating restoration",
                     msg.ss_id);
            log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
            
            // Get backup server index
            int backup_ss_idx = find_ss_by_id(storage_servers[existing_idx].backup_ss_id);
            
            if (backup_ss_idx >= 0 && storage_servers[backup_ss_idx].active) {
                // Get all files that were backed up from this server
                BackupFileEntry backup_list[MAX_FILES_TOTAL];
                int backup_count = get_backup_files_for_ss(msg.ss_id, backup_list, MAX_FILES_TOTAL);
                
                snprintf(log_msg, sizeof(log_msg),
                         "Found %d files to restore from backup server '%s'",
                         backup_count, storage_servers[backup_ss_idx].ss_id);
                log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
                
                int restored_count = 0;
                int failed_count = 0;
                
                // Copy each file back to the original server
                for (int i = 0; i < backup_count; i++) {
                    snprintf(log_msg, sizeof(log_msg),
                             "Restoring file '%s' from backup server '%s' to original server '%s'",
                             backup_list[i].filename, backup_list[i].backup_ss_id, msg.ss_id);
                    log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
                    
                    if (copy_file_between_servers(backup_list[i].filename, 
                                                 backup_ss_idx, existing_idx) == 0) {
                        // Update file metadata to point back to original server
                        int file_idx = find_file_efficient(backup_list[i].filename);
                        if (file_idx >= 0) {
                            strncpy(files[file_idx].ss_id, msg.ss_id, MAX_ID_LENGTH - 1);
                        }
                        restored_count++;
                    } else {
                        snprintf(log_msg, sizeof(log_msg),
                                 "Failed to restore file '%s'",
                                 backup_list[i].filename);
                        log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                        failed_count++;
                    }
                }
                
                snprintf(log_msg, sizeof(log_msg),
                         "Restoration complete: %d files restored, %d failed",
                         restored_count, failed_count);
                log_to_file(nm_log_file, "NM_SERVER", "SUCCESS", log_msg);
                
                // Clear backup tracking for this server
                remove_backup_files_for_ss(msg.ss_id);
                storage_servers[existing_idx].has_backup = 0;
                storage_servers[existing_idx].backup_ss_id[0] = '\0';
            } else {
                snprintf(log_msg, sizeof(log_msg),
                         "WARNING: Backup server '%s' not available for restoration",
                         storage_servers[existing_idx].backup_ss_id);
                log_to_file(nm_log_file, "NM_SERVER", "WARNING", log_msg);
            }
            
            pthread_mutex_unlock(&files_mutex);
        }
        
        pthread_mutex_unlock(&ss_mutex);
    }
    
    // Keep connection alive and monitor for disconnection
    // Also handle incoming messages from storage server (like file stats updates)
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
    
    // Monitor connection and handle messages
    while (1) {
        Message ss_msg;
        
        // Non-blocking check for messages
        int result = recv(ss_socket, &ss_msg, sizeof(Message), MSG_DONTWAIT);
        
        if (result == sizeof(Message)) {
            // Received a message from storage server
            if (ss_msg.type == MSG_UPDATE_FILE_STATS) {
                // Update file statistics in name server
                pthread_mutex_lock(&files_mutex);
                
                int file_idx = find_file_efficient(ss_msg.filename);
                if (file_idx >= 0) {
                    files[file_idx].word_count = ss_msg.file_info.word_count;
                    files[file_idx].char_count = ss_msg.file_info.char_count;
                    files[file_idx].file_size = ss_msg.file_info.file_size;
                    files[file_idx].last_accessed = ss_msg.file_info.last_accessed;
                    
                    char log_msg[512];
                    snprintf(log_msg, sizeof(log_msg),
                             "Updated stats for '%s': words=%d, chars=%d, size=%ld",
                             ss_msg.filename, ss_msg.file_info.word_count,
                             ss_msg.file_info.char_count, ss_msg.file_info.file_size);
                    log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
                }
                
                pthread_mutex_unlock(&files_mutex);
            } else if (ss_msg.type == MSG_SS_EXIT) {
                // Handle graceful shutdown - backup files to another server
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg),
                         "Storage Server '%s' requesting graceful shutdown",
                         ss_id_copy);
                log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
                
                pthread_mutex_lock(&ss_mutex);
                pthread_mutex_lock(&files_mutex);
                
                // Find a backup server
                int backup_ss_idx = find_backup_server(ss_id_copy);
                
                if (backup_ss_idx >= 0) {
                    snprintf(log_msg, sizeof(log_msg),
                             "Found backup server '%s' for files from '%s'",
                             storage_servers[backup_ss_idx].ss_id, ss_id_copy);
                    log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
                    
                    // Find all files on the exiting server and backup them
                    int backed_up_count = 0;
                    int failed_count = 0;
                    
                    for (int i = 0; i < file_count; i++) {
                        if (strcmp(files[i].ss_id, ss_id_copy) == 0) {
                            // This file is on the exiting server - backup it
                            snprintf(log_msg, sizeof(log_msg),
                                     "Backing up file '%s' to server '%s'",
                                     files[i].filename, storage_servers[backup_ss_idx].ss_id);
                            log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
                            
                            // Copy file
                            if (copy_file_between_servers(files[i].filename, ss_idx, backup_ss_idx) == 0) {
                                // Update file metadata to point to backup server
                                strncpy(files[i].ss_id, storage_servers[backup_ss_idx].ss_id, MAX_ID_LENGTH - 1);
                                
                                // Add to backup tracking
                                add_backup_file_entry(files[i].filename, ss_id_copy, 
                                                     storage_servers[backup_ss_idx].ss_id);
                                
                                backed_up_count++;
                            } else {
                                snprintf(log_msg, sizeof(log_msg),
                                         "Failed to backup file '%s'",
                                         files[i].filename);
                                log_to_file(nm_log_file, "NM_SERVER", "ERROR", log_msg);
                                failed_count++;
                            }
                        }
                    }
                    
                    // Mark the exiting server with backup info
                    if (ss_idx >= 0) {
                        storage_servers[ss_idx].has_backup = 1;
                        strncpy(storage_servers[ss_idx].backup_ss_id, 
                               storage_servers[backup_ss_idx].ss_id, MAX_ID_LENGTH - 1);
                    }
                    
                    snprintf(log_msg, sizeof(log_msg),
                             "Backup complete: %d files backed up, %d failed",
                             backed_up_count, failed_count);
                    log_to_file(nm_log_file, "NM_SERVER", "INFO", log_msg);
                    
                    // Send acknowledgment
                    Message ack_msg;
                    memset(&ack_msg, 0, sizeof(Message));
                    ack_msg.type = MSG_SS_EXIT_ACK;
                    snprintf(ack_msg.message, sizeof(ack_msg.message),
                            "Files backed up successfully (%d files). Safe to disconnect.",
                            backed_up_count);
                    send(ss_socket, &ack_msg, sizeof(Message), 0);
                } else {
                    // No backup server available
                    snprintf(log_msg, sizeof(log_msg),
                             "WARNING: No backup server available for '%s'",
                             ss_id_copy);
                    log_to_file(nm_log_file, "NM_SERVER", "WARNING", log_msg);
                    
                    Message ack_msg;
                    memset(&ack_msg, 0, sizeof(Message));
                    ack_msg.type = MSG_SS_EXIT_ACK;
                    snprintf(ack_msg.message, sizeof(ack_msg.message),
                            "Warning: No backup server available. Files will be unavailable until reconnection.");
                    send(ss_socket, &ack_msg, sizeof(Message), 0);
                }
                
                // Mark server as inactive
                if (ss_idx >= 0) {
                    storage_servers[ss_idx].active = 0;
                }
                
                pthread_mutex_unlock(&files_mutex);
                pthread_mutex_unlock(&ss_mutex);
                
                // Exit the monitoring loop
                break;
            }
        } else if (result == 0 || (result < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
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

