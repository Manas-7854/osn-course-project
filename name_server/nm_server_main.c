#include "../common/common.h"
#include "nm_file_manager.h"
#include "nm_trie.h"
#include "nm_cache.h"

// Forward declarations
void* handle_client(void* arg);
void* handle_storage_server(void* arg);

int main() {
    int server_socket;
    struct sockaddr_in server_addr, client_addr;
    socklen_t addr_len = sizeof(client_addr);
    
    log_message("NM_SERVER", "Starting Name Server...");
    
    // Open log file
    FILE* nm_log_file = fopen("nm_server.log", "a");
    if (nm_log_file == NULL) {
        log_error("NM_SERVER", "Failed to open log file");
    } else {
        log_to_file(nm_log_file, "NM_SERVER", "INFO", "Name Server starting...");
    }
    
    // Initialize file manager (includes Trie and Cache)
    file_manager_init(nm_log_file);
    
    if (trie_root == NULL) {
        log_error("NM_SERVER", "Failed to initialize Trie");
        if (nm_log_file) fclose(nm_log_file);
        exit(EXIT_FAILURE);
    }
    
    log_message("NM_SERVER", "Trie initialized for efficient file search");
    log_message("NM_SERVER", "Search cache initialized");
    log_to_file(nm_log_file, "NM_SERVER", "INFO", "Trie and cache initialized");
    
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
