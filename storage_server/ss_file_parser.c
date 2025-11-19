#include "ss_file_parser.h"
#include <ctype.h>

// Helper function to check if a character is a sentence delimiter
static int is_delimiter(char c) {
    return (c == '.' || c == '!' || c == '?');
}

// Helper function to check if a character is whitespace
static int is_whitespace(char c) {
    return (c == ' ' || c == '\t' || c == '\n' || c == '\r');
}

/**
 * Parse file content into sentences and words
 * 
 * @param filepath   Path to the file to parse
 * @return FileContent structure containing parsed sentences, or NULL on error
 * 
 * This function reads a file and breaks it down into a structured format:
 * - Identifies sentences by delimiter characters (. ! ?)
 * - Separates each sentence into individual words
 * - Preserves delimiters for reconstruction
 * 
 * The parsed structure enables word-level editing while maintaining
 * sentence boundaries for the locking mechanism.
 */
FileContent* parse_file_to_sentences(const char* filepath) {
    FILE* file = fopen(filepath, "r");
    if (!file) return NULL;
    
    // Read entire file into memory
    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    fseek(file, 0, SEEK_SET);
    
    // Handle empty files - create empty content structure
    if (file_size <= 0) {
        fclose(file);
        return create_empty_file_content();
    }
    
    char* buffer = malloc(file_size + 1);
    if (!buffer) {
        fclose(file);
        return NULL;
    }
    
    size_t bytes_read = fread(buffer, 1, file_size, file);
    buffer[bytes_read] = '\0';
    fclose(file);
    
    FileContent* content = malloc(sizeof(FileContent));
    if (!content) {
        free(buffer);
        return NULL;
    }
    content->sentences = NULL;
    content->sentence_count = 0;
    
    // Count sentences by finding delimiters (. ! ?)
    int sentence_count = 0;
    for (size_t i = 0; i < bytes_read; i++) {
        if (is_delimiter(buffer[i])) {
            sentence_count++;
        }
    }
    
    // Handle file with no delimiters - treat as empty file
    if (sentence_count == 0) {
        free(buffer);
        free(content);
        return create_empty_file_content();
    }
    
    // Allocate sentence array
    content->sentences = malloc(sizeof(Sentence) * sentence_count);
    if (!content->sentences) {
        free(buffer);
        free(content);
        return NULL;
    }
    
    // Parse sentences and words
    char* current = buffer;
    int sent_idx = 0;
    
    while (*current && sent_idx < sentence_count) {
        // Skip leading whitespace
        while (*current && is_whitespace(*current)) {
            current++;
        }
        
        if (!*current) break;
        
        // Find sentence end
        char* sent_start = current;
        char* sent_end = current;
        char delimiter_char = '\0';
        
        while (*sent_end) {
            if (is_delimiter(*sent_end)) {
                delimiter_char = *sent_end;
                sent_end++;
                break;
            }
            sent_end++;
        }
        
        if (!delimiter_char) break;
        
        // Parse words in this sentence
        Sentence* sentence = &content->sentences[sent_idx];
        sentence->delimiter = delimiter_char;
        sentence->word_count = 0;
        sentence->words = malloc(sizeof(char*) * MAX_WORDS_PER_SENTENCE);
        
        if (!sentence->words) {
            // Cleanup and return NULL
            for (int i = 0; i < sent_idx; i++) {
                for (int j = 0; j < content->sentences[i].word_count; j++) {
                    free(content->sentences[i].words[j]);
                }
                free(content->sentences[i].words);
            }
            free(content->sentences);
            free(content);
            free(buffer);
            return NULL;
        }
        
        // Extract words
        char* word_start = sent_start;
        while (word_start < sent_end) {
            // Skip whitespace
            while (word_start < sent_end && is_whitespace(*word_start)) {
                word_start++;
            }
            
            if (word_start >= sent_end) break;
            
            // Skip standalone delimiters (delimiters that are not attached to words)
            if (is_delimiter(*word_start)) {
                word_start++;
                continue;
            }
            
            // Find word end (do NOT include delimiter in word)
            char* word_end = word_start;
            while (word_end < sent_end && !is_whitespace(*word_end) && !is_delimiter(*word_end)) {
                word_end++;
            }
            
            // Extract word (WITHOUT delimiter)
            int word_len = word_end - word_start;
            if (word_len > 0 && sentence->word_count < MAX_WORDS_PER_SENTENCE) {
                char* word = malloc(word_len + 1);
                if (word) {
                    strncpy(word, word_start, word_len);
                    word[word_len] = '\0';
                    sentence->words[sentence->word_count++] = word;
                }
            }
            
            // Skip any delimiters after the word
            while (word_end < sent_end && is_delimiter(*word_end)) {
                word_end++;
            }
            
            word_start = word_end;
        }
        
        sent_idx++;
        current = sent_end;
    }
    
    content->sentence_count = sent_idx;
    free(buffer);
    return content;
}

