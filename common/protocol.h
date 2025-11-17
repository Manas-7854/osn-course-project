#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>

// Message types
typedef enum {
    MSG_CLIENT_REGISTER = 100,
    MSG_CLIENT_VIEW = 101,
    MSG_CLIENT_CREATE = 102,
    MSG_CLIENT_DELETE = 103,
    MSG_CLIENT_INFO = 104,
    MSG_CLIENT_LIST_USERS = 105,
    MSG_CLIENT_ADDACCESS = 106,
    MSG_CLIENT_REMACCESS = 107,
    MSG_CLIENT_EXEC = 108,
    MSG_CLIENT_GET_SS_ADDRESS = 109,
    
    MSG_NM_RESPONSE = 200,
    MSG_NM_SS_ADDRESS = 201,
    MSG_NM_FILE_LIST = 202,
    
    MSG_SS_REGISTER = 300,
    MSG_SS_HEARTBEAT = 301,
    MSG_SS_ACK = 305,
    
    MSG_NM_CREATE_FILE = 400,
    MSG_NM_DELETE_FILE = 401,
    
    MSG_ERROR = 700,
    MSG_ACK = 801,
    MSG_DISCONNECT = 803
} MessageType;

// Message header
typedef struct __attribute__((packed)) {
    uint32_t magic_number;
    uint16_t version;
    uint16_t message_type;
    uint32_t payload_length;
    char sender_id[64];
} MessageHeader;

#define MAGIC_NUMBER 0xD0C5

// SS Registration Message
typedef struct __attribute__((packed)) {
    MessageHeader header;
    char server_id[64];
    char ip_address[46];
    uint16_t nm_port;
    uint16_t client_port;
    uint32_t file_count;
} SSRegisterMsg;

// Heartbeat Message
typedef struct __attribute__((packed)) {
    MessageHeader header;
    char server_id[64];
    uint8_t status;
} HeartbeatMsg;

// Client Registration Message
typedef struct __attribute__((packed)) {
    MessageHeader header;
    char username[64];
    char ip_address[46];
    uint16_t nm_port;
    uint16_t ss_port;
} ClientRegisterMsg;

#endif
