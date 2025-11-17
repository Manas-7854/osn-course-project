#include "ss_manager.h"
#include "../common/hashmap.h"
#include "../common/logging.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define HEARTBEAT_TIMEOUT 30  // seconds

static HashMap *ss_map = NULL;          // server_id -> StorageServerInfo*
static HashMap *file_map = NULL;        // filename -> server_id

int init_ss_manager() {
    log_info("SS_MANAGER", "Initializing Storage Server Manager");
    
    ss_map = hashmap_create();
    if (!ss_map) {
        log_error("SS_MANAGER", "Failed to create SS hashmap");
        return -1;
    }
    
    file_map = hashmap_create();
    if (!file_map) {
        log_error("SS_MANAGER", "Failed to create file hashmap");
        hashmap_destroy(ss_map);
        return -1;
    }
    
    log_info("SS_MANAGER", "Storage Server Manager initialized");
    return 0;
}

void cleanup_ss_manager() {
    log_info("SS_MANAGER", "Cleaning up Storage Server Manager");
    
    if (ss_map) {
        uint32_t count;
        char **keys = hashmap_keys(ss_map, &count);
        for (uint32_t i = 0; i < count; i++) {
            StorageServerInfo *ss = hashmap_get(ss_map, keys[i]);
            if (ss) {
                if (ss->file_list) {
                    for (uint32_t j = 0; j < ss->file_count; j++) {
                        free(ss->file_list[j]);
                    }
                    free(ss->file_list);
                }
                free(ss);
            }
            free(keys[i]);
        }
        free(keys);
        hashmap_destroy(ss_map);
    }
    
    if (file_map) {
        hashmap_destroy(file_map);
    }
}

int register_storage_server(const char *server_id, const char *ip, 
                            uint16_t nm_port, uint16_t client_port,
                            char **files, uint32_t file_count) {
    if (!server_id || !ip) return -1;
    
    StorageServerInfo *ss = malloc(sizeof(StorageServerInfo));
    if (!ss) {
        log_error("SS_MANAGER", "Failed to allocate memory for SS info");
        return -1;
    }
    
    strncpy(ss->server_id, server_id, sizeof(ss->server_id) - 1);
    strncpy(ss->ip_address, ip, sizeof(ss->ip_address) - 1);
    ss->nm_port = nm_port;
    ss->client_port = client_port;
    ss->last_heartbeat = time(NULL);
    ss->is_active = 1;
    ss->file_count = file_count;
    ss->file_capacity = file_count;
    
    // Copy file list
    if (file_count > 0 && files) {
        ss->file_list = malloc(sizeof(char*) * file_count);
        if (!ss->file_list) {
            free(ss);
            return -1;
        }
        for (uint32_t i = 0; i < file_count; i++) {
            if (files[i]) {  // Only process non-NULL files
                ss->file_list[i] = strdup(files[i]);
                add_file_to_ss(files[i], server_id);
            } else {
                ss->file_list[i] = NULL;
            }
        }
    } else {
        ss->file_list = NULL;
    }
    
    if (hashmap_put(ss_map, server_id, ss) < 0) {
        log_error("SS_MANAGER", "Failed to add SS to hashmap");
        if (ss->file_list) {
            for (uint32_t i = 0; i < file_count; i++) {
                free(ss->file_list[i]);
            }
            free(ss->file_list);
        }
        free(ss);
        return -1;
    }
    
    char msg[256];
    snprintf(msg, sizeof(msg), "Registered SS: %s at %s:%d with %u files", 
             server_id, ip, client_port, file_count);
    log_info("SS_MANAGER", msg);
    
    return 0;
}

StorageServerInfo* get_storage_server(const char *server_id) {
    if (!server_id) return NULL;
    return (StorageServerInfo*)hashmap_get(ss_map, server_id);
}

StorageServerInfo* get_ss_for_file(const char *filename) {
    if (!filename) return NULL;
    
    char *server_id = (char*)hashmap_get(file_map, filename);
    if (!server_id) return NULL;
    
    return get_storage_server(server_id);
}

int update_ss_heartbeat(const char *server_id) {
    if (!server_id) return -1;
    
    StorageServerInfo *ss = get_storage_server(server_id);
    if (!ss) return -1;
    
    ss->last_heartbeat = time(NULL);
    ss->is_active = 1;
    
    return 0;
}

int mark_ss_inactive(const char *server_id) {
    if (!server_id) return -1;
    
    StorageServerInfo *ss = get_storage_server(server_id);
    if (!ss) return -1;
    
    ss->is_active = 0;
    
    char msg[128];
    snprintf(msg, sizeof(msg), "Marked SS %s as inactive", server_id);
    log_warn("SS_MANAGER", msg);
    
    return 0;
}

StorageServerInfo** get_all_active_ss(uint32_t *count) {
    if (!count) return NULL;
    
    uint32_t total_count;
    char **keys = hashmap_keys(ss_map, &total_count);
    if (!keys) {
        *count = 0;
        return NULL;
    }
    
    StorageServerInfo **active_list = malloc(sizeof(StorageServerInfo*) * total_count);
    if (!active_list) {
        for (uint32_t i = 0; i < total_count; i++) {
            free(keys[i]);
        }
        free(keys);
        *count = 0;
        return NULL;
    }
    
    uint32_t active_count = 0;
    for (uint32_t i = 0; i < total_count; i++) {
        StorageServerInfo *ss = get_storage_server(keys[i]);
        if (ss && ss->is_active) {
            active_list[active_count++] = ss;
        }
        free(keys[i]);
    }
    free(keys);
    
    *count = active_count;
    return active_list;
}

int add_file_to_ss(const char *filename, const char *server_id) {
    if (!filename || !server_id) return -1;
    
    char *sid = strdup(server_id);
    if (!sid) return -1;
    
    if (hashmap_put(file_map, filename, sid) < 0) {
        free(sid);
        return -1;
    }
    
    return 0;
}

int remove_file_from_ss(const char *filename) {
    if (!filename) return -1;
    
    char *server_id = (char*)hashmap_get(file_map, filename);
    if (server_id) {
        free(server_id);
    }
    
    return hashmap_remove(file_map, filename);
}

int check_ss_heartbeats() {
    uint32_t count;
    char **keys = hashmap_keys(ss_map, &count);
    if (!keys) return 0;
    
    time_t now = time(NULL);
    int failed_count = 0;
    
    for (uint32_t i = 0; i < count; i++) {
        StorageServerInfo *ss = get_storage_server(keys[i]);
        if (ss && ss->is_active) {
            if ((now - ss->last_heartbeat) > HEARTBEAT_TIMEOUT) {
                mark_ss_inactive(keys[i]);
                failed_count++;
            }
        }
        free(keys[i]);
    }
    free(keys);
    
    return failed_count;
}
