#include "common.h"

void log_message(const char* component, const char* message) {
    time_t now = time(NULL);
    char timestamp[26];
    ctime_r(&now, timestamp);
    timestamp[24] = '\0'; // Remove newline
    printf("[%s] [%s] %s\n", timestamp, component, message);
    fflush(stdout);
}

void log_error(const char* component, const char* error) {
    time_t now = time(NULL);
    char timestamp[26];
    ctime_r(&now, timestamp);
    timestamp[24] = '\0'; // Remove newline
    fprintf(stderr, "[%s] [%s] ERROR: %s\n", timestamp, component, error);
    fflush(stderr);
}

void log_to_file(FILE* log_file, const char* component, const char* type, const char* message) {
    if (log_file == NULL) return;
    
    time_t now = time(NULL);
    char timestamp[26];
    ctime_r(&now, timestamp);
    timestamp[24] = '\0'; // Remove newline
    
    fprintf(log_file, "[%s] [%s] [%s] %s\n", timestamp, component, type, message);
    fflush(log_file);
}
