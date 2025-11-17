#include "client_manager.h"
#include "../common/logging.h"
#include "../common/hashmap.h"
#include "../common/structures.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <pthread.h>
#include <time.h>

#define CLIENT_TIMEOUT_SECONDS 300  // 5 minutes of inactivity

static HashMap *client_map = NULL;
static pthread_rwlock_t client_lock;

int init_client_manager() {
    log_info("CLIENT_MANAGER", "Initializing Client Manager");
    
    client_map = hashmap_create();
    if (!client_map) {
        log_error("CLIENT_MANAGER", "Failed to create client hashmap");
        return -1;
    }
    
    if (pthread_rwlock_init(&client_lock, NULL) != 0) {
        hashmap_destroy(client_map);
        log_error("CLIENT_MANAGER", "Failed to initialize rwlock");
        return -1;
    }
    
    log_info("CLIENT_MANAGER", "Client Manager initialized");
    return 0;
}

void cleanup_client_manager() {
    if (!client_map) return;
    
    pthread_rwlock_wrlock(&client_lock);
    
    // Free all client info structures
    uint32_t count;
    char **keys = hashmap_keys(client_map, &count);
    if (keys) {
        for (uint32_t i = 0; i < count; i++) {
            ClientInfo *client = (ClientInfo*)hashmap_get(client_map, keys[i]);
            if (client) {
                free(client);
            }
            free(keys[i]);
        }
        free(keys);
        hashmap_destroy(client_map);
    }
    
    pthread_rwlock_unlock(&client_lock);
    pthread_rwlock_destroy(&client_lock);
    
    log_info("CLIENT_MANAGER", "Client Manager cleaned up");
}

int register_client(const char *username, const char *ip_address,
                   uint16_t nm_port, uint16_t ss_port) {
    if (!username || !ip_address) return -1;
    
    pthread_rwlock_wrlock(&client_lock);
    
    // Check if client already exists
    if (hashmap_get(client_map, username) != NULL) {
        pthread_rwlock_unlock(&client_lock);
        log_warn("CLIENT_MANAGER", "Client already registered");
        return -1;
    }
    
    ClientInfo *client = malloc(sizeof(ClientInfo));
    if (!client) {
        pthread_rwlock_unlock(&client_lock);
        log_error("CLIENT_MANAGER", "Failed to allocate memory for client");
        return -1;
    }
    
    strncpy(client->username, username, sizeof(client->username) - 1);
    client->username[sizeof(client->username) - 1] = '\0';
    
    snprintf(client->client_id, sizeof(client->client_id), "CLI_%s", username);
    
    strncpy(client->ip_address, ip_address, sizeof(client->ip_address) - 1);
    client->ip_address[sizeof(client->ip_address) - 1] = '\0';
    
    client->nm_port = nm_port;
    client->ss_port = ss_port;
    client->connected_time = time(NULL);
    client->is_authenticated = 1;
    client->active_operations = 0;
    
    if (hashmap_put(client_map, username, client) < 0) {
        free(client);
        pthread_rwlock_unlock(&client_lock);
        log_error("CLIENT_MANAGER", "Failed to add client to hashmap");
        return -1;
    }
    
    pthread_rwlock_unlock(&client_lock);
    
    char msg[256];
    snprintf(msg, sizeof(msg), "Registered client: %s at %s:%d", 
             username, ip_address, nm_port);
    log_info("CLIENT_MANAGER", msg);
    
    return 0;
}

int unregister_client(const char *username) {
    if (!username) return -1;
    
    pthread_rwlock_wrlock(&client_lock);
    
    ClientInfo *client = (ClientInfo*)hashmap_get(client_map, username);
    if (!client) {
        pthread_rwlock_unlock(&client_lock);
        return -1;
    }
    
    free(client);
    hashmap_remove(client_map, username);
    
    pthread_rwlock_unlock(&client_lock);
    
    char msg[128];
    snprintf(msg, sizeof(msg), "Unregistered client: %s", username);
    log_info("CLIENT_MANAGER", msg);
    
    return 0;
}

int client_exists(const char *username) {
    if (!username) return 0;
    
    pthread_rwlock_rdlock(&client_lock);
    int exists = (hashmap_get(client_map, username) != NULL);
    pthread_rwlock_unlock(&client_lock);
    
    return exists;
}

const char* get_client_ip(const char *username) {
    if (!username) return NULL;
    
    pthread_rwlock_rdlock(&client_lock);
    ClientInfo *client = (ClientInfo*)hashmap_get(client_map, username);
    const char *ip = client ? client->ip_address : NULL;
    pthread_rwlock_unlock(&client_lock);
    
    return ip;
}

void update_client_activity(const char *username) {
    if (!username) return;
    
    pthread_rwlock_wrlock(&client_lock);
    ClientInfo *client = (ClientInfo*)hashmap_get(client_map, username);
    if (client) {
        client->connected_time = time(NULL);
    }
    pthread_rwlock_unlock(&client_lock);
}

char** get_all_usernames(uint32_t *count) {
    pthread_rwlock_rdlock(&client_lock);
    
    char **keys = hashmap_keys(client_map, count);
    pthread_rwlock_unlock(&client_lock);
    
    return keys;
}

void check_client_timeouts() {
    pthread_rwlock_wrlock(&client_lock);
    
    time_t current_time = time(NULL);
    uint32_t count;
    char **keys = hashmap_keys(client_map, &count);
    
    if (keys) {
        for (uint32_t i = 0; i < count; i++) {
            ClientInfo *client = (ClientInfo*)hashmap_get(client_map, keys[i]);
            if (client && ((uint64_t)(current_time - client->connected_time) > CLIENT_TIMEOUT_SECONDS)) {
                char msg[128];
                snprintf(msg, sizeof(msg), "Client timeout: %s (inactive for %ld seconds)",
                        client->username, (long)(current_time - client->connected_time));
                log_warn("CLIENT_MANAGER", msg);
                
                free(client);
                hashmap_remove(client_map, keys[i]);
            }
            free(keys[i]);
        }
        free(keys);
    }
    
    pthread_rwlock_unlock(&client_lock);
}
