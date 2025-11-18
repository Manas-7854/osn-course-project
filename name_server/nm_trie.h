#ifndef NM_TRIE_H
#define NM_TRIE_H

#include "../common/common.h"

#define TRIE_CHILDREN 128  // ASCII characters

// Trie Node Structure for efficient file search
typedef struct TrieNode {
    struct TrieNode* children[TRIE_CHILDREN];
    int file_index;  // Index in files array, -1 if not a complete filename
    int is_end;      // 1 if this marks end of a filename
} TrieNode;

// Function prototypes
TrieNode* create_trie_node();
void trie_insert(TrieNode* root, const char* filename, int file_idx);
int trie_search(TrieNode* root, const char* filename);
void trie_delete(TrieNode* root, const char* filename);
void free_trie(TrieNode* node);

#endif // NM_TRIE_H
