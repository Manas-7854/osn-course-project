#ifndef COMMON_H
#define COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h>
#include <errno.h>
#include <time.h>
#include <sys/time.h>

// Configuration
#define NM_PORT 8080
#define MAX_CLIENTS 100
#define MAX_STORAGE_SERVERS 50
#define BUFFER_SIZE 4096
#define MAX_PATH_LENGTH 256
#define MAX_ID_LENGTH 64
#define MAX_FILENAME_LENGTH 256
#define MAX_USERNAME_LENGTH 64
#define MAX_FILES_PER_SS 3
#define MAX_ACCESS_USERS 50
#define MAX_FILES_TOTAL 10000
#define MAX_ACCESS_REQUESTS 1000

// Message Types
typedef enum {
    MSG_CLIENT_REGISTER,
    MSG_CLIENT_REGISTER_ACK,
    MSG_CLIENT_RECONNECT,
    MSG_CLIENT_RECONNECT_ACK,
    MSG_SS_REGISTER,
    MSG_SS_REGISTER_ACK,
    MSG_SS_RECONNECT,
    MSG_SS_RECONNECT_ACK,
    MSG_ERROR,
    MSG_SUCCESS,
    MSG_CREATE_FILE,
    MSG_CREATE_FILE_ACK,
    MSG_VIEW_FILES,
    MSG_VIEW_FILES_RESPONSE,
    MSG_DELETE_FILE,
    MSG_DELETE_FILE_ACK,
    MSG_READ_FILE,
    MSG_READ_FILE_RESPONSE,
    MSG_INFO_FILE,
    MSG_INFO_FILE_RESPONSE,
    MSG_LIST_USERS,
    MSG_LIST_USERS_RESPONSE,
    // WRITE operation messages
    MSG_WRITE_FILE,              // Client → NM: Request to write
    MSG_WRITE_FILE_ACK,          // NM → Client: Permission granted
    MSG_WRITE_FILE_DENIED,       // NM → Client: Permission denied
    MSG_WRITE_LOCK_SENTENCE,     // NM → SS: Lock sentence request
    MSG_WRITE_LOCK_ACK,          // SS → NM: Lock acquired
    MSG_WRITE_LOCK_DENIED,       // SS → NM: Lock unavailable (already locked)
    MSG_WRITE_UPDATE_WORD,       // Client → NM → SS: Update word
    MSG_WRITE_UPDATE_ACK,        // SS → NM → Client: Update successful
    MSG_WRITE_ADD_SENTENCE,      // Client → NM → SS: Add new sentence
    MSG_WRITE_ADD_SENTENCE_ACK,  // SS → NM → Client: Sentence added
    MSG_WRITE_RELEASE_LOCK,      // Client → NM → SS: Release lock (ETIRW)
    MSG_WRITE_RELEASE_ACK,       // SS → NM → Client: Lock released
    // STREAM operation messages
    MSG_STREAM_FILE,             // Client → NM: Request to stream file
    MSG_STREAM_FILE_RESPONSE,    // NM → Client: SS info for direct connection
    MSG_STREAM_REQUEST,          // Client → SS: Request streaming
    MSG_STREAM_WORD,             // SS → Client: Stream a word
    MSG_STREAM_END,              // SS → Client: End of stream
    MSG_STREAM_ERROR,            // SS → Client: Error during streaming
    // EXEC operation messages
    MSG_EXEC_FILE,               // Client → NM: Request to execute file
    MSG_EXEC_FILE_RESPONSE,      // NM → Client: Execution output
    // Access Control messages
    MSG_ADDACCESS,               // Client → NM: Add access (read or write)
    MSG_ADDACCESS_ACK,           // NM → Client: Access added successfully
    MSG_REMACCESS,               // Client → NM: Remove access
    MSG_REMACCESS_ACK,           // NM → Client: Access removed successfully
    // Access Request messages
    MSG_REQUESTACCESS,           // Client → NM: Request access to a file
    MSG_REQUESTACCESS_ACK,       // NM → Client: Request submitted
    MSG_VIEWREQUESTS,            // Client → NM: View pending access requests
    MSG_VIEWREQUESTS_RESPONSE,   // NM → Client: List of requests
    MSG_APPROVEREQUEST,          // Client → NM: Approve an access request
    MSG_APPROVEREQUEST_ACK,      // NM → Client: Request approved
    MSG_REJECTREQUEST,           // Client → NM: Reject an access request
    MSG_REJECTREQUEST_ACK,       // NM → Client: Request rejected
    // UNDO operation messages
    MSG_UNDO_FILE,               // Client → NM: Request to undo last change
    MSG_UNDO_FILE_ACK,           // NM/SS → Client: Undo successful
    MSG_UNDO_FILE_ERROR,         // NM/SS → Client: Undo failed (no history)
    // File metadata update messages
    MSG_UPDATE_FILE_STATS,       // SS → NM: Update file statistics (word/char count, last modified)
    // Fault tolerance messages
    MSG_SS_EXIT,                 // SS → NM: Graceful shutdown notification
    MSG_SS_EXIT_ACK,             // NM → SS: Shutdown acknowledged
    MSG_COPY_FILE_TO_SS,         // NM → SS: Copy file from one SS to another
    MSG_COPY_FILE_ACK,           // SS → NM: File copy completed
    MSG_READ_FILE_CONTENT,       // NM → SS: Read file content for backup
    MSG_READ_FILE_CONTENT_ACK,   // SS → NM: File content data
    MSG_WRITE_FILE_CONTENT,      // NM → SS: Write file content for restore
    MSG_WRITE_FILE_CONTENT_ACK   // SS → NM: File write completed
} MessageType;

