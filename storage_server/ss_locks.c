#include "ss_locks.h"

// Global lock manager variables
FileLockInfo file_locks[MAX_LOCKED_FILES];
int file_lock_count = 0;
pthread_mutex_t lock_manager_mutex = PTHREAD_MUTEX_INITIALIZER;

/**
 * Initialize the lock manager
 * 
 * Sets up the global lock tracking structures for sentence-level locking.
 * Must be called once during storage server startup before any WRITE operations.
 * Thread-safe initialization using global mutex.
 */
void init_lock_manager() {
    pthread_mutex_lock(&lock_manager_mutex);
    
    // Initialize all file lock structures
    for (int i = 0; i < MAX_LOCKED_FILES; i++) {
        file_locks[i].filename[0] = '\0';
        file_locks[i].sentence_count = 0;
        pthread_mutex_init(&file_locks[i].file_mutex, NULL);
        
        // Initialize all sentence locks for this file
        for (int j = 0; j < MAX_SENTENCES_PER_FILE; j++) {
            file_locks[i].sentences[j].filename[0] = '\0';
            file_locks[i].sentences[j].sentence_number = -1;
            file_locks[i].sentences[j].locked_by[0] = '\0';
            file_locks[i].sentences[j].lock_time = 0;
            file_locks[i].sentences[j].is_locked = 0;
        }
    }
    
    file_lock_count = 0;
    pthread_mutex_unlock(&lock_manager_mutex);
}

// Find or create file lock info
static FileLockInfo* get_file_lock_info(const char* filename) {
    // First try to find existing
    for (int i = 0; i < file_lock_count; i++) {
        if (strcmp(file_locks[i].filename, filename) == 0) {
            return &file_locks[i];
        }
    }
    
    // Create new if space available
    if (file_lock_count < MAX_LOCKED_FILES) {
        FileLockInfo* info = &file_locks[file_lock_count];
        strncpy(info->filename, filename, MAX_FILENAME_LENGTH - 1);
        info->filename[MAX_FILENAME_LENGTH - 1] = '\0';
        file_lock_count++;
        return info;
    }
    
    return NULL;
}

/**
 * Acquire a lock on a sentence for editing
 * 
 * @param filename   The name of the file containing the sentence
 * @param sentence_num The sentence index (0-based)
 * @param username   The user requesting the lock
 * 
 * @return 0 on success, -1 on invalid input, -2 if locked by another user
 * 
 * This function implements sentence-level locking to enable concurrent editing
 * of different sentences. If the same user already holds the lock, the operation
 * succeeds and updates the lock timestamp (lock refresh).
 */
int acquire_sentence_lock(const char* filename, int sentence_num, const char* username) {
    pthread_mutex_lock(&lock_manager_mutex);
    
    // Get or create lock tracking structure for this file
    FileLockInfo* file_info = get_file_lock_info(filename);
    if (!file_info) {
        pthread_mutex_unlock(&lock_manager_mutex);
        return -1;  // No space for tracking
    }
    
    pthread_mutex_lock(&file_info->file_mutex);
    
    // Validate sentence number
    if (sentence_num < 0 || sentence_num >= MAX_SENTENCES_PER_FILE) {
        pthread_mutex_unlock(&file_info->file_mutex);
        pthread_mutex_unlock(&lock_manager_mutex);
        return -1;  // Invalid sentence number
    }
    
    SentenceLock* lock = &file_info->sentences[sentence_num];
    
    if (lock->is_locked) {
        // Check if same user - allow lock refresh
        if (strcmp(lock->locked_by, username) == 0) {
            // Same user already has lock, allow re-entry
            lock->lock_time = time(NULL);  // Update lock time
            pthread_mutex_unlock(&file_info->file_mutex);
            pthread_mutex_unlock(&lock_manager_mutex);
            return 0;
        } else {
            // Different user, lock denied
            pthread_mutex_unlock(&file_info->file_mutex);
            pthread_mutex_unlock(&lock_manager_mutex);
            return -2;  // Lock held by another user
        }
    }
    
    // Acquire lock - set all lock metadata
    lock->is_locked = 1;
    lock->sentence_number = sentence_num;
    strncpy(lock->filename, filename, MAX_FILENAME_LENGTH - 1);
    lock->filename[MAX_FILENAME_LENGTH - 1] = '\0';
    strncpy(lock->locked_by, username, MAX_USERNAME_LENGTH - 1);
    lock->locked_by[MAX_USERNAME_LENGTH - 1] = '\0';
    lock->lock_time = time(NULL);
    
    pthread_mutex_unlock(&file_info->file_mutex);
    pthread_mutex_unlock(&lock_manager_mutex);
    return 0;
}

/**
 * Release a lock on a sentence (ETIRW command)
 * 
 * @param filename   The name of the file containing the sentence
 * @param sentence_num The sentence index (0-based)
 * @param username   The user releasing the lock
 * 
 * @return 0 on success, -1 on invalid input, -2 if user doesn't own the lock
 * 
 * This function releases a previously acquired lock. Only the user who acquired
 * the lock can release it. If the lock is already released, returns success.
 */
