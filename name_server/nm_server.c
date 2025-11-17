#include "nm_server.h"
#include "ss_manager.h"
#include "client_manager.h"
#include "../common/logging.h"
#include "../common/protocol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>

static int client_socket_fd = -1;
static int ss_socket_fd = -1;
static int running = 0;
static pthread_t client_accept_thread;
static pthread_t ss_accept_thread;
static pthread_t heartbeat_monitor_thread;

// Initialize TCP socket
static int create_socket(int port) {
    int sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd < 0) {
        log_error("NM", "Failed to create socket");
        return -1;
    }
    
    int opt = 1;
    if (setsockopt(sock_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        log_warn("NM", "Failed to set SO_REUSEADDR");
    }
    
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);
    
    if (bind(sock_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        log_error("NM", "Failed to bind socket");
        close(sock_fd);
        return -1;
    }
    
    if (listen(sock_fd, MAX_CONNECTIONS) < 0) {
        log_error("NM", "Failed to listen on socket");
        close(sock_fd);
        return -1;
    }
    
    return sock_fd;
}

// Accept client connections loop
static void* accept_clients(void *arg) {
    (void)arg;  // Unused parameter
    log_info("NM", "Started accepting client connections");
    
    while (running) {
        struct sockaddr_in client_addr;
        socklen_t addr_len = sizeof(client_addr);
        
        int client_fd = accept(client_socket_fd, (struct sockaddr*)&client_addr, &addr_len);
        if (client_fd < 0) {
            if (running) {
                log_error("NM", "Failed to accept client connection");
            }
            continue;
        }
        
        char ip_str[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, ip_str, sizeof(ip_str));
        
        char msg[256];
        snprintf(msg, sizeof(msg), "Accepted client connection from %s:%d", 
                 ip_str, ntohs(client_addr.sin_port));
        log_info("NM", msg);
        
        // Create thread to handle this client
        pthread_t thread;
        int *client_fd_ptr = malloc(sizeof(int));
        *client_fd_ptr = client_fd;
        
        if (pthread_create(&thread, NULL, handle_client_connection, client_fd_ptr) != 0) {
            log_error("NM", "Failed to create client handler thread");
            close(client_fd);
            free(client_fd_ptr);
        } else {
            pthread_detach(thread);
        }
    }
    
    return NULL;
}

// Accept storage server connections loop
static void* accept_storage_servers(void *arg) {
    (void)arg;  // Unused parameter
    log_info("NM", "Started accepting storage server connections");
    
    while (running) {
        struct sockaddr_in ss_addr;
        socklen_t addr_len = sizeof(ss_addr);
        
        int ss_fd = accept(ss_socket_fd, (struct sockaddr*)&ss_addr, &addr_len);
        if (ss_fd < 0) {
            if (running) {
                log_error("NM", "Failed to accept SS connection");
            }
            continue;
        }
        
        char ip_str[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &ss_addr.sin_addr, ip_str, sizeof(ip_str));
        
        char msg[256];
        snprintf(msg, sizeof(msg), "Accepted SS connection from %s:%d", 
                 ip_str, ntohs(ss_addr.sin_port));
        log_info("NM", msg);
        
        // Create thread to handle this SS
        pthread_t thread;
        int *ss_fd_ptr = malloc(sizeof(int));
        *ss_fd_ptr = ss_fd;
        
        if (pthread_create(&thread, NULL, handle_ss_connection, ss_fd_ptr) != 0) {
            log_error("NM", "Failed to create SS handler thread");
            close(ss_fd);
            free(ss_fd_ptr);
        } else {
            pthread_detach(thread);
        }
    }
    
    return NULL;
}

// Heartbeat monitor thread
static void* heartbeat_monitor(void *arg) {
    (void)arg;
    log_info("NM", "Started heartbeat monitor");
    
    while (running) {
        sleep(10);  // Check every 10 seconds
        int failed = check_ss_heartbeats();
        if (failed > 0) {
            char msg[128];
            snprintf(msg, sizeof(msg), "Detected %d failed storage servers", failed);
            log_warn("NM", msg);
        }
    }
    
    return NULL;
}

