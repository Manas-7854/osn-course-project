#include "../common/common.h"
#include "ss_locks.h"
#include "ss_file_parser.h"
#include <sys/stat.h>
#include <sys/types.h>

int nm_socket = -1;
int client_listen_socket = -1;
int client_port = 0;
char ss_id[MAX_ID_LENGTH];
char storage_path[MAX_PATH_LENGTH];
int is_reconnect = 0;
FILE* ss_log_file = NULL;

int connect_to_name_server() {
    struct sockaddr_in nm_addr;
    
    // Create socket
    nm_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (nm_socket < 0) {
        log_error("STORAGE_SERVER", "Failed to create socket");
        log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to create socket");
        return -1;
    }
    
    // Setup name server address
    memset(&nm_addr, 0, sizeof(nm_addr));
    nm_addr.sin_family = AF_INET;
    nm_addr.sin_port = htons(NM_PORT);
    nm_addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    
    // Connect to name server
    if (connect(nm_socket, (struct sockaddr*)&nm_addr, sizeof(nm_addr)) < 0) {
        log_error("STORAGE_SERVER", "Failed to connect to Name Server");
        log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to connect to Name Server");
        close(nm_socket);
        return -1;
    }
    
    log_message("STORAGE_SERVER", "Connected to Name Server");
    log_to_file(ss_log_file, "STORAGE_SERVER", "INFO", "Connected to Name Server");
    
    // Send registration or reconnection message
    Message reg_msg;
    memset(&reg_msg, 0, sizeof(Message));
    reg_msg.type = is_reconnect ? MSG_SS_RECONNECT : MSG_SS_REGISTER;
    strncpy(reg_msg.ss_id, ss_id, MAX_ID_LENGTH - 1);
    strncpy(reg_msg.storage_path, storage_path, MAX_PATH_LENGTH - 1);
    reg_msg.port = client_port;  // Send client connection port
    
    char log_msg[512];
    snprintf(log_msg, sizeof(log_msg), "Sending %s request to Name Server (client_port: %d)", 
             is_reconnect ? "reconnection" : "registration", client_port);
    log_to_file(ss_log_file, "STORAGE_SERVER", "REQUEST", log_msg);
    
    if (send(nm_socket, &reg_msg, sizeof(Message), 0) < 0) {
        log_error("STORAGE_SERVER", "Failed to send registration message");
        log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to send registration message");
        close(nm_socket);
        return -1;
    }
    
    // Wait for acknowledgment
    Message ack_msg;
    int bytes_received = recv(nm_socket, &ack_msg, sizeof(Message), 0);
    
    if (bytes_received <= 0) {
        log_error("STORAGE_SERVER", "Failed to receive acknowledgment from Name Server");
        log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to receive acknowledgment");
        close(nm_socket);
        return -1;
    }
    
    if (ack_msg.type == MSG_SS_REGISTER_ACK || ack_msg.type == MSG_SS_RECONNECT_ACK) {
        // For reconnection, retrieve the storage path from the response
        if (ack_msg.type == MSG_SS_RECONNECT_ACK && strlen(ack_msg.storage_path) > 0) {
            strncpy(storage_path, ack_msg.storage_path, MAX_PATH_LENGTH - 1);
            char path_log[512];
            snprintf(path_log, sizeof(path_log), "Retrieved storage path from NM: %s", storage_path);
            log_message("STORAGE_SERVER", path_log);
            log_to_file(ss_log_file, "STORAGE_SERVER", "INFO", path_log);
        }
        
        log_message("STORAGE_SERVER", ack_msg.message);
        log_to_file(ss_log_file, "STORAGE_SERVER", "ACK", ack_msg.message);
        return 0;
    } else if (ack_msg.type == MSG_ERROR) {
        log_error("STORAGE_SERVER", ack_msg.message);
        log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", ack_msg.message);
        close(nm_socket);
        return -1;
    }
    
    return -1;
}