// File Access Rights
typedef enum {
    ACCESS_NONE = 0,
    ACCESS_READ = 1,
    ACCESS_WRITE = 2,
    ACCESS_READ_WRITE = 3
} AccessRights;

// File Access Entry
typedef struct {
    char username[MAX_USERNAME_LENGTH];
    AccessRights rights;
} AccessEntry;

// Access Request Entry
typedef struct {
    int request_id;                           // Unique identifier for the request
    char requester[MAX_USERNAME_LENGTH];      // User requesting access
    char filename[MAX_FILENAME_LENGTH];       // File they want access to
    char owner[MAX_USERNAME_LENGTH];          // Owner of the file
    AccessRights requested_rights;            // Type of access requested (READ or READ_WRITE)
    time_t request_time;                      // When the request was made
} AccessRequest;

// File Metadata
typedef struct {
    char filename[MAX_FILENAME_LENGTH];
    char owner[MAX_USERNAME_LENGTH];
    char ss_id[MAX_ID_LENGTH];  // Which storage server has this file
    AccessEntry access_list[MAX_ACCESS_USERS];
    int access_count;
    time_t created_time;
    time_t last_accessed;
    long file_size;
    int word_count;
    int char_count;
} FileMetadata;

// View Flags
typedef struct {
    int show_all;      // -a flag
    int show_details;  // -l flag
} ViewFlags;

// Message Structure
typedef struct {
    MessageType type;
    char client_id[MAX_ID_LENGTH];
    char ss_id[MAX_ID_LENGTH];
    char storage_path[MAX_PATH_LENGTH];
    int port;
    char ss_ip[INET_ADDRSTRLEN];  // IP address for SS direct connection
    char message[BUFFER_SIZE];
    int status;  // Generic status field (0 = failure, 1 = success)
    // For file operations
    char filename[MAX_FILENAME_LENGTH];
    char owner[MAX_USERNAME_LENGTH];
    ViewFlags view_flags;
    int file_count;
    FileMetadata files[10];  // For sending file metadata (reduced size)
    // For INFO command
    FileMetadata file_info;
    // For LIST command
    int user_count;
    char user_list[100][MAX_USERNAME_LENGTH];  // List of usernames
    // For WRITE operation
    int sentence_number;                    // Which sentence to edit
    int word_index;                         // Which word in sentence
    char word_content[256];                 // New word content
    char delimiter;                         // Sentence delimiter ('.', '!', '?')
    int lock_status;                        // 0=unlocked, 1=locked
    char locked_by[MAX_USERNAME_LENGTH];   // Who has the lock
    int sentence_count;                     // Total sentences in file
    // For ACCESS CONTROL operations
    AccessRights access_rights;             // READ, WRITE, or READ_WRITE for ADDACCESS
    char target_username[MAX_USERNAME_LENGTH];  // User to grant/remove access
    // For ACCESS REQUEST operations
    int request_id;                         // ID of the access request
    int request_count;                      // Number of requests
    AccessRequest requests[20];             // List of access requests
    // For FAULT TOLERANCE operations
    char source_ss_id[MAX_ID_LENGTH];       // Source storage server for backup
    char dest_ss_id[MAX_ID_LENGTH];         // Destination storage server for backup
    char file_content[BUFFER_SIZE];         // File content for backup/restore
    long content_length;                    // Length of file content
    int is_last_chunk;                      // Flag to indicate last chunk
} Message;

// Function Prototypes
void log_message(const char* component, const char* message);
void log_error(const char* component, const char* error);
void log_to_file(FILE* log_file, const char* component, const char* type, const char* message);

#endif // COMMON_H