/**
 * Create an empty file content structure for writing to empty files
 * 
 * @return FileContent structure with one empty sentence, or NULL on error
 * 
 * This function creates a minimal file content structure with a single
 * empty sentence (sentence 0) that can be populated with words. This
 * enables writing to empty files by treating them as having one sentence
 * that users can populate word-by-word.
 */
FileContent* create_empty_file_content() {
    FileContent* content = malloc(sizeof(FileContent));
    if (!content) {
        return NULL;
    }
    
    // Allocate one sentence
    content->sentences = malloc(sizeof(Sentence));
    if (!content->sentences) {
        free(content);
        return NULL;
    }
    
    // Initialize the first sentence as empty
    content->sentences[0].words = malloc(sizeof(char*) * MAX_WORDS_PER_SENTENCE);
    if (!content->sentences[0].words) {
        free(content->sentences);
        free(content);
        return NULL;
    }
    
    content->sentences[0].word_count = 0;
    content->sentences[0].delimiter = '.';  // Default delimiter
    content->sentence_count = 1;
    
    return content;
}

/**
 * Add a word to a sentence (for empty file support)
 * 
 * @param content      The file content structure
 * @param sentence_num The sentence index (0-based)
 * @param word         The word to add
 * 
 * @return 0 on success, -1 on error
 * 
 * This function appends a word to the end of a sentence. It's used when
 * writing to empty files where words need to be added rather than replaced.
 * If the word index specified by the user doesn't exist yet, we append it.
 */
int add_word_to_sentence(FileContent* content, int sentence_num, const char* word) {
    if (!content || !word) {
        return -1;
    }
    
    if (sentence_num < 0 || sentence_num >= content->sentence_count) {
        return -1;
    }
    
    Sentence* sentence = &content->sentences[sentence_num];
    
    if (sentence->word_count >= MAX_WORDS_PER_SENTENCE) {
        return -1;  // Sentence full
    }
    
    // Truncate word if too long (safety feature)
    char truncated_word[257];
    strncpy(truncated_word, word, 256);
    truncated_word[256] = '\0';
    
    // Add the word
    sentence->words[sentence->word_count] = strdup(truncated_word);
    if (!sentence->words[sentence->word_count]) {
        return -1;
    }
    
    sentence->word_count++;
    return 0;
}

/**
 * Add a new sentence to file content
 * 
 * @param content   The parsed file content structure
 * @param delimiter The delimiter for the new sentence ('.', '!', or '?')
 * 
 * @return 0 on success, -1 on failure
 * 
 * This function adds a new empty sentence to the end of the file content.
 * The new sentence will have no words initially. Words can be added to it
 * using add_word_to_sentence() or update_word_in_sentence().
 * 
 * This is useful for dynamically growing files by adding new sentences
 * without manually editing the file outside the WRITE system.
 */