void* handle_nm_messages(void* arg) {
    (void)arg;  // Suppress unused parameter warning
    while (1) {
        Message msg;
        int bytes = recv(nm_socket, &msg, sizeof(Message), 0);
        
        if (bytes <= 0) {
            log_error("STORAGE_SERVER", "Connection to Name Server lost");
            log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Connection to Name Server lost");
            break;
        }
        
        if (msg.type == MSG_CREATE_FILE) {
            // Handle file creation request
            Message response;
            memset(&response, 0, sizeof(Message));
            
            // Construct full file path
            char filepath[MAX_PATH_LENGTH + MAX_FILENAME_LENGTH + 2];
            snprintf(filepath, sizeof(filepath), "%s/%s", storage_path, msg.filename);
            
            // Create the file
            FILE* file = fopen(filepath, "w");
            if (file == NULL) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Failed to create file: %s", strerror(errno));
                send(nm_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), "Failed to create file '%s': %s", 
                         msg.filename, strerror(errno));
                log_error("STORAGE_SERVER", log_msg);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", log_msg);
                continue;
            }
            
            fclose(file);
            
            // Send success acknowledgment
            response.type = MSG_CREATE_FILE_ACK;
            snprintf(response.message, sizeof(response.message), 
                     "File '%s' created successfully", msg.filename);
            send(nm_socket, &response, sizeof(Message), 0);
            
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), 
                     "File '%s' created successfully for owner '%s'", 
                     msg.filename, msg.owner);
            log_message("STORAGE_SERVER", log_msg);
            log_to_file(ss_log_file, "STORAGE_SERVER", "SUCCESS", log_msg);
        } else if (msg.type == MSG_DELETE_FILE) {
            // Handle file deletion request
            Message response;
            memset(&response, 0, sizeof(Message));
            
            // Construct full file path
            char filepath[MAX_PATH_LENGTH + MAX_FILENAME_LENGTH + 2];
            snprintf(filepath, sizeof(filepath), "%s/%s", storage_path, msg.filename);
            
            // Delete the file
            if (unlink(filepath) == 0) {
                // Send success acknowledgment
                response.type = MSG_DELETE_FILE_ACK;
                snprintf(response.message, sizeof(response.message), 
                         "File '%s' deleted successfully", msg.filename);
                send(nm_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "File '%s' deleted successfully", msg.filename);
                log_message("STORAGE_SERVER", log_msg);
                log_to_file(ss_log_file, "STORAGE_SERVER", "SUCCESS", log_msg);
            } else {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Failed to delete file: %s", strerror(errno));
                send(nm_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), "Failed to delete file '%s': %s", 
                         msg.filename, strerror(errno));
                log_error("STORAGE_SERVER", log_msg);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", log_msg);
            }
        } else if (msg.type == MSG_READ_FILE) {
            // Handle file read request
            Message response;
            memset(&response, 0, sizeof(Message));
            
            // Construct full file path
            char filepath[MAX_PATH_LENGTH + MAX_FILENAME_LENGTH + 2];
            snprintf(filepath, sizeof(filepath), "%s/%s", storage_path, msg.filename);
            
            // Open and read the file
            FILE* file = fopen(filepath, "r");
            if (file == NULL) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message), 
                         "Failed to open file: %s", strerror(errno));
                send(nm_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), "Failed to read file '%s': %s", 
                         msg.filename, strerror(errno));
                log_error("STORAGE_SERVER", log_msg);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", log_msg);
            } else {
                // Read file content
                size_t bytes_read = fread(response.message, 1, BUFFER_SIZE - 1, file);
                response.message[bytes_read] = '\0';  // Null-terminate
                fclose(file);
                
                // Send response with file content
                response.type = MSG_READ_FILE_RESPONSE;
                response.status = 1;
                strncpy(response.filename, msg.filename, MAX_FILENAME_LENGTH - 1);
                send(nm_socket, &response, sizeof(Message), 0);
                
                char log_msg[512];
                snprintf(log_msg, sizeof(log_msg), 
                         "File '%s' read successfully (%zu bytes)", 
                         msg.filename, bytes_read);
                log_message("STORAGE_SERVER", log_msg);
                log_to_file(ss_log_file, "STORAGE_SERVER", "SUCCESS", log_msg);
            }
        } else if (msg.type == MSG_WRITE_LOCK_SENTENCE) {
            // Handle sentence lock request
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), 
                     "Lock request for file '%s', sentence %d by user '%s'",
                     msg.filename, msg.sentence_number, msg.client_id);
            log_to_file(ss_log_file, "STORAGE_SERVER", "REQUEST", log_msg);
            
            Message response;
            memset(&response, 0, sizeof(Message));
            strncpy(response.filename, msg.filename, MAX_FILENAME_LENGTH - 1);
            response.filename[MAX_FILENAME_LENGTH - 1] = '\0';
            response.sentence_number = msg.sentence_number;
            
            // Validate sentence number (basic check)
            if (msg.sentence_number < 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Invalid sentence number: %d (must be >= 0)", msg.sentence_number);
                send(nm_socket, &response, sizeof(Message), 0);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Invalid sentence number");
                continue;
            }
            
            // Check if file exists
            char filepath[MAX_PATH_LENGTH + MAX_FILENAME_LENGTH + 2];
            snprintf(filepath, sizeof(filepath), "%s/%s", storage_path, msg.filename);
            FILE* test_file = fopen(filepath, "r");
            if (!test_file) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "File '%s' not found", msg.filename);
                send(nm_socket, &response, sizeof(Message), 0);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "File not found");
                continue;
            }
            fclose(test_file);
            
            // Try to acquire lock
            int lock_result = acquire_sentence_lock(msg.filename, 
                                                   msg.sentence_number, 
                                                   msg.client_id);
            
            if (lock_result == 0) {
                // Lock acquired successfully - save backup for undo
                if (save_backup_before_write(filepath) != 0) {
                    log_to_file(ss_log_file, "STORAGE_SERVER", "WARNING", 
                               "Failed to create backup, continuing anyway");
                }
                
                response.type = MSG_WRITE_LOCK_ACK;
                snprintf(response.message, sizeof(response.message),
                        "Lock acquired on sentence %d of file '%s'",
                        msg.sentence_number, msg.filename);
                log_to_file(ss_log_file, "STORAGE_SERVER", "SUCCESS", "Lock acquired and backup saved");
            } else if (lock_result == -2) {
                response.type = MSG_WRITE_LOCK_DENIED;
                char* owner = get_lock_owner(msg.filename, msg.sentence_number);
                snprintf(response.message, sizeof(response.message),
                        "Sentence %d is locked by user '%s'",
                        msg.sentence_number, owner ? owner : "unknown");
                if (owner) free(owner);
                log_to_file(ss_log_file, "STORAGE_SERVER", "DENIED", response.message);
            } else {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Failed to acquire lock on sentence %d", msg.sentence_number);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Lock acquisition failed");
            }
            
            send(nm_socket, &response, sizeof(Message), 0);
            
        } else if (msg.type == MSG_WRITE_UPDATE_WORD) {
            // Handle word update
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg),
                     "Update word request: file '%s', sentence %d, word %d",
                     msg.filename, msg.sentence_number, msg.word_index);
            log_to_file(ss_log_file, "STORAGE_SERVER", "REQUEST", log_msg);
            
            Message response;
            memset(&response, 0, sizeof(Message));
            strncpy(response.filename, msg.filename, MAX_FILENAME_LENGTH - 1);
            response.filename[MAX_FILENAME_LENGTH - 1] = '\0';
            response.sentence_number = msg.sentence_number;
            response.word_index = msg.word_index;
            
            // Validate input parameters
            if (msg.sentence_number < 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Invalid sentence number: %d", msg.sentence_number);
                send(nm_socket, &response, sizeof(Message), 0);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Invalid sentence number");
                continue;
            }
            
            if (msg.word_index < 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Invalid word index: %d", msg.word_index);
                send(nm_socket, &response, sizeof(Message), 0);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Invalid word index");
                continue;
            }
            
            // Verify lock
            if (!is_sentence_locked(msg.filename, msg.sentence_number)) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Sentence %d is not locked", msg.sentence_number);
                send(nm_socket, &response, sizeof(Message), 0);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Sentence not locked");
                continue;
            }
            
            // Build file path
            char filepath[MAX_PATH_LENGTH + MAX_FILENAME_LENGTH + 2];
            snprintf(filepath, sizeof(filepath), "%s/%s", storage_path, msg.filename);
            
            // Parse file (now supports empty files)
            FileContent* content = parse_file_to_sentences(filepath);
            if (!content) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Failed to parse file '%s'", msg.filename);
                send(nm_socket, &response, sizeof(Message), 0);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "File parsing failed");
                continue;
            }
            
            // Check if sentence number is valid for this file
            // Note: Empty files now have 1 empty sentence (sentence 0)
            // If sentence number is exactly equal to sentence_count, we create a new sentence
            if (msg.sentence_number > content->sentence_count) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Sentence number %d out of range (file has %d sentences)",
                        msg.sentence_number, content->sentence_count);
                send(nm_socket, &response, sizeof(Message), 0);
                free_file_content(content);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Sentence number out of range");
                continue;
            }
            
            // If sentence number equals sentence_count, automatically add a new sentence
            if (msg.sentence_number == content->sentence_count) {
                // Reallocate sentences array to accommodate new sentence
                Sentence* new_sentences = realloc(content->sentences, 
                                                 sizeof(Sentence) * (content->sentence_count + 1));
                if (!new_sentences) {
                    response.type = MSG_ERROR;
                    snprintf(response.message, sizeof(response.message),
                            "Memory allocation failed");
                    send(nm_socket, &response, sizeof(Message), 0);
                    free_file_content(content);
                    log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Memory allocation failed");
                    continue;
                }
                
                content->sentences = new_sentences;
                
                // Initialize the new sentence with empty words array
                Sentence* new_sentence = &content->sentences[content->sentence_count];
                new_sentence->words = malloc(sizeof(char*) * MAX_WORDS_PER_SENTENCE);
                if (!new_sentence->words) {
                    response.type = MSG_ERROR;
                    snprintf(response.message, sizeof(response.message),
                            "Memory allocation failed for words");
                    send(nm_socket, &response, sizeof(Message), 0);
                    free_file_content(content);
                    log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Memory allocation failed for words");
                    continue;
                }
                new_sentence->word_count = 0;
                new_sentence->delimiter = '.';
                
                content->sentence_count++;
                
                char log_msg[256];
                snprintf(log_msg, sizeof(log_msg), "Auto-created sentence %d", msg.sentence_number);
                log_to_file(ss_log_file, "STORAGE_SERVER", "INFO", log_msg);
            }
            
            // Update word
            int update_result = update_word_in_sentence(content, 
                                                        msg.sentence_number,
                                                        msg.word_index,
                                                        msg.word_content);
            
            if (update_result != 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Invalid sentence or word index");
                send(nm_socket, &response, sizeof(Message), 0);
                free_file_content(content);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Invalid index");
                continue;
            }
            
            // Write back to file
            if (write_content_to_file(filepath, content) != 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Failed to write changes to file");
                send(nm_socket, &response, sizeof(Message), 0);
                free_file_content(content);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "File write failed");
                continue;
            }
            
            free_file_content(content);
            
            // Send success
            response.type = MSG_WRITE_UPDATE_ACK;
            snprintf(response.message, sizeof(response.message),
                    "Word %d in sentence %d updated", msg.word_index, msg.sentence_number);
            
            log_to_file(ss_log_file, "STORAGE_SERVER", "SUCCESS", response.message);
            send(nm_socket, &response, sizeof(Message), 0);
            
        } else if (msg.type == MSG_WRITE_ADD_SENTENCE) {
            // Handle add sentence request
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg),
                     "Add sentence request for file '%s' by user '%s' with delimiter '%c'",
                     msg.filename, msg.client_id, msg.delimiter);
            log_to_file(ss_log_file, "STORAGE_SERVER", "REQUEST", log_msg);
            
            Message response;
            memset(&response, 0, sizeof(Message));
            strncpy(response.filename, msg.filename, MAX_FILENAME_LENGTH - 1);
            response.filename[MAX_FILENAME_LENGTH - 1] = '\0';
            
            // Parse the file to get current content
            char filepath[MAX_PATH_LENGTH + MAX_FILENAME_LENGTH + 2];
            snprintf(filepath, sizeof(filepath), "%s/%s", storage_path, msg.filename);
            
            FileContent* content = parse_file_to_sentences(filepath);
            if (!content) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Failed to parse file");
                send(nm_socket, &response, sizeof(Message), 0);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to parse file");
                continue;
            }
            
            // Add new sentence
            int add_result = add_sentence_to_content(content, msg.delimiter);
            if (add_result != 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Failed to add sentence");
                free_file_content(content);
                send(nm_socket, &response, sizeof(Message), 0);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to add sentence");
                continue;
            }
            
            // Get new sentence number before freeing
            int new_sentence_num = content->sentence_count - 1;
            
            // Write back to file
            int write_result = write_content_to_file(filepath, content);
            free_file_content(content);
            
            if (write_result != 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Failed to write file");
                send(nm_socket, &response, sizeof(Message), 0);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to write file");
                continue;
            }
            
            // Send success
            response.type = MSG_WRITE_ADD_SENTENCE_ACK;
            response.sentence_number = new_sentence_num;  // Return new sentence number
            snprintf(response.message, sizeof(response.message),
                    "New sentence added (sentence %d)", response.sentence_number);
            
            log_to_file(ss_log_file, "STORAGE_SERVER", "SUCCESS", response.message);
            send(nm_socket, &response, sizeof(Message), 0);
            
        } else if (msg.type == MSG_WRITE_RELEASE_LOCK) {
            // Handle lock release (ETIRW)
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg),
                     "Lock release request for file '%s', sentence %d by user '%s'",
                     msg.filename, msg.sentence_number, msg.client_id);
            log_to_file(ss_log_file, "STORAGE_SERVER", "REQUEST", log_msg);
            
            Message response;
            memset(&response, 0, sizeof(Message));
            strncpy(response.filename, msg.filename, MAX_FILENAME_LENGTH - 1);
            response.filename[MAX_FILENAME_LENGTH - 1] = '\0';
            response.sentence_number = msg.sentence_number;
            
            // Validate sentence number
            if (msg.sentence_number < 0) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Invalid sentence number: %d", msg.sentence_number);
                send(nm_socket, &response, sizeof(Message), 0);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Invalid sentence number");
                continue;
            }
            
            int release_result = release_sentence_lock(msg.filename,
                                                       msg.sentence_number,
                                                       msg.client_id);
            
            if (release_result == 0) {
                response.type = MSG_WRITE_RELEASE_ACK;
                snprintf(response.message, sizeof(response.message),
                        "Lock released on sentence %d", msg.sentence_number);
                log_to_file(ss_log_file, "STORAGE_SERVER", "SUCCESS", "Lock released");
                
                // After successful release, send updated file statistics to name server
                char filepath[MAX_PATH_LENGTH + MAX_FILENAME_LENGTH + 2];
                snprintf(filepath, sizeof(filepath), "%s/%s", storage_path, msg.filename);
                
                // Calculate file statistics
                int word_count = calculate_word_count(filepath);
                int char_count = calculate_char_count(filepath);
                
                // Get file size
                struct stat file_stat;
                long file_size = 0;
                if (stat(filepath, &file_stat) == 0) {
                    file_size = file_stat.st_size;
                }
                
                // Send statistics update to name server
                Message stats_msg;
                memset(&stats_msg, 0, sizeof(Message));
                stats_msg.type = MSG_UPDATE_FILE_STATS;
                strncpy(stats_msg.filename, msg.filename, MAX_FILENAME_LENGTH - 1);
                stats_msg.file_info.word_count = word_count;
                stats_msg.file_info.char_count = char_count;
                stats_msg.file_info.file_size = file_size;
                stats_msg.file_info.last_accessed = time(NULL);
                
                // Send to name server (blocking to ensure it arrives)
                if (send(nm_socket, &stats_msg, sizeof(Message), 0) < 0) {
                    log_to_file(ss_log_file, "STORAGE_SERVER", "WARNING", 
                               "Failed to send file statistics update");
                }
                
            } else if (release_result == -2) {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "You don't own the lock on sentence %d", msg.sentence_number);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Lock release denied");
            } else {
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Failed to release lock on sentence %d", msg.sentence_number);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Lock release failed");
            }
            
            send(nm_socket, &response, sizeof(Message), 0);
            
        } else if (msg.type == MSG_UNDO_FILE) {
            // Handle UNDO request
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg),
                     "UNDO request for file '%s' by user '%s'",
                     msg.filename, msg.client_id);
            log_to_file(ss_log_file, "STORAGE_SERVER", "REQUEST", log_msg);
            
            Message response;
            memset(&response, 0, sizeof(Message));
            strncpy(response.filename, msg.filename, MAX_FILENAME_LENGTH - 1);
            response.filename[MAX_FILENAME_LENGTH - 1] = '\0';
            
            // Build file path
            char filepath[MAX_PATH_LENGTH + MAX_FILENAME_LENGTH + 2];
            snprintf(filepath, sizeof(filepath), "%s/%s", storage_path, msg.filename);
            
            // Check if file exists
            FILE* test_file = fopen(filepath, "r");
            if (!test_file) {
                response.type = MSG_UNDO_FILE_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "File '%s' not found", msg.filename);
                send(nm_socket, &response, sizeof(Message), 0);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "File not found");
                continue;
            }
            fclose(test_file);
            
            // Check if backup exists
            if (!has_backup(filepath)) {
                response.type = MSG_UNDO_FILE_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "No undo history available for '%s'", msg.filename);
                send(nm_socket, &response, sizeof(Message), 0);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "No backup available");
                continue;
            }
            
            // Restore from backup
            if (restore_from_backup(filepath) != 0) {
                response.type = MSG_UNDO_FILE_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Failed to restore file from backup");
                send(nm_socket, &response, sizeof(Message), 0);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Restore failed");
                continue;
            }
            
            // Success
            response.type = MSG_UNDO_FILE_ACK;
            snprintf(response.message, sizeof(response.message),
                    "Successfully reverted last change to '%s'", msg.filename);
            send(nm_socket, &response, sizeof(Message), 0);
            log_to_file(ss_log_file, "STORAGE_SERVER", "SUCCESS", "File restored from backup");
            
            // After successful undo, send updated file statistics to name server
            int word_count = calculate_word_count(filepath);
            int char_count = calculate_char_count(filepath);
            
            // Get file size
            struct stat file_stat;
            long file_size = 0;
            if (stat(filepath, &file_stat) == 0) {
                file_size = file_stat.st_size;
            }
            
            // Send statistics update to name server
            Message stats_msg;
            memset(&stats_msg, 0, sizeof(Message));
            stats_msg.type = MSG_UPDATE_FILE_STATS;
            strncpy(stats_msg.filename, msg.filename, MAX_FILENAME_LENGTH - 1);
            stats_msg.file_info.word_count = word_count;
            stats_msg.file_info.char_count = char_count;
            stats_msg.file_info.file_size = file_size;
            stats_msg.file_info.last_accessed = time(NULL);
            
            // Send to name server (blocking to ensure it arrives)
            if (send(nm_socket, &stats_msg, sizeof(Message), 0) < 0) {
                log_to_file(ss_log_file, "STORAGE_SERVER", "WARNING", 
                           "Failed to send file statistics update after UNDO");
            }
        } else if (msg.type == MSG_READ_FILE_CONTENT) {
            // Handle file content read request for backup
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg),
                     "READ_FILE_CONTENT request for file '%s'", msg.filename);
            log_to_file(ss_log_file, "STORAGE_SERVER", "REQUEST", log_msg);
            
            // Build file path
            char filepath[MAX_PATH_LENGTH + MAX_FILENAME_LENGTH + 2];
            snprintf(filepath, sizeof(filepath), "%s/%s", storage_path, msg.filename);
            
            // Open file for reading
            FILE* file = fopen(filepath, "r");
            if (!file) {
                Message response;
                memset(&response, 0, sizeof(Message));
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Failed to open file '%s': %s", msg.filename, strerror(errno));
                send(nm_socket, &response, sizeof(Message), 0);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", response.message);
                continue;
            }
            
            // Read and send file content in chunks
            Message response;
            char buffer[BUFFER_SIZE];
            size_t bytes_read;
            int chunk_count = 0;
            int is_eof = 0;
            
            do {
                bytes_read = fread(buffer, 1, sizeof(buffer) - 1, file);
                is_eof = feof(file) || bytes_read < sizeof(buffer) - 1;
                
                memset(&response, 0, sizeof(Message));
                response.type = MSG_READ_FILE_CONTENT_ACK;
                strncpy(response.filename, msg.filename, MAX_FILENAME_LENGTH - 1);
                if (bytes_read > 0) {
                    memcpy(response.file_content, buffer, bytes_read);
                }
                response.content_length = bytes_read;
                response.is_last_chunk = is_eof ? 1 : 0;
                
                if (send(nm_socket, &response, sizeof(Message), 0) < 0) {
                    log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", 
                               "Failed to send file content chunk");
                    break;
                }
                chunk_count++;
            } while (!is_eof && bytes_read > 0);
            
            fclose(file);
            
            snprintf(log_msg, sizeof(log_msg),
                     "Sent %d chunks of file '%s' for backup", chunk_count, msg.filename);
            log_to_file(ss_log_file, "STORAGE_SERVER", "SUCCESS", log_msg);
            
        } else if (msg.type == MSG_WRITE_FILE_CONTENT) {
            // Handle file content write request for restore
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg),
                     "WRITE_FILE_CONTENT request for file '%s' (chunk size: %ld, last: %d)",
                     msg.filename, msg.content_length, msg.is_last_chunk);
            log_to_file(ss_log_file, "STORAGE_SERVER", "REQUEST", log_msg);
            
            // Build file path
            char filepath[MAX_PATH_LENGTH + MAX_FILENAME_LENGTH + 2];
            snprintf(filepath, sizeof(filepath), "%s/%s", storage_path, msg.filename);
            
            // Open file for appending (create if doesn't exist)
            static FILE* restore_file = NULL;
            static char current_restore_filename[MAX_FILENAME_LENGTH] = {0};
            
            // If this is a new file or different file, close previous and open new
            if (restore_file == NULL || strcmp(current_restore_filename, msg.filename) != 0) {
                if (restore_file) {
                    fclose(restore_file);
                }
                restore_file = fopen(filepath, "w");
                strncpy(current_restore_filename, msg.filename, MAX_FILENAME_LENGTH - 1);
                
                if (!restore_file) {
                    Message response;
                    memset(&response, 0, sizeof(Message));
                    response.type = MSG_ERROR;
                    snprintf(response.message, sizeof(response.message),
                            "Failed to create file '%s': %s", msg.filename, strerror(errno));
                    send(nm_socket, &response, sizeof(Message), 0);
                    log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", response.message);
                    current_restore_filename[0] = '\0';
                    continue;
                }
            }
            
            // Write content chunk
            if (fwrite(msg.file_content, 1, msg.content_length, restore_file) != (size_t)msg.content_length) {
                Message response;
                memset(&response, 0, sizeof(Message));
                response.type = MSG_ERROR;
                snprintf(response.message, sizeof(response.message),
                        "Failed to write to file '%s'", msg.filename);
                send(nm_socket, &response, sizeof(Message), 0);
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", response.message);
                fclose(restore_file);
                restore_file = NULL;
                current_restore_filename[0] = '\0';
                continue;
            }
            
            // If this is the last chunk, close the file and send acknowledgment
            if (msg.is_last_chunk) {
                fclose(restore_file);
                restore_file = NULL;
                current_restore_filename[0] = '\0';
                
                Message response;
                memset(&response, 0, sizeof(Message));
                response.type = MSG_WRITE_FILE_CONTENT_ACK;
                strncpy(response.filename, msg.filename, MAX_FILENAME_LENGTH - 1);
                snprintf(response.message, sizeof(response.message),
                        "File '%s' restored successfully", msg.filename);
                send(nm_socket, &response, sizeof(Message), 0);
                
                snprintf(log_msg, sizeof(log_msg),
                         "File '%s' restored successfully", msg.filename);
                log_to_file(ss_log_file, "STORAGE_SERVER", "SUCCESS", log_msg);
            }
        }
    }
    
    return NULL;
}

