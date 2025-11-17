#include "hashmap.h"
#include <stdlib.h>
#include <string.h>

static uint32_t hash_function(const char *key) {
    uint32_t hash = 5381;
    int c;
    while ((c = *key++))
        hash = ((hash << 5) + hash) + c;
    return hash % HASHMAP_SIZE;
}

HashMap* hashmap_create() {
    HashMap *map = malloc(sizeof(HashMap));
    if (!map) return NULL;
    
    memset(map->buckets, 0, sizeof(map->buckets));
    map->size = 0;
    pthread_rwlock_init(&map->rwlock, NULL);
    return map;
}

void hashmap_destroy(HashMap *map) {
    if (!map) return;
    
    pthread_rwlock_wrlock(&map->rwlock);
    for (int i = 0; i < HASHMAP_SIZE; i++) {
        HashNode *node = map->buckets[i];
        while (node) {
            HashNode *temp = node;
            node = node->next;
            free(temp);
        }
    }
    pthread_rwlock_unlock(&map->rwlock);
    pthread_rwlock_destroy(&map->rwlock);
    free(map);
}

int hashmap_put(HashMap *map, const char *key, void *value) {
    if (!map || !key) return -1;
    
    uint32_t index = hash_function(key);
    
    pthread_rwlock_wrlock(&map->rwlock);
    
    HashNode *node = map->buckets[index];
    while (node) {
        if (strcmp(node->key, key) == 0) {
            node->value = value;
            pthread_rwlock_unlock(&map->rwlock);
            return 0;
        }
        node = node->next;
    }
    
    HashNode *new_node = malloc(sizeof(HashNode));
    if (!new_node) {
        pthread_rwlock_unlock(&map->rwlock);
        return -1;
    }
    
    strncpy(new_node->key, key, sizeof(new_node->key) - 1);
    new_node->value = value;
    new_node->next = map->buckets[index];
    map->buckets[index] = new_node;
    map->size++;
    
    pthread_rwlock_unlock(&map->rwlock);
    return 0;
}

void* hashmap_get(HashMap *map, const char *key) {
    if (!map || !key) return NULL;
    
    uint32_t index = hash_function(key);
    
    pthread_rwlock_rdlock(&map->rwlock);
    
    HashNode *node = map->buckets[index];
    while (node) {
        if (strcmp(node->key, key) == 0) {
            void *value = node->value;
            pthread_rwlock_unlock(&map->rwlock);
            return value;
        }
        node = node->next;
    }
    
    pthread_rwlock_unlock(&map->rwlock);
    return NULL;
}

int hashmap_remove(HashMap *map, const char *key) {
    if (!map || !key) return -1;
    
    uint32_t index = hash_function(key);
    
    pthread_rwlock_wrlock(&map->rwlock);
    
    HashNode *node = map->buckets[index];
    HashNode *prev = NULL;
    
    while (node) {
        if (strcmp(node->key, key) == 0) {
            if (prev) {
                prev->next = node->next;
            } else {
                map->buckets[index] = node->next;
            }
            free(node);
            map->size--;
            pthread_rwlock_unlock(&map->rwlock);
            return 0;
        }
        prev = node;
        node = node->next;
    }
    
    pthread_rwlock_unlock(&map->rwlock);
    return -1;
}

char** hashmap_keys(HashMap *map, uint32_t *count) {
    if (!map || !count) return NULL;
    
    pthread_rwlock_rdlock(&map->rwlock);
    
    char **keys = malloc(sizeof(char*) * map->size);
    if (!keys) {
        pthread_rwlock_unlock(&map->rwlock);
        return NULL;
    }
    
    uint32_t idx = 0;
    for (int i = 0; i < HASHMAP_SIZE; i++) {
        HashNode *node = map->buckets[i];
        while (node) {
            keys[idx] = strdup(node->key);
            idx++;
            node = node->next;
        }
    }
    
    *count = map->size;
    pthread_rwlock_unlock(&map->rwlock);
    return keys;
}