int init_name_server(int client_port, int ss_port) {
    log_info("NM", "Initializing Name Server...");
    
    // Initialize SS manager
    if (init_ss_manager() < 0) {
        log_error("NM", "Failed to initialize SS manager");
        return -1;
    }
    
    // Initialize client manager
    if (init_client_manager() < 0) {
        log_error("NM", "Failed to initialize client manager");
        cleanup_ss_manager();
        return -1;
    }
    
    // Create client socket
    client_socket_fd = create_socket(client_port);
    if (client_socket_fd < 0) {
        cleanup_client_manager();
        cleanup_ss_manager();
        return -1;
    }
    
    char msg[128];
    snprintf(msg, sizeof(msg), "Client socket listening on port %d", client_port);
    log_info("NM", msg);
    
    // Create SS socket
    ss_socket_fd = create_socket(ss_port);
    if (ss_socket_fd < 0) {
        close(client_socket_fd);
        cleanup_client_manager();
        cleanup_ss_manager();
        return -1;
    }
    
    snprintf(msg, sizeof(msg), "SS socket listening on port %d", ss_port);
    log_info("NM", msg);
    
    return 0;
}

int start_name_server() {
    log_info("NM", "Starting Name Server...");
    running = 1;
    
    // Create accept threads
    if (pthread_create(&client_accept_thread, NULL, accept_clients, NULL) != 0) {
        log_error("NM", "Failed to create client accept thread");
        return -1;
    }
    
    if (pthread_create(&ss_accept_thread, NULL, accept_storage_servers, NULL) != 0) {
        log_error("NM", "Failed to create SS accept thread");
        pthread_cancel(client_accept_thread);
        return -1;
    }
    
    // Create heartbeat monitor thread
    if (pthread_create(&heartbeat_monitor_thread, NULL, heartbeat_monitor, NULL) != 0) {
        log_error("NM", "Failed to create heartbeat monitor thread");
        pthread_cancel(client_accept_thread);
        pthread_cancel(ss_accept_thread);
        return -1;
    }
    
    log_info("NM", "Name Server is running");
    
    // Wait for threads
    pthread_join(client_accept_thread, NULL);
    pthread_join(ss_accept_thread, NULL);
    
    return 0;
}

void shutdown_name_server() {
    log_info("NM", "Shutting down Name Server...");
    running = 0;
    
    if (client_socket_fd >= 0) {
        close(client_socket_fd);
    }
    if (ss_socket_fd >= 0) {
        close(ss_socket_fd);
    }
    
    cleanup_client_manager();
    cleanup_ss_manager();
    log_info("NM", "Name Server shutdown complete");
}

// Client connection handler with registration
void* handle_client_connection(void *arg) {
    int client_fd = *(int*)arg;
    free(arg);
    
    log_info("NM", "Client handler thread started");
    
    // Receive registration message
    ClientRegisterMsg reg_msg;
    ssize_t bytes = recv(client_fd, &reg_msg, sizeof(reg_msg), 0);
    
    if (bytes != sizeof(reg_msg)) {
        char msg[128];
        snprintf(msg, sizeof(msg), "Failed to receive client registration (got %ld bytes, expected %lu)",
                 bytes, sizeof(reg_msg));
        log_error("NM", msg);
        close(client_fd);
        return NULL;
    }
    
    // Convert from network byte order
    reg_msg.header.magic_number = ntohl(reg_msg.header.magic_number);
    reg_msg.header.version = ntohs(reg_msg.header.version);
    reg_msg.header.message_type = ntohs(reg_msg.header.message_type);
    reg_msg.header.payload_length = ntohl(reg_msg.header.payload_length);
    reg_msg.nm_port = ntohs(reg_msg.nm_port);
    reg_msg.ss_port = ntohs(reg_msg.ss_port);
    
    char debug_msg[256];
    snprintf(debug_msg, sizeof(debug_msg),
             "Received client msg: magic=0x%X, type=%d, username=%s",
             reg_msg.header.magic_number, reg_msg.header.message_type,
             reg_msg.username);
    log_info("NM", debug_msg);
    
    if (reg_msg.header.message_type != MSG_CLIENT_REGISTER) {
        snprintf(debug_msg, sizeof(debug_msg),
                 "Invalid message type from client: expected %d, got %d",
                 MSG_CLIENT_REGISTER, reg_msg.header.message_type);
        log_error("NM", debug_msg);
        close(client_fd);
        return NULL;
    }
    
    // Register client
    int result = register_client(reg_msg.username, reg_msg.ip_address,
                                 reg_msg.nm_port, reg_msg.ss_port);
    
    // Send acknowledgment
    MessageHeader ack;
    ack.magic_number = htonl(MAGIC_NUMBER);
    ack.version = htons(0x0100);
    ack.message_type = htons(result == 0 ? MSG_ACK : MSG_ERROR);
    ack.payload_length = htonl(0);
    memset(ack.sender_id, 0, sizeof(ack.sender_id));
    strncpy(ack.sender_id, "NM_SERVER", sizeof(ack.sender_id) - 1);
    
    send(client_fd, &ack, sizeof(ack), 0);
    
    if (result == 0) {
        // Keep connection alive for future commands (placeholder)
        // For now, just close after registration
        char msg[128];
        snprintf(msg, sizeof(msg), "Client %s registered successfully", reg_msg.username);
        log_info("NM", msg);
    }
    
    close(client_fd);
    log_info("NM", "Client disconnected");
    return NULL;
}

