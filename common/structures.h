#ifndef STRUCTURES_H
#define STRUCTURES_H

#include <stdint.h>
#include <time.h>

// Storage Server Information
typedef struct {
    char server_id[64];
    char ip_address[46];
    uint16_t nm_port;
    uint16_t client_port;
    uint64_t last_heartbeat;
    uint8_t is_active;
    char **file_list;
    uint32_t file_count;
    uint32_t file_capacity;
} StorageServerInfo;

// File to SS mapping
typedef struct {
    char filename[256];
    char server_id[64];
} FileMapping;

// Client Information
typedef struct {
    char username[64];
    char client_id[64];
    char ip_address[46];
    uint16_t nm_port;
    uint16_t ss_port;
    time_t connected_time;
    uint8_t is_authenticated;
    uint32_t active_operations;
} ClientInfo;

#endif
