#ifndef SS_LOCKS_H
#define SS_LOCKS_H

#include "../common/common.h"

#define MAX_SENTENCES_PER_FILE 10000
#define MAX_LOCKED_FILES 100
#define LOCK_TIMEOUT_SECONDS 300  // 5 minutes

// Sentence lock entry
typedef struct {
    char filename[MAX_FILENAME_LENGTH];
    int sentence_number;
    char locked_by[MAX_USERNAME_LENGTH];
    time_t lock_time;
    int is_locked;
} SentenceLock;

// File lock tracking
typedef struct {
    char filename[MAX_FILENAME_LENGTH];
    SentenceLock sentences[MAX_SENTENCES_PER_FILE];
    int sentence_count;
    pthread_mutex_t file_mutex;
} FileLockInfo;

// Global lock manager
extern FileLockInfo file_locks[MAX_LOCKED_FILES];
extern int file_lock_count;
extern pthread_mutex_t lock_manager_mutex;

// Function declarations
void init_lock_manager();
int acquire_sentence_lock(const char* filename, int sentence_num, const char* username);
int release_sentence_lock(const char* filename, int sentence_num, const char* username);
int is_sentence_locked(const char* filename, int sentence_num);
char* get_lock_owner(const char* filename, int sentence_num);
void cleanup_locks_for_file(const char* filename);
void cleanup_locks_for_user(const char* username);
void cleanup_expired_locks();

#endif // SS_LOCKS_H
