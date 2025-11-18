#include "nm_trie.h"

// Create a new Trie node
TrieNode* create_trie_node() {
    TrieNode* node = (TrieNode*)malloc(sizeof(TrieNode));
    if (node) {
        node->is_end = 0;
        node->file_index = -1;
        for (int i = 0; i < TRIE_CHILDREN; i++) {
            node->children[i] = NULL;
        }
    }
    return node;
}

// Insert a filename into the Trie
void trie_insert(TrieNode* root, const char* filename, int file_idx) {
    if (!root || !filename) return;
    
    TrieNode* current = root;
    
    for (int i = 0; filename[i] != '\0'; i++) {
        unsigned char ch = (unsigned char)filename[i];
        if (ch >= TRIE_CHILDREN) continue;  // Skip invalid characters
        
        if (!current->children[ch]) {
            current->children[ch] = create_trie_node();
            if (!current->children[ch]) return;  // Allocation failed
        }
        current = current->children[ch];
    }
    
    current->is_end = 1;
    current->file_index = file_idx;
}

// Search for a filename in the Trie (exact match)
int trie_search(TrieNode* root, const char* filename) {
    if (!root || !filename) return -1;
    
    TrieNode* current = root;
    
    for (int i = 0; filename[i] != '\0'; i++) {
        unsigned char ch = (unsigned char)filename[i];
        if (ch >= TRIE_CHILDREN) return -1;
        
        if (!current->children[ch]) {
            return -1;  // Character not found
        }
        current = current->children[ch];
    }
    
    if (current && current->is_end) {
        return current->file_index;
    }
    
    return -1;
}

// Delete a filename from the Trie (helper)
static int trie_delete_helper(TrieNode* node, const char* filename, int depth) {
    if (!node) return 0;
    
    // Base case: reached end of filename
    if (filename[depth] == '\0') {
        if (node->is_end) {
            node->is_end = 0;
            node->file_index = -1;
        }
        
        // Check if node has any children
        for (int i = 0; i < TRIE_CHILDREN; i++) {
            if (node->children[i]) return 0;  // Has children, don't delete
        }
        return 1;  // Can delete this node
    }
    
    unsigned char ch = (unsigned char)filename[depth];
    if (ch >= TRIE_CHILDREN) return 0;
    
    if (trie_delete_helper(node->children[ch], filename, depth + 1)) {
        free(node->children[ch]);
        node->children[ch] = NULL;
        
        // Check if this node can be deleted
        if (!node->is_end) {
            for (int i = 0; i < TRIE_CHILDREN; i++) {
                if (node->children[i]) return 0;
            }
            return 1;
        }
    }
    
    return 0;
}

// Delete a filename from the Trie
void trie_delete(TrieNode* root, const char* filename) {
    if (root && filename) {
        trie_delete_helper(root, filename, 0);
    }
}

// Free entire Trie
void free_trie(TrieNode* node) {
    if (!node) return;
    
    for (int i = 0; i < TRIE_CHILDREN; i++) {
        if (node->children[i]) {
            free_trie(node->children[i]);
        }
    }
    free(node);
}
