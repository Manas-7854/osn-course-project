#ifndef NM_CACHE_H
#define NM_CACHE_H

#include "../common/common.h"

#define CACHE_SIZE 50

// Cache Entry for recent searches
typedef struct {
    char filename[MAX_FILENAME_LENGTH];
    int file_index;
    time_t last_accessed;
} CacheEntry;

// Cache statistics
typedef struct {
    int cache_hits;
    int trie_hits;
    int linear_searches;
} CacheStats;

// Function prototypes
void cache_init();
int cache_search(const char* filename);
void cache_add(const char* filename, int file_idx);
void cache_invalidate(const char* filename);
CacheStats cache_get_stats();
void cache_increment_trie_hits();
void cache_increment_linear_searches();

#endif // NM_CACHE_H