// SS connection handler with registration
void* handle_ss_connection(void *arg) {
    int ss_fd = *(int*)arg;
    free(arg);
    
    log_info("NM", "SS handler thread started");
    
    // Receive registration message
    SSRegisterMsg reg_msg;
    ssize_t bytes = recv(ss_fd, &reg_msg, sizeof(reg_msg), 0);
    
    if (bytes != sizeof(reg_msg)) {
        char msg[128];
        snprintf(msg, sizeof(msg), "Failed to receive SS registration (got %ld bytes, expected %lu)", 
                 bytes, sizeof(reg_msg));
        log_error("NM", msg);
        close(ss_fd);
        return NULL;
    }
    
    // Convert from network byte order
    reg_msg.header.magic_number = ntohl(reg_msg.header.magic_number);
    reg_msg.header.version = ntohs(reg_msg.header.version);
    reg_msg.header.message_type = ntohs(reg_msg.header.message_type);
    reg_msg.header.payload_length = ntohl(reg_msg.header.payload_length);
    reg_msg.nm_port = ntohs(reg_msg.nm_port);
    reg_msg.client_port = ntohs(reg_msg.client_port);
    reg_msg.file_count = ntohl(reg_msg.file_count);
    
    char debug_msg[256];
    snprintf(debug_msg, sizeof(debug_msg), 
             "Received SS msg: magic=0x%X, type=%d, server_id=%s, files=%u",
             reg_msg.header.magic_number, reg_msg.header.message_type, 
             reg_msg.server_id, reg_msg.file_count);
    log_info("NM", debug_msg);
    
    if (reg_msg.header.message_type != MSG_SS_REGISTER) {
        snprintf(debug_msg, sizeof(debug_msg), 
                 "Invalid message type from SS: expected %d, got %d", 
                 MSG_SS_REGISTER, reg_msg.header.message_type);
        log_error("NM", debug_msg);
        close(ss_fd);
        return NULL;
    }
    
    // Read file list
    char **files = NULL;
    if (reg_msg.file_count > 0) {
        files = malloc(sizeof(char*) * reg_msg.file_count);
        for (uint32_t i = 0; i < reg_msg.file_count; i++) {
            files[i] = NULL;  // Initialize to NULL
            char filename[256];
            bytes = recv(ss_fd, filename, sizeof(filename), 0);
            if (bytes > 0) {
                files[i] = strdup(filename);
            }
        }
    }
    
    // Register SS
    int result = register_storage_server(reg_msg.server_id, reg_msg.ip_address,
                                         reg_msg.nm_port, reg_msg.client_port,
                                         files, reg_msg.file_count);
    
    // Send acknowledgment
    MessageHeader ack;
    ack.magic_number = htonl(MAGIC_NUMBER);
    ack.message_type = htons(result == 0 ? MSG_ACK : MSG_ERROR);
    ack.payload_length = htonl(0);
    send(ss_fd, &ack, sizeof(ack), 0);
    
    if (files) {
        for (uint32_t i = 0; i < reg_msg.file_count; i++) {
            if (files[i]) {  // Only free if allocated
                free(files[i]);
            }
        }
        free(files);
    }
    
    if (result == 0) {
        // Keep connection alive for heartbeats
        while (running) {
            HeartbeatMsg hb_msg;
            bytes = recv(ss_fd, &hb_msg, sizeof(hb_msg), 0);
            
            if (bytes <= 0) break;
            
            // Convert from network byte order
            hb_msg.header.message_type = ntohs(hb_msg.header.message_type);
            
            if (hb_msg.header.message_type == MSG_SS_HEARTBEAT) {
                update_ss_heartbeat(hb_msg.server_id);
                log_info("NM", "Heartbeat received");
            }
        }
    }
    
    close(ss_fd);
    log_info("NM", "SS disconnected");
    return NULL;
}