int release_sentence_lock(const char* filename, int sentence_num, const char* username) {
    pthread_mutex_lock(&lock_manager_mutex);
    
    FileLockInfo* file_info = get_file_lock_info(filename);
    if (!file_info) {
        pthread_mutex_unlock(&lock_manager_mutex);
        return -1;
    }
    
    pthread_mutex_lock(&file_info->file_mutex);
    
    // Validate sentence number
    if (sentence_num < 0 || sentence_num >= MAX_SENTENCES_PER_FILE) {
        pthread_mutex_unlock(&file_info->file_mutex);
        pthread_mutex_unlock(&lock_manager_mutex);
        return -1;
    }
    
    SentenceLock* lock = &file_info->sentences[sentence_num];
    
    if (!lock->is_locked) {
        // Already unlocked - return success (idempotent operation)
        pthread_mutex_unlock(&file_info->file_mutex);
        pthread_mutex_unlock(&lock_manager_mutex);
        return 0;
    }
    
    // Verify ownership - only lock owner can release
    if (strcmp(lock->locked_by, username) != 0) {
        pthread_mutex_unlock(&file_info->file_mutex);
        pthread_mutex_unlock(&lock_manager_mutex);
        return -2;  // Not the lock owner
    }
    
    // Release lock - clear lock state
    lock->is_locked = 0;
    lock->locked_by[0] = '\0';
    
    pthread_mutex_unlock(&file_info->file_mutex);
    pthread_mutex_unlock(&lock_manager_mutex);
    return 0;
}

// Check if a sentence is locked
int is_sentence_locked(const char* filename, int sentence_num) {
    pthread_mutex_lock(&lock_manager_mutex);
    
    FileLockInfo* file_info = get_file_lock_info(filename);
    if (!file_info) {
        pthread_mutex_unlock(&lock_manager_mutex);
        return 0;  // Not tracked, assume unlocked
    }
    
    if (sentence_num < 0 || sentence_num >= MAX_SENTENCES_PER_FILE) {
        pthread_mutex_unlock(&lock_manager_mutex);
        return 0;
    }
    
    int locked = file_info->sentences[sentence_num].is_locked;
    
    pthread_mutex_unlock(&lock_manager_mutex);
    return locked;
}

// Get the owner of a sentence lock
char* get_lock_owner(const char* filename, int sentence_num) {
    pthread_mutex_lock(&lock_manager_mutex);
    
    FileLockInfo* file_info = get_file_lock_info(filename);
    if (!file_info) {
        pthread_mutex_unlock(&lock_manager_mutex);
        return NULL;
    }
    
    if (sentence_num < 0 || sentence_num >= MAX_SENTENCES_PER_FILE) {
        pthread_mutex_unlock(&lock_manager_mutex);
        return NULL;
    }
    
    SentenceLock* lock = &file_info->sentences[sentence_num];
    char* owner = NULL;
    
    if (lock->is_locked && lock->locked_by[0] != '\0') {
        owner = strdup(lock->locked_by);
    }
    
    pthread_mutex_unlock(&lock_manager_mutex);
    return owner;
}

// Clean up all locks for a file
void cleanup_locks_for_file(const char* filename) {
    pthread_mutex_lock(&lock_manager_mutex);
    
    for (int i = 0; i < file_lock_count; i++) {
        if (strcmp(file_locks[i].filename, filename) == 0) {
            pthread_mutex_lock(&file_locks[i].file_mutex);
            
            // Clear all sentence locks for this file
            for (int j = 0; j < MAX_SENTENCES_PER_FILE; j++) {
                file_locks[i].sentences[j].is_locked = 0;
                file_locks[i].sentences[j].locked_by[0] = '\0';
            }
            
            pthread_mutex_unlock(&file_locks[i].file_mutex);
            break;
        }
    }
    
    pthread_mutex_unlock(&lock_manager_mutex);
}

// Clean up all locks held by a user
void cleanup_locks_for_user(const char* username) {
    pthread_mutex_lock(&lock_manager_mutex);
    
    for (int i = 0; i < file_lock_count; i++) {
        pthread_mutex_lock(&file_locks[i].file_mutex);
        
        for (int j = 0; j < MAX_SENTENCES_PER_FILE; j++) {
            SentenceLock* lock = &file_locks[i].sentences[j];
            if (lock->is_locked && strcmp(lock->locked_by, username) == 0) {
                lock->is_locked = 0;
                lock->locked_by[0] = '\0';
            }
        }
        
        pthread_mutex_unlock(&file_locks[i].file_mutex);
    }
    
    pthread_mutex_unlock(&lock_manager_mutex);
}

/**
 * Clean up expired locks (locks held longer than LOCK_TIMEOUT_SECONDS)
 * 
 * This function is called periodically (every 60 seconds) by the cleanup thread
 * to automatically release locks that have exceeded the timeout period. This
 * prevents deadlocks when clients disconnect without releasing locks (ETIRW).
 * 
 * The timeout is set to 300 seconds (5 minutes) to give users enough time to
 * make edits while preventing indefinite lock holding.
 */
void cleanup_expired_locks() {
    time_t now = time(NULL);
    int cleaned_count = 0;
    
    pthread_mutex_lock(&lock_manager_mutex);
    
    // Scan all files and sentences for expired locks
    for (int i = 0; i < file_lock_count; i++) {
        pthread_mutex_lock(&file_locks[i].file_mutex);
        
        for (int j = 0; j < MAX_SENTENCES_PER_FILE; j++) {
            SentenceLock* lock = &file_locks[i].sentences[j];
            
            if (lock->is_locked) {
                // Check if lock has expired using difftime for accuracy
                if (difftime(now, lock->lock_time) >= LOCK_TIMEOUT_SECONDS) {
                    // Lock has expired, automatically release it
                    lock->is_locked = 0;
                    lock->locked_by[0] = '\0';
                    cleaned_count++;
                }
            }
        }
        
        pthread_mutex_unlock(&file_locks[i].file_mutex);
    }
    
    pthread_mutex_unlock(&lock_manager_mutex);
    
    // Log cleanup if any locks were released
    if (cleaned_count > 0) {
        char log_msg[256];
        snprintf(log_msg, sizeof(log_msg), 
                "Cleaned up %d expired lock(s) (timeout: %d seconds)", 
                cleaned_count, LOCK_TIMEOUT_SECONDS);
        log_message("LOCK_MANAGER", log_msg);
    }
}
