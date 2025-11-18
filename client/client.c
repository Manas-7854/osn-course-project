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

void print_menu() {
    printf("\n=== Docs++ Client Menu ===\n");
    printf("Client ID: %s\n", client_id);
    printf("Mode: %s\n", is_reconnect ? "Reconnected" : "New Connection");
    printf("Commands:\n");
    printf("  CREATE <filename>       - Create a new file\n");
    printf("  DELETE <filename>       - Delete a file (owner only)\n");
    printf("  READ <filename>         - Read and display file contents\n");
    printf("  VIEW [flags]            - View files (flags: -a for all, -l for details)\n");
    printf("  INFO <filename>         - Show detailed information about a file\n");
    printf("  LIST                    - List all registered users\n");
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
        } else if (strncmp(command, "READ ", 5) == 0) {
            char* filename = command + 5;
            // Trim leading spaces
            while (*filename == ' ') filename++;
            handle_read_command(filename);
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
