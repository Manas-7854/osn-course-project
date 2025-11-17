#include "../common/common.h"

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
} StorageServerInfo;

// Global Data
ClientInfo clients[MAX_CLIENTS];
StorageServerInfo storage_servers[MAX_STORAGE_SERVERS];
int client_count = 0;
int ss_count = 0;
pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t ss_mutex = PTHREAD_MUTEX_INITIALIZER;
FILE* nm_log_file = NULL;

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
        sleep(1);
        // TODO: Handle client commands here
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
    
    // Keep connection alive (for future commands)
    while (1) {
        sleep(1);
        // TODO: Handle storage server commands here
    }
    
    return NULL;
}

int main() {
    int server_socket;
    struct sockaddr_in server_addr, client_addr;
    socklen_t addr_len = sizeof(client_addr);
    
    log_message("NM_SERVER", "Starting Name Server...");
    
    // Open log file
    nm_log_file = fopen("nm_server.log", "a");
    if (nm_log_file == NULL) {
        log_error("NM_SERVER", "Failed to open log file");
    } else {
        log_to_file(nm_log_file, "NM_SERVER", "INFO", "Name Server starting...");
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
    if (nm_log_file) fclose(nm_log_file);
    return 0;
}
