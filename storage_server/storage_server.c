#include "../common/common.h"
#include <sys/stat.h>
#include <sys/types.h>

int nm_socket = -1;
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
    reg_msg.type = is_reconnect ? MSG_SS_RECONNECT : MSG_SS_REGISTER;
    strncpy(reg_msg.ss_id, ss_id, MAX_ID_LENGTH - 1);
    strncpy(reg_msg.storage_path, storage_path, MAX_PATH_LENGTH - 1);
    
    char log_msg[512];
    snprintf(log_msg, sizeof(log_msg), "Sending %s request to Name Server", 
             is_reconnect ? "reconnection" : "registration");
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
