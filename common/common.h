#ifndef COMMON_H
#define COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h>
#include <errno.h>
#include <time.h>

// Configuration
#define NM_PORT 8080
#define MAX_CLIENTS 100
#define MAX_STORAGE_SERVERS 50
#define BUFFER_SIZE 4096
#define MAX_PATH_LENGTH 256
#define MAX_ID_LENGTH 64

// Message Types
typedef enum {
    MSG_CLIENT_REGISTER,
    MSG_CLIENT_REGISTER_ACK,
    MSG_CLIENT_RECONNECT,
    MSG_CLIENT_RECONNECT_ACK,
    MSG_SS_REGISTER,
    MSG_SS_REGISTER_ACK,
    MSG_SS_RECONNECT,
    MSG_SS_RECONNECT_ACK,
    MSG_ERROR,
    MSG_SUCCESS
} MessageType;

// Message Structure
typedef struct {
    MessageType type;
    char client_id[MAX_ID_LENGTH];
    char ss_id[MAX_ID_LENGTH];
    char storage_path[MAX_PATH_LENGTH];
    int port;
    char message[BUFFER_SIZE];
} Message;

// Function Prototypes
void log_message(const char* component, const char* message);
void log_error(const char* component, const char* error);
void log_to_file(FILE* log_file, const char* component, const char* type, const char* message);

#endif // COMMON_H
