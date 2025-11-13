# Docs++ System Design Document

**Project:** Distributed Document System (Docs++)  
**Team Members:** Aviral & Manas  
**Date:** November 12, 2025  
**Version:** 1.0

---

## Table of Contents
1. [System Overview](#system-overview)
2. [Architecture Design](#architecture-design)
3. [Communication Protocols](#communication-protocols)
4. [Data Structures](#data-structures)
5. [Error Codes](#error-codes)
6. [Message Formats](#message-formats)
7. [Network Configuration](#network-configuration)
8. [Concurrency & Synchronization](#concurrency--synchronization)

---

## 1. System Overview

### Components
- **Name Server (NM)**: Single instance, central coordinator
- **Storage Servers (SS)**: Multiple instances, file storage and operations
- **User Clients**: Multiple concurrent instances, user interface

### Communication Paths
1. **Client ↔ NM**: All operations start here, NM routes or handles requests
2. **NM ↔ SS**: Registration, file operations, metadata queries
3. **Client ↔ SS**: Direct communication for READ, WRITE, STREAM operations

---

## 2. Architecture Design

### System Flow Diagram
```
┌─────────────┐          ┌─────────────┐          ┌─────────────┐
│   Client 1  │          │   Client 2  │          │   Client N  │
└──────┬──────┘          └──────┬──────┘          └──────┬──────┘
       │                        │                        │
       └────────────────────────┼────────────────────────┘
                                │
                                │ (All requests)
                                ▼
                        ┌───────────────┐
                        │  Name Server  │
                        │     (NM)      │
                        └───────┬───────┘
                                │
                ┌───────────────┼───────────────┐
                │               │               │
                ▼               ▼               ▼
        ┌──────────────┐ ┌──────────────┐ ┌──────────────┐
        │   Storage    │ │   Storage    │ │   Storage    │
        │   Server 1   │ │   Server 2   │ │   Server N   │
        └──────────────┘ └──────────────┘ └──────────────┘
                ▲               ▲               ▲
                │               │               │
                └───────────────┼───────────────┘
                                │
                        (Direct for READ/WRITE/STREAM)
                                │
                        ┌───────┴───────┐
                        │    Clients    │
                        └───────────────┘
```

---

## 3. Communication Protocols

### 3.1 Message Format Structure

All messages follow a common header format for consistency:

```c
typedef struct {
    uint32_t magic_number;      // 0xDOC5 (magic identifier)
    uint16_t version;            // Protocol version (1.0 = 0x0100)
    uint16_t message_type;       // Type of message (enum)
    uint32_t sequence_id;        // For tracking request-response pairs
    uint32_t payload_length;     // Length of payload in bytes
    uint32_t checksum;           // CRC32 checksum for integrity
    char sender_id[64];          // Sender identifier (username/server_id)
    uint64_t timestamp;          // Unix timestamp in milliseconds
} MessageHeader;
```

### 3.2 Message Types Enumeration

```c
typedef enum {
    // Client -> NM Messages (100-199)
    MSG_CLIENT_REGISTER = 100,
    MSG_CLIENT_VIEW = 101,
    MSG_CLIENT_CREATE = 102,
    MSG_CLIENT_DELETE = 103,
    MSG_CLIENT_INFO = 104,
    MSG_CLIENT_LIST_USERS = 105,
    MSG_CLIENT_ADDACCESS = 106,
    MSG_CLIENT_REMACCESS = 107,
    MSG_CLIENT_EXEC = 108,
    MSG_CLIENT_GET_SS_ADDRESS = 109,  // For READ/WRITE/STREAM
    
    // NM -> Client Messages (200-299)
    MSG_NM_RESPONSE = 200,
    MSG_NM_SS_ADDRESS = 201,
    MSG_NM_FILE_LIST = 202,
    MSG_NM_USER_LIST = 203,
    MSG_NM_FILE_INFO = 204,
    MSG_NM_EXEC_OUTPUT = 205,
    
    // SS -> NM Messages (300-399)
    MSG_SS_REGISTER = 300,
    MSG_SS_HEARTBEAT = 301,
    MSG_SS_FILE_CREATED = 302,
    MSG_SS_FILE_DELETED = 303,
    MSG_SS_METADATA_UPDATE = 304,
    MSG_SS_ACK = 305,
    MSG_SS_FILE_CONTENT = 306,
    
    // NM -> SS Messages (400-499)
    MSG_NM_CREATE_FILE = 400,
    MSG_NM_DELETE_FILE = 401,
    MSG_NM_GET_METADATA = 402,
    MSG_NM_GET_FILE_CONTENT = 403,
    MSG_NM_ACK = 404,
    
    // Client -> SS Messages (500-599)
    MSG_CLIENT_READ = 500,
    MSG_CLIENT_WRITE = 501,
    MSG_CLIENT_WRITE_WORD = 502,
    MSG_CLIENT_WRITE_END = 503,
    MSG_CLIENT_STREAM = 504,
    MSG_CLIENT_UNDO = 505,
    
    // SS -> Client Messages (600-699)
    MSG_SS_READ_RESPONSE = 600,
    MSG_SS_WRITE_ACK = 601,
    MSG_SS_STREAM_WORD = 602,
    MSG_SS_STREAM_END = 603,
    MSG_SS_UNDO_ACK = 604,
    MSG_SS_ERROR = 605,
    
    // Error Messages (700-799)
    MSG_ERROR = 700,
    
    // General Purpose (800-899)
    MSG_HEARTBEAT = 800,
    MSG_ACK = 801,
    MSG_NACK = 802,
    MSG_DISCONNECT = 803
} MessageType;
```

---

## 4. Data Structures

### 4.1 File Metadata Structure

```c
typedef struct {
    char filename[256];              // Full path including filename
    char owner[64];                  // Username of file owner
    uint64_t created_time;           // Unix timestamp (ms)
    uint64_t last_modified_time;     // Unix timestamp (ms)
    uint64_t last_accessed_time;     // Unix timestamp (ms)
    char last_accessed_by[64];       // Username
    size_t file_size;                // Size in bytes
    uint32_t word_count;             // Total words in file
    uint32_t char_count;             // Total characters
    uint32_t sentence_count;         // Total sentences
    char storage_server_id[64];      // Primary SS hosting the file
    uint8_t is_locked;               // 0 = unlocked, 1 = locked
    uint32_t locked_sentence_index;  // Which sentence is locked (-1 if none)
    char locked_by[64];              // Username holding lock
} FileMetadata;
```

### 4.2 Access Control List (ACL) Structure

```c
typedef enum {
    ACCESS_NONE = 0,
    ACCESS_READ = 1,
    ACCESS_WRITE = 2,
    ACCESS_READ_WRITE = 3
} AccessLevel;

typedef struct {
    char username[64];
    AccessLevel access_level;
} UserAccess;

typedef struct {
    char filename[256];
    char owner[64];                  // Owner always has RW access
    UserAccess *access_list;         // Dynamic array of user access
    uint32_t access_count;           // Number of users with access
    uint32_t access_capacity;        // Allocated capacity
} FileACL;
```

### 4.3 Storage Server Information Structure

```c
typedef struct {
    char server_id[64];              // Unique identifier (e.g., "SS1")
    char ip_address[46];             // IPv4 or IPv6 address
    uint16_t nm_port;                // Port for NM communication
    uint16_t client_port;            // Port for client communication
    uint64_t last_heartbeat;         // Last heartbeat timestamp
    uint8_t is_active;               // 1 = active, 0 = inactive/failed
    char **file_list;                // Array of filenames hosted
    uint32_t file_count;             // Number of files
    uint32_t file_capacity;          // Allocated capacity
    uint64_t storage_used;           // Bytes used
    uint64_t storage_total;          // Total capacity (bytes)
} StorageServerInfo;
```

### 4.4 Client Information Structure

```c
typedef struct {
    char username[64];               // Client username
    char client_id[64];              // Unique client ID (generated)
    char ip_address[46];             // Client IP address
    uint16_t nm_port;                // Port for NM communication
    uint16_t ss_port;                // Port for SS communication
    uint64_t connected_time;         // Connection timestamp
    uint8_t is_authenticated;        // 1 = authenticated, 0 = not
    uint32_t active_operations;      // Count of ongoing operations
} ClientInfo;
```

### 4.5 Sentence Lock Structure

```c
typedef struct {
    char filename[256];
    uint32_t sentence_index;
    char locked_by[64];              // Username holding the lock
    uint64_t lock_time;              // When lock was acquired
    pthread_mutex_t mutex;           // Mutex for this sentence
} SentenceLock;

typedef struct {
    char filename[256];
    SentenceLock *locks;             // Array of sentence locks
    uint32_t sentence_count;         // Total sentences in file
    pthread_rwlock_t file_rwlock;    // Read-write lock for file
} FileLockInfo;
```

### 4.6 LRU Cache Node (for efficient search)

```c
typedef struct CacheNode {
    char key[256];                   // Search key (filename)
    void *data;                      // Cached data (FileMetadata or SS info)
    struct CacheNode *prev;
    struct CacheNode *next;
    uint64_t access_time;            // For LRU tracking
} CacheNode;

typedef struct {
    CacheNode *head;
    CacheNode *tail;
    uint32_t capacity;
    uint32_t size;
    pthread_mutex_t cache_mutex;
    // HashMap for O(1) lookup (implemented separately)
} LRUCache;
```

### 4.7 Undo History Structure

```c
typedef struct {
    char filename[256];
    char *previous_content;          // Complete file content before last write
    uint64_t backup_time;            // When backup was created
    char modified_by[64];            // User who made the change
    size_t content_length;           // Length of previous content
} UndoHistory;
```

### 4.8 HashMap Structure (for efficient file lookup)

```c
#define HASHMAP_SIZE 1024

typedef struct HashNode {
    char key[256];                   // Filename or username
    void *value;                     // Pointer to data
    struct HashNode *next;           // For collision chaining
} HashNode;

typedef struct {
    HashNode *buckets[HASHMAP_SIZE];
    uint32_t size;
    pthread_rwlock_t rwlock;         // For thread-safe access
} HashMap;
```

### 4.9 Trie Structure (for prefix-based file search)

```c
#define TRIE_CHAR_SIZE 128           // ASCII characters

typedef struct TrieNode {
    struct TrieNode *children[TRIE_CHAR_SIZE];
    uint8_t is_end_of_word;
    void *data;                      // Pointer to FileMetadata
    char filename[256];              // Store full filename at leaf
} TrieNode;

typedef struct {
    TrieNode *root;
    pthread_rwlock_t rwlock;
} Trie;
```

---

## 5. Error Codes

### Universal Error Code System

```c
typedef enum {
    // Success Codes (0-99)
    SUCCESS = 0,
    SUCCESS_FILE_CREATED = 1,
    SUCCESS_FILE_DELETED = 2,
    SUCCESS_ACCESS_GRANTED = 3,
    SUCCESS_ACCESS_REVOKED = 4,
    SUCCESS_WRITE_COMPLETE = 5,
    SUCCESS_UNDO_COMPLETE = 6,
    
    // Client Errors (100-199)
    ERR_INVALID_COMMAND = 100,
    ERR_INVALID_USERNAME = 101,
    ERR_MISSING_ARGUMENT = 102,
    ERR_CONNECTION_FAILED = 103,
    ERR_CONNECTION_LOST = 104,
    ERR_TIMEOUT = 105,
    ERR_INVALID_FORMAT = 106,
    
    // Authentication & Authorization Errors (200-299)
    ERR_UNAUTHORIZED = 200,
    ERR_NO_READ_ACCESS = 201,
    ERR_NO_WRITE_ACCESS = 202,
    ERR_NOT_OWNER = 203,
    ERR_USER_NOT_FOUND = 204,
    ERR_ALREADY_AUTHENTICATED = 205,
    
    // File Errors (300-399)
    ERR_FILE_NOT_FOUND = 300,
    ERR_FILE_ALREADY_EXISTS = 301,
    ERR_FILE_LOCKED = 302,
    ERR_FILE_CORRUPT = 303,
    ERR_FILE_TOO_LARGE = 304,
    ERR_INVALID_FILENAME = 305,
    ERR_FILE_OPEN_FAILED = 306,
    ERR_FILE_READ_FAILED = 307,
    ERR_FILE_WRITE_FAILED = 308,
    ERR_FILE_DELETE_FAILED = 309,
    
    // Write Operation Errors (400-499)
    ERR_SENTENCE_LOCKED = 400,
    ERR_SENTENCE_INDEX_OUT_OF_RANGE = 401,
    ERR_WORD_INDEX_OUT_OF_RANGE = 402,
    ERR_INVALID_SENTENCE_INDEX = 403,
    ERR_INVALID_WORD_INDEX = 404,
    ERR_WRITE_IN_PROGRESS = 405,
    ERR_NO_WRITE_SESSION = 406,
    
    // Server Errors (500-599)
    ERR_SS_NOT_AVAILABLE = 500,
    ERR_SS_CONNECTION_FAILED = 501,
    ERR_SS_DISCONNECTED = 502,
    ERR_SS_FULL = 503,
    ERR_NM_UNAVAILABLE = 504,
    ERR_NM_INTERNAL_ERROR = 505,
    ERR_SS_INTERNAL_ERROR = 506,
    
    // Concurrency Errors (600-699)
    ERR_LOCK_ACQUISITION_FAILED = 600,
    ERR_LOCK_TIMEOUT = 601,
    ERR_DEADLOCK_DETECTED = 602,
    ERR_RESOURCE_BUSY = 603,
    
    // Undo Errors (700-799)
    ERR_NO_UNDO_AVAILABLE = 700,
    ERR_UNDO_FAILED = 701,
    
    // System Errors (800-899)
    ERR_OUT_OF_MEMORY = 800,
    ERR_SYSTEM_OVERLOAD = 801,
    ERR_INVALID_STATE = 802,
    ERR_PROTOCOL_VIOLATION = 803,
    ERR_CHECKSUM_MISMATCH = 804,
    
    // Generic Errors (900-999)
    ERR_UNKNOWN = 900,
    ERR_NOT_IMPLEMENTED = 901,
    ERR_INTERNAL_ERROR = 902
} ErrorCode;
```

### Error Message Strings

```c
const char* get_error_message(ErrorCode code) {
    switch(code) {
        case SUCCESS: return "Operation completed successfully";
        case SUCCESS_FILE_CREATED: return "File created successfully";
        case SUCCESS_FILE_DELETED: return "File deleted successfully";
        case ERR_UNAUTHORIZED: return "Unauthorized: You don't have permission";
        case ERR_FILE_NOT_FOUND: return "File not found";
        case ERR_FILE_ALREADY_EXISTS: return "File already exists";
        case ERR_SENTENCE_LOCKED: return "Sentence is locked by another user";
        case ERR_SENTENCE_INDEX_OUT_OF_RANGE: return "Sentence index out of range";
        case ERR_WORD_INDEX_OUT_OF_RANGE: return "Word index out of range";
        case ERR_NO_WRITE_ACCESS: return "No write access to file";
        case ERR_SS_NOT_AVAILABLE: return "Storage server not available";
        case ERR_NO_UNDO_AVAILABLE: return "No undo history available";
        // Add all other error messages...
        default: return "Unknown error";
    }
}
```

---

## 6. Message Formats

### 6.1 Client → NM Messages

#### 6.1.1 Client Registration
```c
typedef struct {
    MessageHeader header;
    char username[64];
    char ip_address[46];
    uint16_t nm_port;
    uint16_t ss_port;
} ClientRegisterMsg;
```

#### 6.1.2 VIEW Command
```c
typedef struct {
    MessageHeader header;
    uint8_t show_all;         // -a flag
    uint8_t show_details;     // -l flag
} ViewCommandMsg;
```

#### 6.1.3 CREATE Command
```c
typedef struct {
    MessageHeader header;
    char filename[256];
} CreateFileMsg;
```

#### 6.1.4 DELETE Command
```c
typedef struct {
    MessageHeader header;
    char filename[256];
} DeleteFileMsg;
```

#### 6.1.5 INFO Command
```c
typedef struct {
    MessageHeader header;
    char filename[256];
} InfoCommandMsg;
```

#### 6.1.6 Access Control Commands
```c
typedef struct {
    MessageHeader header;
    char filename[256];
    char target_username[64];
    uint8_t access_type;      // 1 = Read, 2 = Write, 0 = Remove
} AccessControlMsg;
```

#### 6.1.7 Get SS Address (for READ/WRITE/STREAM)
```c
typedef struct {
    MessageHeader header;
    char filename[256];
    uint8_t operation_type;   // 1 = READ, 2 = WRITE, 3 = STREAM
} GetSSAddressMsg;
```

#### 6.1.8 EXEC Command
```c
typedef struct {
    MessageHeader header;
    char filename[256];
} ExecCommandMsg;
```

### 6.2 NM → Client Messages

#### 6.2.1 Generic Response
```c
typedef struct {
    MessageHeader header;
    ErrorCode status;
    char message[512];
    uint32_t data_length;
    char data[];              // Variable length data
} NMResponseMsg;
```

#### 6.2.2 SS Address Response
```c
typedef struct {
    MessageHeader header;
    ErrorCode status;
    char ss_ip[46];
    uint16_t ss_port;
    char server_id[64];
} SSAddressMsg;
```

#### 6.2.3 File List Response
```c
typedef struct {
    MessageHeader header;
    ErrorCode status;
    uint32_t file_count;
    FileMetadata files[];     // Variable length array
} FileListMsg;
```

#### 6.2.4 User List Response
```c
typedef struct {
    MessageHeader header;
    ErrorCode status;
    uint32_t user_count;
    char usernames[][64];     // Variable length array
} UserListMsg;
```

### 6.3 SS → NM Messages

#### 6.3.1 SS Registration
```c
typedef struct {
    MessageHeader header;
    char server_id[64];
    char ip_address[46];
    uint16_t nm_port;
    uint16_t client_port;
    uint32_t file_count;
    uint64_t storage_total;
    uint64_t storage_used;
    char file_list[];         // Variable length, newline-separated
} SSRegisterMsg;
```

#### 6.3.2 Heartbeat
```c
typedef struct {
    MessageHeader header;
    char server_id[64];
    uint8_t status;           // 0 = healthy, 1 = degraded
    uint32_t active_connections;
    uint64_t storage_used;
} HeartbeatMsg;
```

#### 6.3.3 File Operation Acknowledgment
```c
typedef struct {
    MessageHeader header;
    char filename[256];
    ErrorCode status;
    char message[256];
    FileMetadata metadata;    // Updated metadata
} SSAckMsg;
```

#### 6.3.4 File Content Response
```c
typedef struct {
    MessageHeader header;
    char filename[256];
    uint32_t content_length;
    char content[];           // Variable length
} FileContentMsg;
```

### 6.4 NM → SS Messages

#### 6.4.1 Create File Command
```c
typedef struct {
    MessageHeader header;
    char filename[256];
    char owner[64];
    uint64_t created_time;
} CreateFileCommandMsg;
```

#### 6.4.2 Delete File Command
```c
typedef struct {
    MessageHeader header;
    char filename[256];
    char requester[64];
} DeleteFileCommandMsg;
```

#### 6.4.3 Get Metadata Command
```c
typedef struct {
    MessageHeader header;
    char filename[256];
} GetMetadataMsg;
```

#### 6.4.4 Get File Content Command
```c
typedef struct {
    MessageHeader header;
    char filename[256];
    char requester[64];
} GetFileContentMsg;
```

### 6.5 Client → SS Messages

#### 6.5.1 READ Request
```c
typedef struct {
    MessageHeader header;
    char filename[256];
    char username[64];
} ReadRequestMsg;
```

#### 6.5.2 WRITE Session Start
```c
typedef struct {
    MessageHeader header;
    char filename[256];
    char username[64];
    uint32_t sentence_index;
} WriteStartMsg;
```

#### 6.5.3 WRITE Word Update
```c
typedef struct {
    MessageHeader header;
    uint32_t word_index;
    char content[512];        // Word/phrase to insert
} WriteWordMsg;
```

#### 6.5.4 WRITE Session End (ETIRW)
```c
typedef struct {
    MessageHeader header;
    uint8_t commit;           // 1 = commit, 0 = abort
} WriteEndMsg;
```

#### 6.5.5 STREAM Request
```c
typedef struct {
    MessageHeader header;
    char filename[256];
    char username[64];
} StreamRequestMsg;
```

#### 6.5.6 UNDO Request
```c
typedef struct {
    MessageHeader header;
    char filename[256];
    char username[64];
} UndoRequestMsg;
```

### 6.6 SS → Client Messages

#### 6.6.1 READ Response
```c
typedef struct {
    MessageHeader header;
    ErrorCode status;
    uint32_t content_length;
    char content[];           // Variable length file content
} ReadResponseMsg;
```

#### 6.6.2 WRITE Acknowledgment
```c
typedef struct {
    MessageHeader header;
    ErrorCode status;
    char message[256];
    uint32_t new_sentence_count;  // Updated after write
} WriteAckMsg;
```

#### 6.6.3 STREAM Word Packet
```c
typedef struct {
    MessageHeader header;
    char word[256];
    uint8_t is_last;          // 1 if last word, 0 otherwise
} StreamWordMsg;
```

#### 6.6.4 Error Response
```c
typedef struct {
    MessageHeader header;
    ErrorCode error_code;
    char error_message[512];
    char details[1024];       // Additional context
} ErrorMsg;
```

---

## 7. Network Configuration

### 7.1 Port Allocation Strategy

```c
// Default ports (can be configured via command-line or config file)
#define DEFAULT_NM_PORT 8000
#define DEFAULT_NM_SS_PORT 8001
#define DEFAULT_SS_CLIENT_PORT_BASE 9000  // SS1: 9000, SS2: 9001, etc.
#define DEFAULT_SS_NM_PORT_BASE 9100      // SS1: 9100, SS2: 9101, etc.
```

### 7.2 Connection Management

```c
typedef struct {
    int socket_fd;
    struct sockaddr_in address;
    socklen_t address_len;
    uint8_t is_connected;
    pthread_t handler_thread;
    time_t last_activity;
} Connection;
```

### 7.3 TCP Configuration

```c
// Socket options for all TCP connections
#define SOCKET_BACKLOG 50                // Listen queue size
#define SOCKET_RECV_TIMEOUT 30           // Seconds
#define SOCKET_SEND_TIMEOUT 30           // Seconds
#define KEEPALIVE_IDLE_TIME 60           // Seconds before keepalive
#define KEEPALIVE_INTERVAL 10            // Keepalive probe interval
#define KEEPALIVE_COUNT 5                // Max keepalive probes
#define MAX_CONNECTIONS_PER_SERVER 100   // Per SS/NM
```

---

## 8. Concurrency & Synchronization

### 8.1 Locking Strategy

#### File-Level Locking
```c
// Read-Write lock for entire file (allows multiple readers, one writer)
pthread_rwlock_t file_lock;

// Acquire read lock
pthread_rwlock_rdlock(&file_lock);
// ... perform read operations ...
pthread_rwlock_unlock(&file_lock);

// Acquire write lock
pthread_rwlock_wrlock(&file_lock);
// ... perform write operations ...
pthread_rwlock_unlock(&file_lock);
```

#### Sentence-Level Locking
```c
// Mutex per sentence for exclusive write access
pthread_mutex_t sentence_locks[MAX_SENTENCES];

// Lock specific sentence
pthread_mutex_lock(&sentence_locks[sentence_index]);
// ... perform write operations ...
pthread_mutex_unlock(&sentence_locks[sentence_index]);
```

### 8.2 Lock Management Structure

```c
typedef struct {
    pthread_mutex_t global_lock_mutex;  // Protects lock data structures
    HashMap *file_locks;                 // filename -> FileLockInfo
    uint32_t active_locks;
    uint32_t max_locks;
} LockManager;
```

### 8.3 Deadlock Prevention

**Strategy:** Lock Ordering
- Always acquire locks in consistent order (alphabetically by filename)
- Use timeout-based lock acquisition with retry logic
- Maximum wait time: 5 seconds before returning ERR_LOCK_TIMEOUT

```c
#define LOCK_TIMEOUT_MS 5000
#define LOCK_RETRY_ATTEMPTS 3

int acquire_sentence_lock_with_timeout(char *filename, uint32_t sentence_index) {
    struct timespec timeout;
    clock_gettime(CLOCK_REALTIME, &timeout);
    timeout.tv_sec += LOCK_TIMEOUT_MS / 1000;
    
    int result = pthread_mutex_timedlock(&sentence_lock, &timeout);
    if (result == ETIMEDOUT) {
        return ERR_LOCK_TIMEOUT;
    }
    return result == 0 ? SUCCESS : ERR_LOCK_ACQUISITION_FAILED;
}
```

### 8.4 Thread Pool Design

```c
#define THREAD_POOL_SIZE 20

typedef struct {
    pthread_t threads[THREAD_POOL_SIZE];
    pthread_mutex_t queue_mutex;
    pthread_cond_t queue_cond;
    void *(*task_queue)[100];           // Queue of tasks
    uint32_t queue_head;
    uint32_t queue_tail;
    uint32_t queue_size;
    uint8_t shutdown;
} ThreadPool;
```

### 8.5 Write Operation Flow (with locking)

```
1. Client sends WRITE <filename> <sentence_index>
2. SS receives request
3. SS acquires read lock on file (to verify sentence exists)
4. SS validates sentence_index < sentence_count
5. SS releases read lock
6. SS acquires mutex for specific sentence
7. SS sends ACK to client (lock acquired)
8. Client sends word updates (multiple)
9. SS buffers updates in temporary structure
10. Client sends ETIRW
11. SS applies all updates atomically to temp file
12. SS parses for new sentence delimiters
13. SS updates sentence indices
14. SS renames temp file to original (atomic operation)
15. SS releases sentence mutex
16. SS sends SUCCESS to client
```

---

## 9. File Format Specifications

### 9.1 File Storage Format

Files are stored as plain text with metadata in a separate file:
- **File content:** `<filename>.txt`
- **Metadata:** `<filename>.meta` (JSON format)
- **Backup (undo):** `<filename>.backup`

### 9.2 Metadata File Format (JSON)

```json
{
  "filename": "example.txt",
  "owner": "user1",
  "created_time": 1699803600000,
  "last_modified_time": 1699803700000,
  "last_accessed_time": 1699803800000,
  "last_accessed_by": "user2",
  "file_size": 1024,
  "word_count": 150,
  "char_count": 1000,
  "sentence_count": 10,
  "checksum": "a1b2c3d4",
  "access_list": [
    {"username": "user1", "access": "RW"},
    {"username": "user2", "access": "R"}
  ]
}
```

### 9.3 Sentence Parsing Rules

- **Delimiters:** `.`, `!`, `?`
- **Word separator:** Space character
- **Word definition:** Sequence of ASCII characters without spaces
- **Edge case:** Delimiters in middle of word (like "e.g.") create new sentences

**Example:**
```
Input: "Hello world! This is e.g. a test."
Sentences:
  0: "Hello world!"
  1: "This is e."
  2: "g."
  3: "a test."
```

---

## 10. Logging Format

### 10.1 Log Entry Structure

```c
typedef struct {
    uint64_t timestamp;              // Unix timestamp (ms)
    char component[32];              // "NM", "SS", "CLIENT"
    char log_level[16];              // "INFO", "WARN", "ERROR", "DEBUG"
    char operation[64];              // "READ", "WRITE", "CREATE", etc.
    char source_ip[46];              // Source IP address
    uint16_t source_port;            // Source port
    char username[64];               // Associated username
    char filename[256];              // Associated filename (if any)
    ErrorCode status;                // Operation result
    char message[512];               // Detailed message
} LogEntry;
```

### 10.2 Log File Format

```
[TIMESTAMP] [LEVEL] [COMPONENT] [IP:PORT] [USER] [OPERATION] [FILE] - STATUS: MESSAGE

Example:
[2025-11-12 14:32:15.123] [INFO] [NM] [192.168.1.10:5001] [user1] [CREATE] [test.txt] - SUCCESS: File created successfully
[2025-11-12 14:32:20.456] [WARN] [SS1] [192.168.1.10:5002] [user2] [WRITE] [test.txt] - ERR_SENTENCE_LOCKED: Sentence 0 locked by user1
[2025-11-12 14:32:25.789] [ERROR] [NM] [192.168.1.15:5003] [user3] [DELETE] [secret.txt] - ERR_UNAUTHORIZED: Not file owner
```

### 10.3 Logging Functions

```c
void log_info(const char *component, const char *message);
void log_warn(const char *component, const char *message);
void log_error(const char *component, const char *message);
void log_operation(const char *component, const char *operation, 
                   const char *username, const char *filename,
                   ErrorCode status, const char *details);
```

---

## 11. Initialization Sequence

### 11.1 Name Server Initialization

```
1. Parse command-line arguments (port, config file)
2. Initialize data structures:
   - File-to-SS mapping (HashMap)
   - User list (HashMap)
   - ACL database (HashMap)
   - LRU cache (for efficient search)
   - File search Trie
3. Create TCP sockets:
   - Client connection socket (port 8000)
   - SS connection socket (port 8001)
4. Set socket options (SO_REUSEADDR, timeouts, keepalive)
5. Bind and listen on both sockets
6. Initialize thread pool for connection handling
7. Start heartbeat monitor thread (for SS health checks)
8. Start logging subsystem
9. Print "Name Server ready on port 8000" message
10. Enter main accept() loop
```

### 11.2 Storage Server Initialization

```
1. Parse command-line arguments (server_id, NM_IP, NM_port, ports)
2. Initialize data structures:
   - File list (dynamic array)
   - Lock manager (sentence locks)
   - Undo history (HashMap: filename -> UndoHistory)
   - Metadata cache
3. Scan local directory for existing files
4. Load metadata for each file
5. Create TCP socket for client connections
6. Bind and listen on client port
7. Connect to Name Server
8. Send registration message with file list
9. Wait for NM acknowledgment
10. Start heartbeat thread (send periodic updates to NM)
11. Initialize thread pool for client requests
12. Start logging subsystem
13. Print "Storage Server <ID> ready on port <PORT>" message
14. Enter main accept() loop
```

### 11.3 Client Initialization

```
1. Prompt user for username
2. Validate username (alphanumeric, 3-32 chars)
3. Parse command-line arguments (NM_IP, NM_port)
4. Connect to Name Server
5. Send registration message with username and ports
6. Wait for NM acknowledgment
7. Print welcome message
8. Enter main command loop (read-eval-print)
9. On disconnect: send MSG_DISCONNECT to NM
```

---

## 12. Testing Strategy

### 12.1 Unit Tests
- Message serialization/deserialization
- Data structure operations (HashMap, Trie, LRU cache)
- Lock acquisition and release
- Error code handling
- File parsing (sentence/word detection)

### 12.2 Integration Tests
- Client-NM communication
- NM-SS communication
- Client-SS direct communication
- Multi-threaded access patterns
- Lock contention scenarios

### 12.3 System Tests
- Multiple concurrent clients
- Concurrent reads and writes
- Sentence locking under contention
- SS dynamic addition/failure
- Large file operations
- Stress testing (100+ concurrent operations)

### 12.4 Test Tools
- **Unit tests:** Custom test framework or Check library
- **Network testing:** netcat for stub servers/clients
- **Packet inspection:** Wireshark
- **Debugging:** GDB, Valgrind (memory leaks)
- **Stress testing:** Custom scripts with multiple clients

---

## 13. Development Guidelines

### 13.1 Code Organization

```
project/
├── common/
│   ├── protocol.h         # Message formats, enums
│   ├── protocol.c         # Serialization functions
│   ├── errors.h           # Error codes and messages
│   ├── structures.h       # All data structures
│   ├── utils.h/c          # Common utilities
│   └── logging.h/c        # Logging functions
├── name_server/
│   ├── main.c
│   ├── nm_server.h/c      # Core NM logic
│   ├── nm_client_handler.h/c
│   ├── nm_ss_handler.h/c
│   ├── file_manager.h/c   # File routing and management
│   ├── access_control.h/c # ACL management
│   ├── cache.h/c          # LRU cache implementation
│   └── search.h/c         # Trie and efficient search
├── storage_server/
│   ├── main.c
│   ├── ss_server.h/c      # Core SS logic
│   ├── ss_file_ops.h/c    # File operations
│   ├── ss_write.h/c       # Write operations with locking
│   ├── ss_lock_manager.h/c # Sentence locking
│   ├── ss_undo.h/c        # Undo mechanism
│   └── ss_metadata.h/c    # Metadata management
├── client/
│   ├── main.c
│   ├── client.h/c         # Core client logic
│   ├── client_nm.h/c      # NM communication
│   ├── client_ss.h/c      # SS communication
│   ├── command_parser.h/c # Command parsing
│   └── ui.h/c             # User interface
├── tests/
│   ├── test_protocol.c
│   ├── test_structures.c
│   ├── test_locking.c
│   └── integration_test.sh
├── docs/
│   └── design_doc.md      # This document
├── Makefile
└── README.md
```

### 13.2 Coding Standards
- Use consistent naming conventions (snake_case for functions/variables)
- Add header comments for all functions
- Error handling: Always check return values
- Memory management: Free all allocated memory
- Use const for read-only parameters
- Maximum function length: 50 lines (split if longer)

### 13.3 Git Workflow
- **main branch:** Stable, working code
- **develop branch:** Integration branch
- **Feature branches:** `feature/component-name`
- Commit messages: Clear, descriptive
- Commit frequently (small, atomic changes)
- Code review before merging to develop

---

## 14. Performance Considerations

### 14.1 Optimization Targets
- File lookup: O(1) using HashMap
- Prefix search: O(k) where k = key length using Trie
- Cache hit rate: > 80% for repeated searches
- Concurrent operations: Support 100+ simultaneous clients
- Lock contention: Minimize with sentence-level locking
- Network latency: Use TCP_NODELAY to disable Nagle's algorithm

### 14.2 Scalability
- Storage Servers: Horizontally scalable (add more SSs)
- Name Server: Single instance (bottleneck by design)
- Files per SS: No hard limit (OS-dependent)
- Concurrent clients: Limited by thread pool size and system resources

---

## 15. Security Considerations

### 15.1 Access Control
- Enforce ACLs at NM level before routing requests
- Verify user identity in every request
- Owner always has full access (cannot be revoked)
- Default access: Owner only (private by default)

### 15.2 Data Integrity
- Use CRC32 checksums in message headers
- Validate message structure and lengths
- Atomic file operations (write to temp, then rename)
- Maintain backup for undo operations

### 15.3 Input Validation
- Sanitize all user inputs (filenames, usernames)
- Reject paths with `..` or absolute paths
- Limit filename length (256 chars)
- Limit username length (64 chars)
- Validate sentence/word indices

---

## 16. Assumptions and Constraints

### Assumptions
1. Name Server IP and port are publicly known
2. NM failure = system down (no NM failover)
3. Files contain only text (ASCII/UTF-8)
4. Sentence delimiters: `.`, `!`, `?` (even mid-word)
5. Word separator: space character only
6. Network is reliable (TCP handles packet loss)
7. Storage Servers have sufficient disk space
8. System clock is synchronized (for timestamps)

### Constraints
1. Single Name Server instance
2. No limit on number of Storage Servers
3. No limit on number of concurrent clients
4. No limit on file size (system-dependent)
5. Single-level undo only (not multi-level)
6. No encryption (all data in plaintext)
7. No authentication (username is trusted)

---

## 17. Future Enhancements (Out of Scope)

1. Name Server replication and failover
2. End-to-end encryption
3. User authentication (passwords, tokens)
4. Multi-level undo/redo
5. File versioning beyond single undo
6. Binary file support
7. Compression
8. Bandwidth optimization
9. Distributed consensus (Paxos/Raft)
10. Web-based UI

---

## Appendix A: Quick Reference

### Command Summary
```
VIEW [-a] [-l]              List files
READ <file>                 Read file content
CREATE <file>               Create empty file
WRITE <file> <sent#>        Start write session
  <word#> <content>         Update word
  ETIRW                     End write session
DELETE <file>               Delete file
INFO <file>                 Show file metadata
STREAM <file>               Stream file content
UNDO <file>                 Undo last change
LIST                        List all users
ADDACCESS -R|-W <file> <user>  Grant access
REMACCESS <file> <user>     Remove access
EXEC <file>                 Execute file as shell commands
```

### Port Summary
```
Name Server (Client):       8000
Name Server (SS):           8001
Storage Server 1 (Client):  9000
Storage Server 1 (NM):      9100
Storage Server N (Client):  9000 + N - 1
Storage Server N (NM):      9100 + N - 1
```

### Key Data Structures
```
HashMap      → O(1) file lookup
Trie         → O(k) prefix search
LRU Cache    → O(1) cache operations
FileACL      → Access control lists
FileLockInfo → Sentence locking
```

---

**Document Version:** 1.0  
**Last Updated:** November 12, 2025  
**Authors:** Aviral & Manas  
**Status:** Ready for Implementation

---

## Sign-off

- [ ] **Aviral:** Reviewed and approved
- [ ] **Manas:** Reviewed and approved
- [ ] **Both:** Ready to begin Phase 2 implementation

---

*This design document serves as the blueprint for the Docs++ distributed document system. All implementation should adhere to the specifications outlined here. Any deviations or additions should be documented and approved by both team members.*
