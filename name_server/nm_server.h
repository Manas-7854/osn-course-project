#ifndef NM_SERVER_H
#define NM_SERVER_H

#include <pthread.h>

#define DEFAULT_NM_CLIENT_PORT 8000
#define DEFAULT_NM_SS_PORT 8001
#define MAX_CONNECTIONS 100

// Initialize Name Server
// Returns: 0 on success, -1 on failure
int init_name_server(int client_port, int ss_port);

// Start Name Server (blocking call)
// Returns: 0 on success, -1 on failure
int start_name_server();

// Shutdown Name Server gracefully
void shutdown_name_server();

// Handle client connection
void* handle_client_connection(void *arg);

// Handle storage server connection
void* handle_ss_connection(void *arg);

#endif
