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

