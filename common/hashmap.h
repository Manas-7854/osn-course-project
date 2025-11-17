#ifndef HASHMAP_H
#define HASHMAP_H

#include <stdint.h>
#include <pthread.h>

#define HASHMAP_SIZE 256

typedef struct HashNode {
    char key[256];
    void *value;
    struct HashNode *next;
} HashNode;

typedef struct {
    HashNode *buckets[HASHMAP_SIZE];
    uint32_t size;
    pthread_rwlock_t rwlock;
} HashMap;

// Initialize HashMap
// Returns: pointer to HashMap on success, NULL on failure
HashMap* hashmap_create();

// Destroy HashMap and free all memory
void hashmap_destroy(HashMap *map);

// Insert key-value pair (thread-safe)
// Returns: 0 on success, -1 on failure
int hashmap_put(HashMap *map, const char *key, void *value);

// Get value by key (thread-safe)
// Returns: value pointer on success, NULL if not found
void* hashmap_get(HashMap *map, const char *key);

// Remove key-value pair (thread-safe)
// Returns: 0 on success, -1 if not found
int hashmap_remove(HashMap *map, const char *key);

// Get all keys (thread-safe)
// Returns: array of key strings, caller must free
char** hashmap_keys(HashMap *map, uint32_t *count);

#endif