int add_sentence_to_content(FileContent* content, char delimiter) {
    // Validate input
    if (!content) {
        return -1;
    }
    
    // Validate delimiter
    if (delimiter != '.' && delimiter != '!' && delimiter != '?') {
        delimiter = '.';  // Default to period
    }
    
    // Reallocate sentences array to accommodate new sentence
    Sentence* new_sentences = realloc(content->sentences, 
                                     sizeof(Sentence) * (content->sentence_count + 1));
    if (!new_sentences) {
        return -1;  // Memory allocation failed
    }
    
    content->sentences = new_sentences;
    
    // Initialize the new sentence
    Sentence* new_sentence = &content->sentences[content->sentence_count];
    new_sentence->words = NULL;
    new_sentence->word_count = 0;
    new_sentence->delimiter = delimiter;
    
    content->sentence_count++;
    
    return 0;
}

/**
 * Update a specific word in a sentence
 * 
 * @param content      The parsed file content structure
 * @param sentence_num The sentence index (0-based)
 * @param word_index   The word index within the sentence (0-based)
 * @param new_word     The new word content to replace the existing word
 * 
 * @return 0 on success, -1 on invalid input
 * 
 * This function replaces a specific word in a sentence with new content.
 * The operation is performed in-memory and must be followed by
 * write_content_to_file() to persist changes to disk.
 * 
 * Words longer than 256 characters are automatically truncated to prevent
 * buffer overflow attacks and maintain system stability.
 */
int update_word_in_sentence(FileContent* content, int sentence_num, 
                            int word_index, const char* new_word) {
    // Validate content
    if (!content) {
        return -1;
    }
    
    // Validate sentence number
    if (sentence_num < 0 || sentence_num >= content->sentence_count) {
        return -1;
    }
    
    Sentence* sentence = &content->sentences[sentence_num];
    
    // Validate new word pointer (allow empty strings)
    if (!new_word) {
        return -1;
    }
    
    // Special handling for empty sentences (empty file support)
    // If the sentence has no words, we add words instead of replacing
    if (sentence->word_count == 0) {
        // For empty sentences, accept any word_index and just append
        return add_word_to_sentence(content, sentence_num, new_word);
    }
    
    // If word_index is beyond current word count, append the word
    if (word_index >= sentence->word_count) {
        // Fill gaps if necessary
        while (sentence->word_count <= word_index) {
            if (sentence->word_count == word_index) {
                return add_word_to_sentence(content, sentence_num, new_word);
            }
            // Add placeholder for missing indices
            if (add_word_to_sentence(content, sentence_num, "") != 0) {
                return -1;
            }
        }
        return 0;
    }
    
    // Validate word index for replacement
    if (word_index < 0) {
        return -1;
    }
    
    // Truncate very long words (max 256 characters including null terminator)
    char truncated_word[256];
    if (strlen(new_word) >= 256) {
        strncpy(truncated_word, new_word, 255);
        truncated_word[255] = '\0';
        new_word = truncated_word;
    }
    
    // Check if new word contains delimiter - might split sentence
    int has_delimiter = 0;
    for (int i = 0; new_word[i]; i++) {
        if (is_delimiter(new_word[i])) {
            has_delimiter = 1;
            break;
        }
    }
    
    if (has_delimiter) {
        // For MVP, we handle simple case where delimiter is at the end
        // More complex splitting logic can be added later
    }
    
    // Replace the word
    free(sentence->words[word_index]);
    sentence->words[word_index] = strdup(new_word);
    
    if (!sentence->words[word_index]) {
        return -1;
    }
    
    return 0;
}

/**
 * Write parsed content back to file
 * 
 * @param filepath   The path to write the content to
 * @param content    The FileContent structure to write
 * 
 * @return 0 on success, -1 on error
 * 
 * This function reconstructs the file from the parsed structure and writes
 * it back to disk. It uses an atomic write operation:
 * 1. Write to temporary file (.tmp extension)
 * 2. Rename temporary file to target file (atomic operation)
 * 
 * This ensures that the file is never in a partially written state,
 * preventing corruption even if the process crashes during writing.
 */
