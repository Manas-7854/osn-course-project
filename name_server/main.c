#include "nm_server.h"
#include "../common/logging.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>

static void signal_handler(int sig) {
    printf("\nReceived signal %d, shutting down...\n", sig);
    shutdown_name_server();
    close_logging();
    exit(0);
}

int main(int argc, char *argv[]) {
    int client_port = DEFAULT_NM_CLIENT_PORT;
    int ss_port = DEFAULT_NM_SS_PORT;
    
    // Parse command line arguments
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-cp") == 0 && i + 1 < argc) {
            client_port = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-sp") == 0 && i + 1 < argc) {
            ss_port = atoi(argv[++i]);
        }
    }
    
    // Initialize logging
    init_logging("nameserver.log");
    
    // Setup signal handlers
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    printf("=== Docs++ Name Server ===\n");
    printf("Client Port: %d\n", client_port);
    printf("SS Port: %d\n", ss_port);
    printf("==========================\n\n");
    
    // Initialize and start server
    if (init_name_server(client_port, ss_port) < 0) {
        fprintf(stderr, "Failed to initialize Name Server\n");
        close_logging();
        return 1;
    }
    
    printf("Name Server ready. Press Ctrl+C to stop.\n\n");
    
    if (start_name_server() < 0) {
        fprintf(stderr, "Failed to start Name Server\n");
        close_logging();
        return 1;
    }
    
    close_logging();
    return 0;
}