int verify_storage_path() {
    struct stat st;
    
    // Check if path exists
    if (stat(storage_path, &st) == 0) {
        if (S_ISDIR(st.st_mode)) {
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), "Using existing storage directory: %s", storage_path);
            log_message("STORAGE_SERVER", log_msg);
            log_to_file(ss_log_file, "STORAGE_SERVER", "INFO", log_msg);
            return 0;
        } else {
            log_error("STORAGE_SERVER", "Storage path exists but is not a directory");
            log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Storage path exists but is not a directory");
            return -1;
        }
    } else {
        // Try to create the directory
        if (mkdir(storage_path, 0755) == 0) {
            char log_msg[512];
            snprintf(log_msg, sizeof(log_msg), "Created storage directory: %s", storage_path);
            log_message("STORAGE_SERVER", log_msg);
            log_to_file(ss_log_file, "STORAGE_SERVER", "INFO", log_msg);
            return 0;
        } else {
            log_error("STORAGE_SERVER", "Failed to create storage directory");
            log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to create storage directory");
            return -1;
        }
    }
}

// Handle streaming request from a client
void* handle_client_stream(void* arg) {
    int client_socket = *(int*)arg;
    free(arg);
    
    Message msg;
    int bytes_received = recv(client_socket, &msg, sizeof(Message), 0);
    
    if (bytes_received <= 0) {
        log_error("STORAGE_SERVER", "Failed to receive stream request from client");
        log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to receive stream request");
        close(client_socket);
        return NULL;
    }
    
    if (msg.type == MSG_STREAM_REQUEST) {
        char log_msg[512];
        snprintf(log_msg, sizeof(log_msg), "Stream request from client '%s' for file '%s'", 
                 msg.client_id, msg.filename);
        log_message("STORAGE_SERVER", log_msg);
        log_to_file(ss_log_file, "STORAGE_SERVER", "REQUEST", log_msg);
        
        // Construct full file path
        char filepath[MAX_PATH_LENGTH + MAX_FILENAME_LENGTH + 2];
        snprintf(filepath, sizeof(filepath), "%s/%s", storage_path, msg.filename);
        
        // Open the file
        FILE* file = fopen(filepath, "r");
        if (file == NULL) {
            Message error_msg;
            memset(&error_msg, 0, sizeof(Message));
            error_msg.type = MSG_STREAM_ERROR;
            snprintf(error_msg.message, sizeof(error_msg.message), 
                     "Failed to open file: %s", strerror(errno));
            send(client_socket, &error_msg, sizeof(Message), 0);
            
            snprintf(log_msg, sizeof(log_msg), "Failed to stream file '%s': %s", 
                     msg.filename, strerror(errno));
            log_error("STORAGE_SERVER", log_msg);
            log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", log_msg);
            close(client_socket);
            return NULL;
        }
        
        // Read file content
        char content[BUFFER_SIZE];
        size_t bytes_read = fread(content, 1, BUFFER_SIZE - 1, file);
        content[bytes_read] = '\0';
        fclose(file);
        
        if (bytes_read == 0) {
            // Empty file
            Message end_msg;
            memset(&end_msg, 0, sizeof(Message));
            end_msg.type = MSG_STREAM_END;
            strcpy(end_msg.message, "End of stream (empty file)");
            send(client_socket, &end_msg, sizeof(Message), 0);
            
            log_message("STORAGE_SERVER", "Streamed empty file");
            log_to_file(ss_log_file, "STORAGE_SERVER", "SUCCESS", "Stream completed (empty file)");
            close(client_socket);
            return NULL;
        }
        
        // Parse content into words
        char* word_start = content;
        char* ptr = content;
        int word_count = 0;
        
        while (*ptr != '\0') {
            // Skip whitespace
            while (*ptr != '\0' && (*ptr == ' ' || *ptr == '\t' || *ptr == '\n' || *ptr == '\r')) {
                ptr++;
            }
            
            if (*ptr == '\0') break;
            
            word_start = ptr;
            
            // Find end of word
            while (*ptr != '\0' && *ptr != ' ' && *ptr != '\t' && *ptr != '\n' && *ptr != '\r') {
                ptr++;
            }
            
            // Extract word
            char word[256];
            int word_len = ptr - word_start;
            if (word_len >= 256) word_len = 255;
            strncpy(word, word_start, word_len);
            word[word_len] = '\0';
            
            // Send word to client
            Message word_msg;
            memset(&word_msg, 0, sizeof(Message));
            word_msg.type = MSG_STREAM_WORD;
            strncpy(word_msg.message, word, sizeof(word_msg.message) - 1);
            
            if (send(client_socket, &word_msg, sizeof(Message), 0) < 0) {
                log_error("STORAGE_SERVER", "Failed to send word to client");
                log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Stream interrupted");
                close(client_socket);
                return NULL;
            }
            
            word_count++;
            
            // Sleep for 0.1 seconds (100ms)
            usleep(100000);
        }
        
        // Send end of stream message
        Message end_msg;
        memset(&end_msg, 0, sizeof(Message));
        end_msg.type = MSG_STREAM_END;
        snprintf(end_msg.message, sizeof(end_msg.message), 
                 "End of stream (%d words)", word_count);
        send(client_socket, &end_msg, sizeof(Message), 0);
        
        snprintf(log_msg, sizeof(log_msg), 
                 "Stream completed for file '%s' (%d words sent)", 
                 msg.filename, word_count);
        log_message("STORAGE_SERVER", log_msg);
        log_to_file(ss_log_file, "STORAGE_SERVER", "SUCCESS", log_msg);
    }
    
    // Proper TCP connection teardown (FIN-ACK handshake)
    shutdown(client_socket, SHUT_RDWR);
    close(client_socket);
    return NULL;
}