int write_content_to_file(const char* filepath, FileContent* content) {
    if (!content || !filepath) {
        return -1;
    }
    
    // Write to temporary file first for atomic operation
    char temp_path[MAX_PATH_LENGTH];
    snprintf(temp_path, sizeof(temp_path), "%s.tmp", filepath);
    
    FILE* file = fopen(temp_path, "w");
    if (!file) return -1;
    
    // Write sentences
    for (int i = 0; i < content->sentence_count; i++) {
        Sentence* sentence = &content->sentences[i];
        
        // Write words with spaces between them
        for (int j = 0; j < sentence->word_count; j++) {
            if (j > 0) {
                fprintf(file, " ");
            }
            fprintf(file, "%s", sentence->words[j]);
        }
        
        // Add delimiter at the end of sentence (if not already present in last word)
        if (sentence->word_count > 0) {
            int last_len = strlen(sentence->words[sentence->word_count - 1]);
            if (last_len == 0 || !is_delimiter(sentence->words[sentence->word_count - 1][last_len - 1])) {
                fprintf(file, "%c", sentence->delimiter);
            }
        } else {
            // Empty sentence, just write delimiter
            fprintf(file, "%c", sentence->delimiter);
        }
        
        // Add space between sentences (except last one)
        if (i < content->sentence_count - 1) {
            fprintf(file, " ");
        }
    }
    
    fclose(file);
    
    // Atomic rename
    if (rename(temp_path, filepath) != 0) {
        unlink(temp_path);
        return -1;
    }
    
    return 0;
}

// Free file content structure
void free_file_content(FileContent* content) {
    if (!content) return;
    
    for (int i = 0; i < content->sentence_count; i++) {
        for (int j = 0; j < content->sentences[i].word_count; j++) {
            free(content->sentences[i].words[j]);
        }
        free(content->sentences[i].words);
    }
    
    free(content->sentences);
    free(content);
}

// Count sentences in file (for validation)
int count_sentences_in_file(const char* filepath) {
    FILE* file = fopen(filepath, "r");
    if (!file) return -1;
    
    int count = 0;
    int ch;
    
    while ((ch = fgetc(file)) != EOF) {
        if (is_delimiter(ch)) {
            count++;
        }
    }
    
    fclose(file);
    return count;
}

// Get sentence as string
char* get_sentence_as_string(FileContent* content, int sentence_num) {
    if (!content || sentence_num < 0 || sentence_num >= content->sentence_count) {
        return NULL;
    }
    
    Sentence* sentence = &content->sentences[sentence_num];
    
    // Calculate total length needed
    int total_len = 0;
    for (int i = 0; i < sentence->word_count; i++) {
        total_len += strlen(sentence->words[i]);
        if (i > 0) total_len++; // Space between words
    }
    total_len += 2; // Delimiter and null terminator
    
    char* result = malloc(total_len);
    if (!result) return NULL;
    
    result[0] = '\0';
    for (int i = 0; i < sentence->word_count; i++) {
        if (i > 0) strcat(result, " ");
        strcat(result, sentence->words[i]);
    }
    
    // Add delimiter if not already present
    int len = strlen(result);
    if (len == 0 || !is_delimiter(result[len - 1])) {
        char delim_str[2] = {sentence->delimiter, '\0'};
        strcat(result, delim_str);
    }
    
    return result;
}

/**
 * Save a backup of the file before modifying it (for UNDO functionality)
 * 
 * @param filepath   Path to the file to backup
 * 
 * @return 0 on success, -1 on error
 * 
 * This function creates a backup copy of the file with a .backup extension.
 * Only one level of undo is maintained - each backup overwrites the previous one.
 */
