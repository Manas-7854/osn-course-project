#include "../common/common.h"

int nm_socket = -1;
char client_id[MAX_ID_LENGTH];
int is_reconnect = 0;

int connect_to_name_server() {
    struct sockaddr_in nm_addr;
    
    // Create socket
    nm_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (nm_socket < 0) {
        log_error("CLIENT", "Failed to create socket");
        return -1;
    }
    
    // Setup name server address
    memset(&nm_addr, 0, sizeof(nm_addr));
    nm_addr.sin_family = AF_INET;
    nm_addr.sin_port = htons(NM_PORT);
    nm_addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    
    // Connect to name server
    if (connect(nm_socket, (struct sockaddr*)&nm_addr, sizeof(nm_addr)) < 0) {
        log_error("CLIENT", "Failed to connect to Name Server");
        close(nm_socket);
        return -1;
    }
    
    log_message("CLIENT", "Connected to Name Server");
    
    // Send registration or reconnection message
    Message reg_msg;
    reg_msg.type = is_reconnect ? MSG_CLIENT_RECONNECT : MSG_CLIENT_REGISTER;
    strncpy(reg_msg.client_id, client_id, MAX_ID_LENGTH - 1);
    
    if (send(nm_socket, &reg_msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send registration message");
        close(nm_socket);
        return -1;
    }
    
    // Wait for acknowledgment
    Message ack_msg;
    int bytes_received = recv(nm_socket, &ack_msg, sizeof(Message), 0);
    
    if (bytes_received <= 0) {
        log_error("CLIENT", "Failed to receive acknowledgment from Name Server");
        close(nm_socket);
        return -1;
    }
    
    if (ack_msg.type == MSG_CLIENT_REGISTER_ACK || ack_msg.type == MSG_CLIENT_RECONNECT_ACK) {
        log_message("CLIENT", ack_msg.message);
        return 0;
    } else if (ack_msg.type == MSG_ERROR) {
        log_error("CLIENT", ack_msg.message);
        close(nm_socket);
        return -1;
    }
    
    return -1;
}

void handle_create_command(char* filename) {
    if (strlen(filename) == 0) {
        printf("Error: Filename is required\n");
        printf("Usage: CREATE <filename>\n");
        return;
    }
    
    Message msg;
    memset(&msg, 0, sizeof(Message));
    msg.type = MSG_CREATE_FILE;
    strncpy(msg.filename, filename, MAX_FILENAME_LENGTH - 1);
    strncpy(msg.owner, client_id, MAX_USERNAME_LENGTH - 1);
    strncpy(msg.client_id, client_id, MAX_ID_LENGTH - 1);
    
    if (send(nm_socket, &msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send CREATE request");
        printf("Error: Failed to send CREATE request to Name Server\n");
        return;
    }
    
    // Wait for response
    Message response;
    int bytes = recv(nm_socket, &response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive response from Name Server");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (response.type == MSG_CREATE_FILE_ACK) {
        printf("Success: %s\n", response.message);
    } else if (response.type == MSG_ERROR) {
        printf("%s\n", response.message);
    }
}

void handle_delete_command(char* filename) {
    if (!filename || strlen(filename) == 0) {
        printf("Error: Filename is required\n");
        printf("Usage: DELETE <filename>\n");
        return;
    }
    
    Message msg;
    memset(&msg, 0, sizeof(Message));
    msg.type = MSG_DELETE_FILE;
    strncpy(msg.filename, filename, MAX_FILENAME_LENGTH - 1);
    strncpy(msg.client_id, client_id, MAX_ID_LENGTH - 1);
    
    if (send(nm_socket, &msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send DELETE request");
        printf("Error: Failed to send DELETE request to Name Server\n");
        return;
    }
    
    // Wait for response
    Message response;
    int bytes = recv(nm_socket, &response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive response from Name Server");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (response.type == MSG_DELETE_FILE_ACK) {
        printf("%s\n", response.message);
    } else if (response.type == MSG_ERROR) {
        printf("%s\n", response.message);
    }
}

void handle_undo_command(char* filename) {
    if (!filename || strlen(filename) == 0) {
        printf("Error: Filename is required\n");
        printf("Usage: UNDO <filename>\n");
        return;
    }
    
    Message msg;
    memset(&msg, 0, sizeof(Message));
    msg.type = MSG_UNDO_FILE;
    strncpy(msg.filename, filename, MAX_FILENAME_LENGTH - 1);
    strncpy(msg.client_id, client_id, MAX_ID_LENGTH - 1);
    
    if (send(nm_socket, &msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send UNDO request");
        printf("Error: Failed to send UNDO request to Name Server\n");
        return;
    }
    
    // Wait for response
    Message response;
    int bytes = recv(nm_socket, &response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive response from Name Server");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (response.type == MSG_UNDO_FILE_ACK) {
        printf("✓ %s\n", response.message);
    } else if (response.type == MSG_UNDO_FILE_ERROR) {
        printf("Error: %s\n", response.message);
    } else if (response.type == MSG_ERROR) {
        printf("Error: %s\n", response.message);
    }
}

void handle_read_command(char* filename) {
    if (!filename || strlen(filename) == 0) {
        printf("Error: Filename is required\n");
        printf("Usage: READ <filename>\n");
        return;
    }
    
    Message msg;
    memset(&msg, 0, sizeof(Message));
    msg.type = MSG_READ_FILE;
    strncpy(msg.filename, filename, MAX_FILENAME_LENGTH - 1);
    strncpy(msg.client_id, client_id, MAX_ID_LENGTH - 1);
    
    if (send(nm_socket, &msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send READ request");
        printf("Error: Failed to send READ request to Name Server\n");
        return;
    }
    
    // Wait for response
    Message response;
    int bytes = recv(nm_socket, &response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive response from Name Server");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (response.type == MSG_READ_FILE_RESPONSE && response.status == 1) {
        printf("\n=== Content of '%s' ===\n", response.filename);
        printf("%s", response.message);
        if (strlen(response.message) > 0 && response.message[strlen(response.message) - 1] != '\n') {
            printf("\n");  // Add newline if file doesn't end with one
        }
        printf("=== End of file ===\n\n");
    } else if (response.type == MSG_ERROR) {
        printf("%s\n", response.message);
    }
}

void handle_view_command(char* args) {
    Message msg;
    memset(&msg, 0, sizeof(Message));
    msg.type = MSG_VIEW_FILES;
    strncpy(msg.client_id, client_id, MAX_ID_LENGTH - 1);
    msg.view_flags.show_all = 0;
    msg.view_flags.show_details = 0;
    
    // Parse flags
    if (args && strlen(args) > 0) {
        if (strstr(args, "a") != NULL) {
            msg.view_flags.show_all = 1;
        }
        if (strstr(args, "l") != NULL) {
            msg.view_flags.show_details = 1;
        }
    }
    
    if (send(nm_socket, &msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send VIEW request");
        printf("Error: Failed to send VIEW request to Name Server\n");
        return;
    }
    
    // Wait for response
    Message response;
    int bytes = recv(nm_socket, &response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive response from Name Server");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (response.type == MSG_VIEW_FILES_RESPONSE) {
        if (response.file_count == 0) {
            printf("No files found.\n");
            return;
        }
        
        if (msg.view_flags.show_details) {
            // Show detailed view
            printf("\n%-30s %-10s %-10s %-20s %-15s %-15s\n", 
                   "Filename", "Words", "Chars", "Last Access", "Owner", "Storage Server");
            printf("=================================================================================================\n");
            
            for (int i = 0; i < response.file_count; i++) {
                FileMetadata* file = &response.files[i];
                char time_str[20];
                struct tm* tm_info = localtime(&file->last_accessed);
                strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M", tm_info);
                
                printf("%-30s %-10d %-10d %-20s %-15s %-15s\n",
                       file->filename,
                       file->word_count,
                       file->char_count,
                       time_str,
                       file->owner,
                       file->ss_id);
            }
        } else {
            // Show simple list
            printf("\nFiles:\n");
            for (int i = 0; i < response.file_count; i++) {
                printf("--> %s\n", response.files[i].filename);
            }
        }
        printf("\n");
    } else if (response.type == MSG_ERROR) {
        printf("Error: %s\n", response.message);
    }
}

void handle_info_command(char* filename) {
    if (!filename || strlen(filename) == 0) {
        printf("Error: Please provide a filename\n");
        printf("Usage: INFO <filename>\n");
        return;
    }
    
    Message msg;
    memset(&msg, 0, sizeof(Message));
    msg.type = MSG_INFO_FILE;
    strncpy(msg.client_id, client_id, MAX_ID_LENGTH - 1);
    strncpy(msg.filename, filename, MAX_FILENAME_LENGTH - 1);
    
    if (send(nm_socket, &msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send INFO request");
        printf("Error: Failed to send INFO request to Name Server\n");
        return;
    }
    
    // Wait for response
    Message response;
    int bytes = recv(nm_socket, &response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive response from Name Server");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (response.type == MSG_INFO_FILE_RESPONSE) {
        if (response.status == 0) {
            printf("Error: %s\n", response.message);
            return;
        }
        
        FileMetadata* file = &response.file_info;
        
        printf("\n=== File Information: %s ===\n", file->filename);
        printf("Owner:          %s\n", file->owner);
        printf("Storage Server: %s\n", file->ss_id);
        printf("File Size:      %ld bytes\n", file->file_size);
        printf("Word Count:     %d\n", file->word_count);
        printf("Character Count: %d\n", file->char_count);
        
        // Format timestamps
        char time_str[64];
        struct tm* tm_info;
        
        tm_info = localtime(&file->created_time);
        strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M:%S", tm_info);
        printf("Created:        %s\n", time_str);
        
        tm_info = localtime(&file->last_accessed);
        strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M:%S", tm_info);
        printf("Last Accessed:  %s\n", time_str);
        
        // Display access rights
        printf("\nAccess Rights:\n");
        printf("  Owner:  %s (full access)\n", file->owner);
        
        if (file->access_count > 0) {
            printf("  Users with access:\n");
            for (int i = 0; i < file->access_count; i++) {
                const char* rights_str;
                switch (file->access_list[i].rights) {
                    case ACCESS_READ:
                        rights_str = "read";
                        break;
                    case ACCESS_WRITE:
                        rights_str = "write";
                        break;
                    case ACCESS_READ_WRITE:
                        rights_str = "read/write";
                        break;
                    default:
                        rights_str = "none";
                        break;
                }
                printf("    - %s: %s\n",
                       file->access_list[i].username,
                       rights_str);
            }
        } else {
            printf("  No additional users with access\n");
        }
        printf("\n");
    } else if (response.type == MSG_ERROR) {
        printf("Error: %s\n", response.message);
    }
}

void handle_list_command() {
    Message msg;
    memset(&msg, 0, sizeof(Message));
    msg.type = MSG_LIST_USERS;
    strncpy(msg.client_id, client_id, MAX_ID_LENGTH - 1);
    
    if (send(nm_socket, &msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send LIST request");
        printf("Error: Failed to send LIST request to Name Server\n");
        return;
    }
    
    // Wait for response
    Message response;
    int bytes = recv(nm_socket, &response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive response from Name Server");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (response.type == MSG_LIST_USERS_RESPONSE) {
        if (response.user_count == 0) {
            printf("No registered users found.\n");
            return;
        }
        
        printf("\n=== Registered Users (%d) ===\n", response.user_count);
        for (int i = 0; i < response.user_count; i++) {
            printf("%3d. %s\n", i + 1, response.user_list[i]);
        }
        printf("\n");
    } else if (response.type == MSG_ERROR) {
        printf("Error: %s\n", response.message);
    }
}

void handle_stream_command(char* filename) {
    if (!filename || strlen(filename) == 0) {
        printf("Error: Filename is required\n");
        printf("Usage: STREAM <filename>\n");
        return;
    }
    
    // Step 1: Request streaming info from Name Server
    Message msg;
    memset(&msg, 0, sizeof(Message));
    msg.type = MSG_STREAM_FILE;
    strncpy(msg.filename, filename, MAX_FILENAME_LENGTH - 1);
    strncpy(msg.client_id, client_id, MAX_ID_LENGTH - 1);
    
    if (send(nm_socket, &msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send STREAM request");
        printf("Error: Failed to send STREAM request to Name Server\n");
        return;
    }
    
    // Wait for response with SS connection info
    Message response;
    int bytes = recv(nm_socket, &response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive response from Name Server");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (response.type == MSG_ERROR) {
        printf("%s\n", response.message);
        return;
    }
    
    if (response.type != MSG_STREAM_FILE_RESPONSE || response.status != 1) {
        printf("Error: Unexpected response from Name Server\n");
        return;
    }
    
    printf("Connecting to Storage Server '%s' at %s:%d for streaming...\n", 
           response.ss_id, response.ss_ip, response.port);
    
    // Step 2: Establish direct TCP connection to Storage Server (3-way handshake)
    int ss_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (ss_socket < 0) {
        log_error("CLIENT", "Failed to create socket for SS connection");
        printf("Error: Failed to create socket for Storage Server connection\n");
        return;
    }
    
    struct sockaddr_in ss_addr;
    memset(&ss_addr, 0, sizeof(ss_addr));
    ss_addr.sin_family = AF_INET;
    ss_addr.sin_port = htons(response.port);
    
    if (inet_pton(AF_INET, response.ss_ip, &ss_addr.sin_addr) <= 0) {
        log_error("CLIENT", "Invalid SS IP address");
        printf("Error: Invalid Storage Server IP address\n");
        close(ss_socket);
        return;
    }
    
    // TCP 3-way handshake (SYN, SYN-ACK, ACK) handled by connect()
    if (connect(ss_socket, (struct sockaddr*)&ss_addr, sizeof(ss_addr)) < 0) {
        log_error("CLIENT", "Failed to connect to Storage Server");
        printf("Error: Failed to connect to Storage Server at %s:%d\n", 
               response.ss_ip, response.port);
        printf("The storage server might be down. Please try again later.\n");
        close(ss_socket);
        return;
    }
    
    printf("Connected to Storage Server successfully!\n");
    
    // Step 3: Send stream request to SS
    Message stream_req;
    memset(&stream_req, 0, sizeof(Message));
    stream_req.type = MSG_STREAM_REQUEST;
    strncpy(stream_req.filename, filename, MAX_FILENAME_LENGTH - 1);
    strncpy(stream_req.client_id, client_id, MAX_ID_LENGTH - 1);
    
    if (send(ss_socket, &stream_req, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send stream request to SS");
        printf("Error: Failed to send stream request to Storage Server\n");
        close(ss_socket);
        return;
    }
    
    // Step 4: Receive and display streamed words
    printf("\n=== Streaming content of '%s' ===\n", filename);
    
    int word_count = 0;
    while (1) {
        Message word_msg;
        int word_bytes = recv(ss_socket, &word_msg, sizeof(Message), 0);
        
        if (word_bytes <= 0) {
            printf("\n\nError: Connection to Storage Server lost during streaming\n");
            log_error("CLIENT", "Connection lost during streaming");
            break;
        }
        
        if (word_msg.type == MSG_STREAM_ERROR) {
            printf("\n\nError: %s\n", word_msg.message);
            log_error("CLIENT", word_msg.message);
            break;
        }
        
        if (word_msg.type == MSG_STREAM_END) {
            printf("\n\n=== End of stream ===\n");
            printf("%s\n\n", word_msg.message);
            break;
        }
        
        if (word_msg.type == MSG_STREAM_WORD) {
            printf("%s ", word_msg.message);
            fflush(stdout);
            word_count++;
        }
    }
    
    // Step 5: Proper TCP connection teardown (4-way handshake: FIN, ACK, FIN, ACK)
    // shutdown() initiates the teardown, close() completes it
    shutdown(ss_socket, SHUT_RDWR);
    close(ss_socket);
    
    printf("Disconnected from Storage Server.\n");
}

void handle_exec_command(char* filename) {
    if (!filename || strlen(filename) == 0) {
        printf("Error: Filename is required\n");
        printf("Usage: EXEC <filename>\n");
        return;
    }
    
    // Send EXEC request to Name Server
    Message msg;
    memset(&msg, 0, sizeof(Message));
    msg.type = MSG_EXEC_FILE;
    strncpy(msg.filename, filename, MAX_FILENAME_LENGTH - 1);
    strncpy(msg.client_id, client_id, MAX_ID_LENGTH - 1);
    
    if (send(nm_socket, &msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send EXEC request");
        printf("Error: Failed to send EXEC request to Name Server\n");
        return;
    }
    
    // Wait for response with execution output
    Message response;
    int bytes = recv(nm_socket, &response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive response from Name Server");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (response.type == MSG_ERROR) {
        printf("%s\n", response.message);
        return;
    }
    
    if (response.type == MSG_EXEC_FILE_RESPONSE) {
        printf("\n=== Executing '%s' ===\n", filename);
        printf("%s", response.message);
        
        // Add newline if output doesn't end with one
        if (strlen(response.message) > 0 && 
            response.message[strlen(response.message) - 1] != '\n') {
            printf("\n");
        }
        
        if (response.status == 0) {
            printf("=== Execution completed with errors ===\n\n");
        } else {
            printf("=== Execution completed successfully ===\n\n");
        }
    } else {
        printf("Error: Unexpected response from Name Server\n");
    }
}

void handle_write_command(char* filename, char* sentence_num_str) {
    if (!filename || strlen(filename) == 0 || !sentence_num_str || strlen(sentence_num_str) == 0) {
        printf("Error: Filename and sentence number are required\n");
        printf("Usage: WRITE <filename> <sentence_number>\n");
        printf("Example: WRITE myfile.txt 0\n");
        return;
    }
    
    int sentence_number = atoi(sentence_num_str);
    
    if (sentence_number < 0) {
        printf("Error: Sentence number must be non-negative\n");
        return;
    }
    
    // Step 1: Request lock on sentence
    printf("Requesting lock on sentence %d of '%s'...\n", sentence_number, filename);
    
    Message lock_msg;
    memset(&lock_msg, 0, sizeof(Message));
    lock_msg.type = MSG_WRITE_FILE;
    strncpy(lock_msg.filename, filename, MAX_FILENAME_LENGTH - 1);
    strncpy(lock_msg.client_id, client_id, MAX_ID_LENGTH - 1);
    lock_msg.sentence_number = sentence_number;
    
    if (send(nm_socket, &lock_msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send WRITE lock request");
        printf("Error: Failed to send lock request to Name Server\n");
        return;
    }
    
    // Wait for lock response
    Message lock_response;
    int bytes = recv(nm_socket, &lock_response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive lock response from Name Server");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (lock_response.type == MSG_WRITE_LOCK_ACK) {
        printf("Lock acquired! You can now edit sentence %d.\n", sentence_number);
        printf("Enter word updates in format: <word_index> <content>\n");
        printf("Type 'ETIRW' when done.\n\n");
        
        int update_count = 0;
        char input_line[BUFFER_SIZE];
        
        // Step 2: Accept word updates
        while (1) {
            printf("Edit> ");
            fflush(stdout);
            
            if (fgets(input_line, sizeof(input_line), stdin) == NULL) {
                break;
            }
            
            // Remove newline
            input_line[strcspn(input_line, "\n")] = 0;
            
            // Check for empty input
            if (strlen(input_line) == 0) {
                continue;
            }
            
            // Check for ETIRW command
            if (strcmp(input_line, "ETIRW") == 0) {
                break;
            }
            
            // Parse word_index and content
            char* word_index_str = strtok(input_line, " ");
            char* word_content = strtok(NULL, "");  // Rest of the line
            
            if (!word_index_str || !word_content) {
                printf("Error: Invalid format. Use: <word_index> <content>\n");
                continue;
            }
            
            // Trim leading spaces from content
            while (*word_content == ' ') word_content++;
            
            int word_index = atoi(word_index_str);
            
            if (word_index < 0) {
                printf("Error: Word index must be non-negative\n");
                continue;
            }
            
            // Send word update request
            Message update_msg;
            memset(&update_msg, 0, sizeof(Message));
            update_msg.type = MSG_WRITE_UPDATE_WORD;
            strncpy(update_msg.filename, filename, MAX_FILENAME_LENGTH - 1);
            strncpy(update_msg.client_id, client_id, MAX_ID_LENGTH - 1);
            update_msg.sentence_number = sentence_number;
            update_msg.word_index = word_index;
            strncpy(update_msg.word_content, word_content, sizeof(update_msg.word_content) - 1);
            
            if (send(nm_socket, &update_msg, sizeof(Message), 0) < 0) {
                log_error("CLIENT", "Failed to send word update request");
                printf("Error: Failed to send update request\n");
                continue;
            }
            
            // Wait for update response
            Message update_response;
            int update_bytes = recv(nm_socket, &update_response, sizeof(Message), 0);
            
            if (update_bytes <= 0) {
                log_error("CLIENT", "Failed to receive update response");
                printf("Error: Connection to Name Server lost\n");
                break;
            }
            
            if (update_response.type == MSG_WRITE_UPDATE_ACK) {
                printf("✓ Word %d updated\n", word_index);
                update_count++;
            } else if (update_response.type == MSG_ERROR) {
                printf("Error: %s\n", update_response.message);
            }
        }
        
        // Step 3: Release lock
        printf("\nReleasing lock...\n");
        
        Message release_msg;
        memset(&release_msg, 0, sizeof(Message));
        release_msg.type = MSG_WRITE_RELEASE_LOCK;
        strncpy(release_msg.filename, filename, MAX_FILENAME_LENGTH - 1);
        strncpy(release_msg.client_id, client_id, MAX_ID_LENGTH - 1);
        release_msg.sentence_number = sentence_number;
        
        if (send(nm_socket, &release_msg, sizeof(Message), 0) < 0) {
            log_error("CLIENT", "Failed to send lock release request");
            printf("Error: Failed to send lock release request\n");
            return;
        }
        
        // Wait for release response
        Message release_response;
        int release_bytes = recv(nm_socket, &release_response, sizeof(Message), 0);
        
        if (release_bytes <= 0) {
            log_error("CLIENT", "Failed to receive release response");
            printf("Error: Connection to Name Server lost\n");
            return;
        }
        
        if (release_response.type == MSG_WRITE_RELEASE_ACK) {
            printf("Lock released successfully.\n");
            printf("\nSummary: %d word(s) updated in sentence %d of '%s'\n", 
                   update_count, sentence_number, filename);
        } else if (release_response.type == MSG_ERROR) {
            printf("Error releasing lock: %s\n", release_response.message);
        }
        
    } else if (lock_response.type == MSG_WRITE_LOCK_DENIED) {
        printf("Lock denied: %s\n", lock_response.message);
    } else if (lock_response.type == MSG_WRITE_FILE_DENIED) {
        printf("Permission denied: %s\n", lock_response.message);
    } else if (lock_response.type == MSG_ERROR) {
        printf("Error: %s\n", lock_response.message);
    }
}

void handle_add_sentence_command(char* filename, char delimiter_str) {
    if (!filename || strlen(filename) == 0) {
        printf("Error: Filename is required\n");
        printf("Usage: ADD_SENTENCE <filename> [delimiter]\n");
        printf("Example: ADD_SENTENCE myfile.txt .\n");
        printf("         ADD_SENTENCE myfile.txt !\n");
        printf("Delimiters: . (period), ! (exclamation), ? (question)\n");
        printf("Default delimiter is '.' if not specified\n");
        return;
    }
    
    // Validate and set delimiter (default to '.')
    char delimiter = '.';
    if (delimiter_str != '\0') {
        if (delimiter_str == '.' || delimiter_str == '!' || delimiter_str == '?') {
            delimiter = delimiter_str;
        } else {
            printf("Warning: Invalid delimiter '%c', using default '.'\n", delimiter_str);
        }
    }
    
    printf("Adding new sentence to '%s' with delimiter '%c'...\n", filename, delimiter);
    
    // Send ADD_SENTENCE request to Name Server
    Message msg;
    memset(&msg, 0, sizeof(Message));
    msg.type = MSG_WRITE_ADD_SENTENCE;
    strncpy(msg.filename, filename, MAX_FILENAME_LENGTH - 1);
    strncpy(msg.client_id, client_id, MAX_ID_LENGTH - 1);
    msg.delimiter = delimiter;
    
    if (send(nm_socket, &msg, sizeof(Message), 0) <= 0) {
        log_error("CLIENT", "Failed to send ADD_SENTENCE request");
        printf("Error: Failed to communicate with Name Server\n");
        return;
    }
    
    // Receive response
    Message response;
    memset(&response, 0, sizeof(Message));
    ssize_t bytes = recv(nm_socket, &response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive ADD_SENTENCE response");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (response.type == MSG_WRITE_ADD_SENTENCE_ACK) {
        printf("✓ New sentence added successfully!\n");
        printf("  Sentence number: %d\n", response.sentence_number);
        printf("  Delimiter: '%c'\n", delimiter);
        printf("\nYou can now use WRITE to edit this sentence:\n");
        printf("  WRITE %s %d\n", filename, response.sentence_number);
    } else if (response.type == MSG_ERROR) {
        printf("Error: %s\n", response.message);
    } else {
        printf("Error: Unexpected response from server\n");
    }
}

void handle_addaccess_command(char* args) {
    if (!args || strlen(args) == 0) {
        printf("Error: Invalid arguments\n");
        printf("Usage: ADDACCESS -R <filename> <username>  # Add read access\n");
        printf("       ADDACCESS -W <filename> <username>  # Add write (and read) access\n");
        return;
    }
    
    // Parse flags: -R or -W
    char* flag = strtok(args, " ");
    if (!flag || (strcmp(flag, "-R") != 0 && strcmp(flag, "-W") != 0)) {
        printf("Error: First argument must be -R (read) or -W (write)\n");
        printf("Usage: ADDACCESS -R <filename> <username>  # Add read access\n");
        printf("       ADDACCESS -W <filename> <username>  # Add write (and read) access\n");
        return;
    }
    
    // Parse filename
    char* filename = strtok(NULL, " ");
    if (!filename || strlen(filename) == 0) {
        printf("Error: Filename is required\n");
        return;
    }
    
    // Parse target username
    char* target_user = strtok(NULL, " ");
    if (!target_user || strlen(target_user) == 0) {
        printf("Error: Target username is required\n");
        return;
    }
    
    // Determine access rights
    AccessRights rights;
    if (strcmp(flag, "-R") == 0) {
        rights = ACCESS_READ;
    } else {  // -W
        rights = ACCESS_READ_WRITE;  // Write includes read
    }
    
    // Send request to Name Server
    Message msg;
    memset(&msg, 0, sizeof(Message));
    msg.type = MSG_ADDACCESS;
    strncpy(msg.filename, filename, MAX_FILENAME_LENGTH - 1);
    strncpy(msg.client_id, client_id, MAX_ID_LENGTH - 1);  // Current user (should be owner)
    strncpy(msg.target_username, target_user, MAX_USERNAME_LENGTH - 1);
    msg.access_rights = rights;
    
    if (send(nm_socket, &msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send ADDACCESS request");
        printf("Error: Failed to send ADDACCESS request to Name Server\n");
        return;
    }
 
    // Wait for response
    Message response;
    int bytes = recv(nm_socket, &response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive response from Name Server");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (response.type == MSG_ADDACCESS_ACK) {
        printf("%s\n", response.message);
    } else if (response.type == MSG_ERROR) {
        printf("%s\n", response.message);
    }
}

void handle_remaccess_command(char* args) {
    if (!args || strlen(args) == 0) {
        printf("Error: Invalid arguments\n");
        printf("Usage: REMACCESS <filename> <username>\n");
        return;
    }
    
    // Parse filename
    char* filename = strtok(args, " ");
    if (!filename || strlen(filename) == 0) {
        printf("Error: Filename is required\n");
        return;
    }
    
    // Parse target username
    char* target_user = strtok(NULL, " ");
    if (!target_user || strlen(target_user) == 0) {
        printf("Error: Target username is required\n");
        return;
    }
    
    // Send request to Name Server
    Message msg;
    memset(&msg, 0, sizeof(Message));
    msg.type = MSG_REMACCESS;
    strncpy(msg.filename, filename, MAX_FILENAME_LENGTH - 1);
    strncpy(msg.client_id, client_id, MAX_ID_LENGTH - 1);  // Current user (should be owner)
    strncpy(msg.target_username, target_user, MAX_USERNAME_LENGTH - 1);
    
    if (send(nm_socket, &msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send REMACCESS request");
        printf("Error: Failed to send REMACCESS request to Name Server\n");
        return;
    }
    
    // Wait for response
    Message response;
    int bytes = recv(nm_socket, &response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive response from Name Server");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (response.type == MSG_REMACCESS_ACK) {
        printf("%s\n", response.message);
    } else if (response.type == MSG_ERROR) {
        printf("%s\n", response.message);
    }
}

void handle_requestaccess_command(char* args) {
    if (!args || strlen(args) == 0) {
        printf("Error: Invalid arguments\n");
        printf("Usage: REQUESTACCESS -R <filename>  # Request read access\n");
        printf("       REQUESTACCESS -W <filename>  # Request write (and read) access\n");
        return;
    }
    
    // Parse flags: -R or -W
    char* flag = strtok(args, " ");
    if (!flag || (strcmp(flag, "-R") != 0 && strcmp(flag, "-W") != 0)) {
        printf("Error: First argument must be -R (read) or -W (write)\n");
        printf("Usage: REQUESTACCESS -R <filename>  # Request read access\n");
        printf("       REQUESTACCESS -W <filename>  # Request write (and read) access\n");
        return;
    }
    
    // Parse filename
    char* filename = strtok(NULL, " ");
    if (!filename || strlen(filename) == 0) {
        printf("Error: Filename is required\n");
        return;
    }
    
    // Determine access rights
    AccessRights rights;
    if (strcmp(flag, "-R") == 0) {
        rights = ACCESS_READ;
    } else {  // -W
        rights = ACCESS_READ_WRITE;  // Write includes read
    }
    
    // Send request to Name Server
    Message msg;
    memset(&msg, 0, sizeof(Message));
    msg.type = MSG_REQUESTACCESS;
    strncpy(msg.filename, filename, MAX_FILENAME_LENGTH - 1);
    strncpy(msg.client_id, client_id, MAX_ID_LENGTH - 1);  // Requester
    msg.access_rights = rights;
    
    if (send(nm_socket, &msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send REQUESTACCESS request");
        printf("Error: Failed to send REQUESTACCESS request to Name Server\n");
        return;
    }
    
    // Wait for response
    Message response;
    int bytes = recv(nm_socket, &response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive response from Name Server");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (response.type == MSG_REQUESTACCESS_ACK) {
        printf("%s\n", response.message);
    } else if (response.type == MSG_ERROR) {
        printf("%s\n", response.message);
    }
}

void handle_viewrequests_command() {
    // Send request to Name Server to view all pending requests for this user
    Message msg;
    memset(&msg, 0, sizeof(Message));
    msg.type = MSG_VIEWREQUESTS;
    strncpy(msg.client_id, client_id, MAX_ID_LENGTH - 1);
    
    if (send(nm_socket, &msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send VIEWREQUESTS request");
        printf("Error: Failed to send VIEWREQUESTS request to Name Server\n");
        return;
    }
    
    // Wait for response
    Message response;
    int bytes = recv(nm_socket, &response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive response from Name Server");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (response.type == MSG_VIEWREQUESTS_RESPONSE) {
        if (response.request_count == 0) {
            printf("\nNo pending access requests for your files.\n\n");
            return;
        }
        
        printf("\n=== Pending Access Requests (%d) ===\n", response.request_count);
        printf("%-5s %-20s %-30s %-12s %-20s\n", 
               "ID", "Requester", "Filename", "Access Type", "Request Time");
        printf("================================================================================\n");
        
        for (int i = 0; i < response.request_count; i++) {
            AccessRequest* req = &response.requests[i];
            const char* rights_str = (req->requested_rights == ACCESS_READ) ? "Read" : "Read/Write";
            
            char time_str[20];
            struct tm* tm_info = localtime(&req->request_time);
            strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M", tm_info);
            
            printf("%-5d %-20s %-30s %-12s %-20s\n",
                   req->request_id,
                   req->requester,
                   req->filename,
                   rights_str,
                   time_str);
        }
        printf("\nUse 'APPROVEREQUEST <request_id>' to approve or 'REJECTREQUEST <request_id>' to reject.\n\n");
    } else if (response.type == MSG_ERROR) {
        printf("Error: %s\n", response.message);
    }
}

void handle_approverequest_command(char* args) {
    if (!args || strlen(args) == 0) {
        printf("Error: Request ID is required\n");
        printf("Usage: APPROVEREQUEST <request_id>\n");
        return;
    }
    
    int request_id = atoi(args);
    if (request_id <= 0) {
        printf("Error: Invalid request ID\n");
        return;
    }
    
    // Send approve request to Name Server
    Message msg;
    memset(&msg, 0, sizeof(Message));
    msg.type = MSG_APPROVEREQUEST;
    strncpy(msg.client_id, client_id, MAX_ID_LENGTH - 1);  // Owner
    msg.request_id = request_id;
    
    if (send(nm_socket, &msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send APPROVEREQUEST request");
        printf("Error: Failed to send APPROVEREQUEST request to Name Server\n");
        return;
    }
    
    // Wait for response
    Message response;
    int bytes = recv(nm_socket, &response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive response from Name Server");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (response.type == MSG_APPROVEREQUEST_ACK) {
        printf("%s\n", response.message);
    } else if (response.type == MSG_ERROR) {
        printf("%s\n", response.message);
    }
}

void handle_rejectrequest_command(char* args) {
    if (!args || strlen(args) == 0) {
        printf("Error: Request ID is required\n");
        printf("Usage: REJECTREQUEST <request_id>\n");
        return;
    }
    
    int request_id = atoi(args);
    if (request_id <= 0) {
        printf("Error: Invalid request ID\n");
        return;
    }
    
    // Send reject request to Name Server
    Message msg;
    memset(&msg, 0, sizeof(Message));
    msg.type = MSG_REJECTREQUEST;
    strncpy(msg.client_id, client_id, MAX_ID_LENGTH - 1);  // Owner
    msg.request_id = request_id;
    
    if (send(nm_socket, &msg, sizeof(Message), 0) < 0) {
        log_error("CLIENT", "Failed to send REJECTREQUEST request");
        printf("Error: Failed to send REJECTREQUEST request to Name Server\n");
        return;
    }
    
    // Wait for response
    Message response;
    int bytes = recv(nm_socket, &response, sizeof(Message), 0);
    
    if (bytes <= 0) {
        log_error("CLIENT", "Failed to receive response from Name Server");
        printf("Error: Connection to Name Server lost\n");
        return;
    }
    
    if (response.type == MSG_REJECTREQUEST_ACK) {
        printf("%s\n", response.message);
    } else if (response.type == MSG_ERROR) {
        printf("%s\n", response.message);
    }
}

void print_menu() {
    printf("\n=== Docs++ Client Menu ===\n");
    printf("Client ID: %s\n", client_id);
    printf("Mode: %s\n", is_reconnect ? "Reconnected" : "New Connection");
    printf("Commands:\n");
    printf("  CREATE <filename>       - Create a new file\n");
    printf("  DELETE <filename>       - Delete a file (owner only)\n");
    printf("  READ <filename>         - Read and display file contents\n");
    printf("  WRITE <filename> <sentence_num> - Edit a sentence word-by-word\n");
    printf("  UNDO <filename>         - Revert the last change made to a file\n");
    printf("  STREAM <filename>       - Stream file contents word-by-word\n");
    printf("  EXEC <filename>         - Execute file contents as shell commands\n");
    printf("  VIEW [flags]            - View files (flags: -a for all, -l for details)\n");
    printf("  INFO <filename>         - Show detailed information about a file\n");
    printf("  LIST                    - List all registered users\n");
    printf("  ADDACCESS -R <filename> <user> - Add read access to a file\n");
    printf("  ADDACCESS -W <filename> <user> - Add write access to a file\n");
    printf("  REMACCESS <filename> <user>    - Remove all access from a user\n");
    printf("  REQUESTACCESS -R <filename>    - Request read access to a file\n");
    printf("  REQUESTACCESS -W <filename>    - Request write access to a file\n");
    printf("  VIEWREQUESTS            - View pending access requests for your files\n");
    printf("  APPROVEREQUEST <id>     - Approve an access request\n");
    printf("  REJECTREQUEST <id>      - Reject an access request\n");
    printf("  help                    - Show this menu\n");
    printf("  status                  - Show connection status\n");
    printf("  exit                    - Disconnect and exit\n");
    printf("========================\n");
    printf("> ");
    fflush(stdout);
}

int main(int argc, char* argv[]) {
    // Parse command line arguments
    // Expected: ./docs_client -new -u <client_id> OR ./docs_client -reconnect -u <client_id>
    if (argc != 4) {
        fprintf(stderr, "Usage: %s [-new|-reconnect] -u <client_id>\n", argv[0]);
        fprintf(stderr, "\nFlags:\n");
        fprintf(stderr, "  -new        : Create a new client connection\n");
        fprintf(stderr, "  -reconnect  : Reconnect an existing client\n");
        fprintf(stderr, "  -u          : Specify the client username/ID\n");
        fprintf(stderr, "\nExamples:\n");
        fprintf(stderr, "  %s -new -u Alice\n", argv[0]);
        fprintf(stderr, "  %s -reconnect -u Alice\n", argv[0]);
        exit(EXIT_FAILURE);
    }
    
    // Parse flags
    if (strcmp(argv[1], "-new") == 0) {
        is_reconnect = 0;
    } else if (strcmp(argv[1], "-reconnect") == 0) {
        is_reconnect = 1;
    } else {
        fprintf(stderr, "Error: First argument must be -new or -reconnect\n");
        exit(EXIT_FAILURE);
    }
    
    if (strcmp(argv[2], "-u") != 0) {
        fprintf(stderr, "Error: Expected -u flag before client ID\n");
        exit(EXIT_FAILURE);
    }
    
    strncpy(client_id, argv[3], MAX_ID_LENGTH - 1);
    
    char log_msg[256];
    snprintf(log_msg, sizeof(log_msg), "Starting client with ID: %s (mode: %s)", 
             client_id, is_reconnect ? "reconnect" : "new");
    log_message("CLIENT", log_msg);
    
    // Connect to name server
    if (connect_to_name_server() < 0) {
        log_error("CLIENT", "Failed to establish connection with Name Server");
        exit(EXIT_FAILURE);
    }
    
    log_message("CLIENT", "Client ready for commands");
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
            log_message("CLIENT", "Disconnecting from Name Server");
            break;
        } else if (strcmp(command, "help") == 0) {
            print_menu();
        } else if (strcmp(command, "status") == 0) {
            if (nm_socket >= 0) {
                printf("Status: Connected to Name Server (Socket: %d)\n", nm_socket);
            } else {
                printf("Status: Disconnected\n");
            }
            printf("> ");
            fflush(stdout);
        } else if (strncmp(command, "CREATE ", 7) == 0) {
            char* filename = command + 7;
            // Trim leading spaces
            while (*filename == ' ') filename++;
            handle_create_command(filename);
            printf("> ");
            fflush(stdout);
        } else if (strncmp(command, "DELETE ", 7) == 0) {
            char* filename = command + 7;
            // Trim leading spaces
            while (*filename == ' ') filename++;
            handle_delete_command(filename);
            printf("> ");
            fflush(stdout);
        } else if (strncmp(command, "UNDO ", 5) == 0) {
            char* filename = command + 5;
            // Trim leading spaces
            while (*filename == ' ') filename++;
            handle_undo_command(filename);
            printf("> ");
            fflush(stdout);
        } else if (strncmp(command, "READ ", 5) == 0) {
            char* filename = command + 5;
            // Trim leading spaces
            while (*filename == ' ') filename++;
            handle_read_command(filename);
            printf("> ");
            fflush(stdout);
        } else if (strncmp(command, "WRITE ", 6) == 0) {
            char* args = command + 6;
            // Trim leading spaces
            while (*args == ' ') args++;
            
            // Parse filename and sentence number
            char* filename = strtok(args, " ");
            char* sentence_num = strtok(NULL, " ");
            
            handle_write_command(filename, sentence_num);
            printf("> ");
            fflush(stdout);
        } else if (strncmp(command, "ADD_SENTENCE ", 13) == 0) {
            char* args = command + 13;
            // Trim leading spaces
            while (*args == ' ') args++;
            
            // Parse filename and optional delimiter
            char* filename = strtok(args, " ");
            char* delimiter_str = strtok(NULL, " ");
            char delimiter = '\0';
            
            if (delimiter_str && strlen(delimiter_str) > 0) {
                delimiter = delimiter_str[0];
            }
            
            handle_add_sentence_command(filename, delimiter);
            printf("> ");
            fflush(stdout);
        } else if (strcmp(command, "VIEWREQUESTS") == 0) {
            handle_viewrequests_command();
            printf("> ");
            fflush(stdout);
        } else if (strncmp(command, "VIEW", 4) == 0) {
            char* args = NULL;
            if (strlen(command) > 4 && command[4] == ' ') {
                args = command + 5;
                // Trim leading spaces
                while (*args == ' ') args++;
                // Remove '-' prefix if present
                if (*args == '-') args++;
            }
            handle_view_command(args);
            printf("> ");
            fflush(stdout);
        } else if (strncmp(command, "INFO ", 5) == 0) {
            char* filename = command + 5;
            // Trim leading spaces
            while (*filename == ' ') filename++;
            handle_info_command(filename);
            printf("> ");
            fflush(stdout);
        } else if (strcmp(command, "LIST") == 0) {
            handle_list_command();
            printf("> ");
            fflush(stdout);
        } else if (strncmp(command, "STREAM ", 7) == 0) {
            char* filename = command + 7;
            // Trim leading spaces
            while (*filename == ' ') filename++;
            handle_stream_command(filename);
            printf("> ");
            fflush(stdout);
        } else if (strncmp(command, "EXEC ", 5) == 0) {
            char* filename = command + 5;
            // Trim leading spaces
            while (*filename == ' ') filename++;
            handle_exec_command(filename);
            printf("> ");
            fflush(stdout);
        } else if (strncmp(command, "ADDACCESS ", 10) == 0) {
            char* args = command + 10;
            // Trim leading spaces
            while (*args == ' ') args++;
            handle_addaccess_command(args);
            printf("> ");
            fflush(stdout);
        } else if (strncmp(command, "REMACCESS ", 10) == 0) {
            char* args = command + 10;
            // Trim leading spaces
            while (*args == ' ') args++;
            handle_remaccess_command(args);
            printf("> ");
            fflush(stdout);
        } else if (strncmp(command, "REQUESTACCESS ", 14) == 0) {
            char* args = command + 14;
            // Trim leading spaces
            while (*args == ' ') args++;
            handle_requestaccess_command(args);
            printf("> ");
            fflush(stdout);
        } else if (strncmp(command, "APPROVEREQUEST ", 15) == 0) {
            char* args = command + 15;
            // Trim leading spaces
            while (*args == ' ') args++;
            handle_approverequest_command(args);
            printf("> ");
            fflush(stdout);
        } else if (strncmp(command, "REJECTREQUEST ", 14) == 0) {
            char* args = command + 14;
            // Trim leading spaces
            while (*args == ' ') args++;
            handle_rejectrequest_command(args);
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
    
    log_message("CLIENT", "Client shutdown complete");
    return 0;
}