// Thread to handle incoming client connections for streaming
void* handle_client_connections(void* arg) {
    (void)arg;
    
    while (1) {
        struct sockaddr_in client_addr;
        socklen_t addr_len = sizeof(client_addr);
        
        int* client_socket = malloc(sizeof(int));
        *client_socket = accept(client_listen_socket, (struct sockaddr*)&client_addr, &addr_len);
        
        if (*client_socket < 0) {
            log_error("STORAGE_SERVER", "Failed to accept client connection");
            log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to accept client connection");
            free(client_socket);
            continue;
        }
        
        char conn_log[256];
        snprintf(conn_log, sizeof(conn_log), "Client connected from %s:%d for streaming", 
                 inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));
        log_message("STORAGE_SERVER", conn_log);
        log_to_file(ss_log_file, "STORAGE_SERVER", "INFO", conn_log);
        
        // Handle in a separate thread
        pthread_t thread_id;
        if (pthread_create(&thread_id, NULL, handle_client_stream, client_socket) != 0) {
            log_error("STORAGE_SERVER", "Failed to create client handler thread");
            log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to create client handler thread");
            close(*client_socket);
            free(client_socket);
        } else {
            pthread_detach(thread_id);
        }
    }
    
    return NULL;
}

// Initialize client listening socket
int init_client_listener() {
    struct sockaddr_in server_addr;
    
    // Create socket
    client_listen_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (client_listen_socket < 0) {
        log_error("STORAGE_SERVER", "Failed to create client listening socket");
        log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to create client listening socket");
        return -1;
    }
    
    // Set socket options
    int opt = 1;
    if (setsockopt(client_listen_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        log_error("STORAGE_SERVER", "Failed to set socket options");
        log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to set socket options");
        close(client_listen_socket);
        return -1;
    }
    
    // Bind to any available port (let OS choose)
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = 0;  // Let OS assign port
    
    if (bind(client_listen_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        log_error("STORAGE_SERVER", "Failed to bind client listening socket");
        log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to bind client listening socket");
        close(client_listen_socket);
        return -1;
    }
    
    // Get the assigned port
    socklen_t addr_len = sizeof(server_addr);
    if (getsockname(client_listen_socket, (struct sockaddr*)&server_addr, &addr_len) < 0) {
        log_error("STORAGE_SERVER", "Failed to get socket name");
        log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to get socket name");
        close(client_listen_socket);
        return -1;
    }
    client_port = ntohs(server_addr.sin_port);
    
    // Listen for connections
    if (listen(client_listen_socket, 10) < 0) {
        log_error("STORAGE_SERVER", "Failed to listen on client socket");
        log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to listen on client socket");
        close(client_listen_socket);
        return -1;
    }
    
    char log_msg[256];
    snprintf(log_msg, sizeof(log_msg), "Client listening socket initialized on port %d", client_port);
    log_message("STORAGE_SERVER", log_msg);
    log_to_file(ss_log_file, "STORAGE_SERVER", "INFO", log_msg);
    
    return 0;
}

// Periodic cleanup thread for expired locks
void* lock_cleanup_thread(void* arg) {
    (void)arg;  // Suppress unused parameter warning
    
    while (1) {
        // Sleep for 60 seconds between cleanup cycles
        sleep(60);
        
        // Clean up expired locks
        cleanup_expired_locks();
    }
    
    return NULL;
}

void print_menu() {
    printf("\n=== Storage Server Menu ===\n");
    printf("Storage Server ID: %s\n", ss_id);
    printf("Storage Path: %s\n", storage_path);
    printf("Mode: %s\n", is_reconnect ? "Reconnected" : "New Connection");
    printf("Log File: ss_%s.log\n", ss_id);
    printf("Commands:\n");
    printf("  help    - Show this menu\n");
    printf("  status  - Show connection status\n");
    printf("  exit    - Disconnect and exit\n");
    printf("  (Storage operations will be implemented later)\n");
    printf("===========================\n");
    printf("> ");
    fflush(stdout);
}

int main(int argc, char* argv[]) {
    // Parse command line arguments
    // Expected: ./ss_server -new -id <ss_id> -path <storage_path> OR ./ss_server -reconnect -id <ss_id>
    
    // Parse flags first
    if (argc < 4) {
        fprintf(stderr, "Usage:\n");
        fprintf(stderr, "  New:       %s -new -id <storage_server_id> -path <storage_path>\n", argv[0]);
        fprintf(stderr, "  Reconnect: %s -reconnect -id <storage_server_id>\n", argv[0]);
        fprintf(stderr, "\nFlags:\n");
        fprintf(stderr, "  -new        : Create a new storage server connection (requires -path)\n");
        fprintf(stderr, "  -reconnect  : Reconnect an existing storage server (path retrieved from NM)\n");
        fprintf(stderr, "  -id         : Specify the storage server ID\n");
        fprintf(stderr, "  -path       : Specify the storage directory path (required for -new)\n");
        fprintf(stderr, "\nExamples:\n");
        fprintf(stderr, "  %s -new -id SS1 -path ./storage_ss1\n", argv[0]);
        fprintf(stderr, "  %s -reconnect -id SS1\n", argv[0]);
        exit(EXIT_FAILURE);
    }
    
    if (strcmp(argv[1], "-new") == 0) {
        is_reconnect = 0;
        
        if (argc != 6) {
            fprintf(stderr, "Error: -new requires both -id and -path flags\n");
            fprintf(stderr, "Usage: %s -new -id <storage_server_id> -path <storage_path>\n", argv[0]);
            exit(EXIT_FAILURE);
        }
        
        if (strcmp(argv[2], "-id") != 0 || strcmp(argv[4], "-path") != 0) {
            fprintf(stderr, "Error: Expected format: -new -id <id> -path <path>\n");
            exit(EXIT_FAILURE);
        }
        
        strncpy(ss_id, argv[3], MAX_ID_LENGTH - 1);
        strncpy(storage_path, argv[5], MAX_PATH_LENGTH - 1);
        
    } else if (strcmp(argv[1], "-reconnect") == 0) {
        is_reconnect = 1;
        
        if (argc != 4) {
            fprintf(stderr, "Error: -reconnect requires only -id flag\n");
            fprintf(stderr, "Usage: %s -reconnect -id <storage_server_id>\n", argv[0]);
            exit(EXIT_FAILURE);
        }
        
        if (strcmp(argv[2], "-id") != 0) {
            fprintf(stderr, "Error: Expected -id flag after -reconnect\n");
            exit(EXIT_FAILURE);
        }
        
        strncpy(ss_id, argv[3], MAX_ID_LENGTH - 1);
        // storage_path will be received from Name Server during reconnection
        storage_path[0] = '\0'; // Clear path for now
        
    } else {
        fprintf(stderr, "Error: First argument must be -new or -reconnect\n");
        exit(EXIT_FAILURE);
    }
    
    // Open log file
    char log_filename[128];
    snprintf(log_filename, sizeof(log_filename), "ss_%s.log", ss_id);
    ss_log_file = fopen(log_filename, "a");
    if (ss_log_file == NULL) {
        log_error("STORAGE_SERVER", "Failed to open log file");
    } else {
        log_to_file(ss_log_file, "STORAGE_SERVER", "INFO", "Storage Server starting...");
    }
    
    char log_msg[512];
    snprintf(log_msg, sizeof(log_msg), "Starting Storage Server with ID: %s, Path: %s (mode: %s)", 
             ss_id, storage_path[0] ? storage_path : "(will be retrieved)", is_reconnect ? "reconnect" : "new");
    log_message("STORAGE_SERVER", log_msg);
    log_to_file(ss_log_file, "STORAGE_SERVER", "INFO", log_msg);
    
    // Initialize lock manager for WRITE operations
    init_lock_manager();
    log_message("STORAGE_SERVER", "Lock manager initialized successfully");
    log_to_file(ss_log_file, "STORAGE_SERVER", "INFO", "Lock manager initialized successfully");
    
    // For new servers, verify/create storage path before connecting
    // For reconnect, we need to get the path from NM first
    if (!is_reconnect) {
        if (verify_storage_path() < 0) {
            log_error("STORAGE_SERVER", "Failed to setup storage path");
            log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to setup storage path");
            if (ss_log_file) fclose(ss_log_file);
            exit(EXIT_FAILURE);
        }
    }
    
    // Initialize client listening socket for streaming
    if (init_client_listener() < 0) {
        log_error("STORAGE_SERVER", "Failed to initialize client listener");
        log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to initialize client listener");
        if (ss_log_file) fclose(ss_log_file);
        exit(EXIT_FAILURE);
    }
    
    // Connect to name server
    if (connect_to_name_server() < 0) {
        log_error("STORAGE_SERVER", "Failed to establish connection with Name Server");
        log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to establish connection with Name Server");
        if (ss_log_file) fclose(ss_log_file);
        exit(EXIT_FAILURE);
    }
    
    // For reconnect, verify/create storage path after getting it from NM
    if (is_reconnect) {
        if (verify_storage_path() < 0) {
            log_error("STORAGE_SERVER", "Failed to setup storage path");
            log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to setup storage path");
            if (ss_log_file) fclose(ss_log_file);
            exit(EXIT_FAILURE);
        }
    }
    
    // Start thread to handle messages from Name Server
    pthread_t nm_handler_thread;
    if (pthread_create(&nm_handler_thread, NULL, handle_nm_messages, NULL) != 0) {
        log_error("STORAGE_SERVER", "Failed to create NM message handler thread");
        log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to create NM message handler thread");
        if (ss_log_file) fclose(ss_log_file);
        exit(EXIT_FAILURE);
    }
    pthread_detach(nm_handler_thread);
    
    // Start thread to handle client connections for streaming
    pthread_t client_handler_thread;
    if (pthread_create(&client_handler_thread, NULL, handle_client_connections, NULL) != 0) {
        log_error("STORAGE_SERVER", "Failed to create client connection handler thread");
        log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to create client connection handler thread");
        if (ss_log_file) fclose(ss_log_file);
        exit(EXIT_FAILURE);
    }
    pthread_detach(client_handler_thread);
    log_message("STORAGE_SERVER", "Client connection handler thread started");
    log_to_file(ss_log_file, "STORAGE_SERVER", "INFO", "Client connection handler thread started");
    
    // Start periodic lock cleanup thread
    pthread_t cleanup_thread;
    if (pthread_create(&cleanup_thread, NULL, lock_cleanup_thread, NULL) != 0) {
        log_error("STORAGE_SERVER", "Failed to create lock cleanup thread");
        log_to_file(ss_log_file, "STORAGE_SERVER", "WARNING", "Lock cleanup thread not started");
        // Continue anyway - non-critical feature
    } else {
        pthread_detach(cleanup_thread);
        log_message("STORAGE_SERVER", "Lock cleanup thread started (60 second interval)");
        log_to_file(ss_log_file, "STORAGE_SERVER", "INFO", "Lock cleanup thread started");
    }
    
    log_message("STORAGE_SERVER", "Storage Server ready");
    log_to_file(ss_log_file, "STORAGE_SERVER", "INFO", "Storage Server ready");
    print_menu();
    
    // Command loop
    char command[BUFFER_SIZE];
    while (1) {
        if (fgets(command, sizeof(command), stdin) == NULL) {
            break;
        }
        
        // Remove newline
        command[strcspn(command, "\n")] = 0;
        
        if (strlen(command) == 0) {
            printf("> ");
            fflush(stdout);
            continue;
        }
        
        if (strcmp(command, "exit") == 0) {
            log_message("STORAGE_SERVER", "Disconnecting from Name Server");
            
            // Send exit notification to Name Server
            if (nm_socket >= 0) {
                Message exit_msg;
                memset(&exit_msg, 0, sizeof(Message));
                exit_msg.type = MSG_SS_EXIT;
                strncpy(exit_msg.ss_id, ss_id, MAX_ID_LENGTH - 1);
                
                log_message("STORAGE_SERVER", "Sending exit notification to Name Server");
                log_to_file(ss_log_file, "STORAGE_SERVER", "INFO", "Sending graceful shutdown notification");
                
                if (send(nm_socket, &exit_msg, sizeof(Message), 0) > 0) {
                    // Wait for acknowledgment
                    Message ack_msg;
                    struct timeval tv;
                    tv.tv_sec = 5;  // 5 second timeout
                    tv.tv_usec = 0;
                    setsockopt(nm_socket, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof tv);
                    
                    int bytes = recv(nm_socket, &ack_msg, sizeof(Message), 0);
                    if (bytes > 0 && ack_msg.type == MSG_SS_EXIT_ACK) {
                        log_message("STORAGE_SERVER", ack_msg.message);
                        log_to_file(ss_log_file, "STORAGE_SERVER", "ACK", ack_msg.message);
                    } else {
                        log_message("STORAGE_SERVER", "Timeout waiting for exit acknowledgment");
                        log_to_file(ss_log_file, "STORAGE_SERVER", "WARNING", "No exit acknowledgment received");
                    }
                } else {
                    log_error("STORAGE_SERVER", "Failed to send exit notification");
                    log_to_file(ss_log_file, "STORAGE_SERVER", "ERROR", "Failed to send exit notification");
                }
            }
            
            break;
        } else if (strcmp(command, "help") == 0) {
            print_menu();
        } else if (strcmp(command, "status") == 0) {
            if (nm_socket >= 0) {
                printf("Status: Connected to Name Server (Socket: %d)\n", nm_socket);
                printf("Storage Path: %s\n", storage_path);
            } else {
                printf("Status: Disconnected\n");
            }
            printf("> ");
            fflush(stdout);
        } else {
            printf("Unknown command: %s (type 'help' for available commands)\n", command);
            printf("> ");
            fflush(stdout);
        }
    }
    
    // Cleanup
    if (nm_socket >= 0) {
        close(nm_socket);
    }
    
    if (ss_log_file) {
        log_to_file(ss_log_file, "STORAGE_SERVER", "INFO", "Storage Server shutdown complete");
        fclose(ss_log_file);
    }
    
    log_message("STORAGE_SERVER", "Storage Server shutdown complete");
    return 0;
}