int save_backup_before_write(const char* filepath) {
    if (!filepath) {
        return -1;
    }
    
    // Create backup filename
    char backup_path[MAX_PATH_LENGTH + 20];
    snprintf(backup_path, sizeof(backup_path), "%s.backup", filepath);
    
    // Open source file
    FILE* src = fopen(filepath, "r");
    if (!src) {
        // If file doesn't exist, create empty backup
        FILE* backup = fopen(backup_path, "w");
        if (backup) {
            fclose(backup);
            return 0;
        }
        return -1;
    }
    
    // Open backup file
    FILE* dst = fopen(backup_path, "w");
    if (!dst) {
        fclose(src);
        return -1;
    }
    
    // Copy content
    char buffer[4096];
    size_t bytes;
    while ((bytes = fread(buffer, 1, sizeof(buffer), src)) > 0) {
        if (fwrite(buffer, 1, bytes, dst) != bytes) {
            fclose(src);
            fclose(dst);
            return -1;
        }
    }
    
    fclose(src);
    fclose(dst);
    return 0;
}

/**
 * Restore file from backup (for UNDO functionality)
 * 
 * @param filepath   Path to the file to restore
 * 
 * @return 0 on success, -1 on error
 * 
 * This function restores the file from its .backup version.
 * After successful restore, the backup file is kept for potential redo.
 */
int restore_from_backup(const char* filepath) {
    if (!filepath) {
        return -1;
    }
    
    // Create backup filename
    char backup_path[MAX_PATH_LENGTH + 20];
    snprintf(backup_path, sizeof(backup_path), "%s.backup", filepath);
    
    // Check if backup exists
    FILE* backup = fopen(backup_path, "r");
    if (!backup) {
        return -1;  // No backup available
    }
    
    // Open destination file
    FILE* dst = fopen(filepath, "w");
    if (!dst) {
        fclose(backup);
        return -1;
    }
    
    // Copy content from backup to main file
    char buffer[4096];
    size_t bytes;
    while ((bytes = fread(buffer, 1, sizeof(buffer), backup)) > 0) {
        if (fwrite(buffer, 1, bytes, dst) != bytes) {
            fclose(backup);
            fclose(dst);
            return -1;
        }
    }
    
    fclose(backup);
    fclose(dst);
    return 0;
}

/**
 * Check if a backup exists for the file
 * 
 * @param filepath   Path to the file to check
 * 
 * @return 1 if backup exists, 0 otherwise
 */
int has_backup(const char* filepath) {
    if (!filepath) {
        return 0;
    }
    
    char backup_path[MAX_PATH_LENGTH + 20];
    snprintf(backup_path, sizeof(backup_path), "%s.backup", filepath);
    
    FILE* backup = fopen(backup_path, "r");
    if (backup) {
        fclose(backup);
        return 1;
    }
    return 0;
}

/**
 * Calculate the word count of a file
 * 
 * @param filepath   Path to the file
 * 
 * @return Number of words in the file, or -1 on error
 * 
 * Words are defined as sequences of non-whitespace characters separated by whitespace.
 */
int calculate_word_count(const char* filepath) {
    if (!filepath) {
        return -1;
    }
    
    FILE* file = fopen(filepath, "r");
    if (!file) {
        return -1;
    }
    
    int word_count = 0;
    int in_word = 0;
    int ch;
    
    while ((ch = fgetc(file)) != EOF) {
        // Skip delimiters - they're not counted as words
        if (is_delimiter(ch)) {
            in_word = 0;
            continue;
        }
        
        if (is_whitespace(ch)) {
            in_word = 0;
        } else {
            if (!in_word) {
                word_count++;
                in_word = 1;
            }
        }
    }
    
    fclose(file);
    return word_count;
}

/**
 * Calculate the character count of a file
 * 
 * @param filepath   Path to the file
 * 
 * @return Number of characters in the file (excluding delimiters and whitespace), or -1 on error
 * 
 * This counts only non-whitespace, non-delimiter characters.
 */
int calculate_char_count(const char* filepath) {
    if (!filepath) {
        return -1;
    }
    
    FILE* file = fopen(filepath, "r");
    if (!file) {
        return -1;
    }
    
    int char_count = 0;
    int ch;
    
    while ((ch = fgetc(file)) != EOF) {
        // Don't count whitespace or delimiters
        if (!is_whitespace(ch) && !is_delimiter(ch)) {
            char_count++;
        }
    }
    
    fclose(file);
    return char_count;
}
