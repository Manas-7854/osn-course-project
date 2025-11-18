#include "nm_cache.h"

// Global cache data
static CacheEntry search_cache[CACHE_SIZE];
static int cache_count = 0;
static CacheStats stats = {0, 0, 0};

// Initialize cache
void cache_init() {
    cache_count = 0;
    stats.cache_hits = 0;
    stats.trie_hits = 0;
    stats.linear_searches = 0;
}

// Search in cache
int cache_search(const char* filename) {
    for (int i = 0; i < cache_count; i++) {
        if (strcmp(search_cache[i].filename, filename) == 0) {
            search_cache[i].last_accessed = time(NULL);
            stats.cache_hits++;
            return search_cache[i].file_index;
        }
    }
    return -1;
}

// Add to cache (LRU eviction)
void cache_add(const char* filename, int file_idx) {
    // Check if already in cache
    for (int i = 0; i < cache_count; i++) {
        if (strcmp(search_cache[i].filename, filename) == 0) {
            search_cache[i].file_index = file_idx;
            search_cache[i].last_accessed = time(NULL);
            return;
        }
    }
    
    // Add new entry
    if (cache_count < CACHE_SIZE) {
        strncpy(search_cache[cache_count].filename, filename, MAX_FILENAME_LENGTH - 1);
        search_cache[cache_count].file_index = file_idx;
        search_cache[cache_count].last_accessed = time(NULL);
        cache_count++;
    } else {
        // Evict least recently used entry
        int lru_idx = 0;
        time_t oldest_time = search_cache[0].last_accessed;
        
        for (int i = 1; i < CACHE_SIZE; i++) {
            if (search_cache[i].last_accessed < oldest_time) {
                oldest_time = search_cache[i].last_accessed;
                lru_idx = i;
            }
        }
        
        // Replace LRU entry
        strncpy(search_cache[lru_idx].filename, filename, MAX_FILENAME_LENGTH - 1);
        search_cache[lru_idx].file_index = file_idx;
        search_cache[lru_idx].last_accessed = time(NULL);
    }
}

// Invalidate cache entry
void cache_invalidate(const char* filename) {
    for (int i = 0; i < cache_count; i++) {
        if (strcmp(search_cache[i].filename, filename) == 0) {
            // Shift remaining entries
            for (int j = i; j < cache_count - 1; j++) {
                search_cache[j] = search_cache[j + 1];
            }
            cache_count--;
            break;
        }
    }
}

// Get cache statistics
CacheStats cache_get_stats() {
    return stats;
}

// Increment trie hit counter
void cache_increment_trie_hits() {
    stats.trie_hits++;
}

// Increment linear search counter
void cache_increment_linear_searches() {
    stats.linear_searches++;
}
