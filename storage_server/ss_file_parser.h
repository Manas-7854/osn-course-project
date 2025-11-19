#ifndef SS_FILE_PARSER_H
#define SS_FILE_PARSER_H

#include "../common/common.h"

#define MAX_WORDS_PER_SENTENCE 1000

// Sentence structure
typedef struct {
    char** words;           // Array of word strings
    int word_count;         // Number of words
    char delimiter;         // '.', '!', or '?'
} Sentence;

// File content structure
typedef struct {
    Sentence* sentences;
    int sentence_count;
} FileContent;

// Function declarations
FileContent* parse_file_to_sentences(const char* filepath);
FileContent* create_empty_file_content();
int add_word_to_sentence(FileContent* content, int sentence_num, const char* word);
int add_sentence_to_content(FileContent* content, char delimiter);
int update_word_in_sentence(FileContent* content, int sentence_num, int word_index, const char* new_word);
int write_content_to_file(const char* filepath, FileContent* content);
void free_file_content(FileContent* content);
int count_sentences_in_file(const char* filepath);
char* get_sentence_as_string(FileContent* content, int sentence_num);

// Undo functionality
int save_backup_before_write(const char* filepath);
int restore_from_backup(const char* filepath);
int has_backup(const char* filepath);

// File statistics
int calculate_word_count(const char* filepath);
int calculate_char_count(const char* filepath);

#endif // SS_FILE_PARSER_H
