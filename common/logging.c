#include "logging.h"
#include <stdio.h>
#include <time.h>
#include <string.h>
#include <pthread.h>

static FILE *log_fp = NULL;
static pthread_mutex_t log_mutex = PTHREAD_MUTEX_INITIALIZER;

void init_logging(const char *log_file) {
    log_fp = fopen(log_file, "a");
    if (!log_fp) {
        fprintf(stderr, "Failed to open log file: %s\n", log_file);
        log_fp = stderr;
    }
}

void close_logging() {
    if (log_fp && log_fp != stderr) {
        fclose(log_fp);
    }
}

static void get_timestamp(char *buffer, size_t size) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    strftime(buffer, size, "%Y-%m-%d %H:%M:%S", t);
}

void log_info(const char *component, const char *message) {
    char timestamp[64];
    get_timestamp(timestamp, sizeof(timestamp));
    
    pthread_mutex_lock(&log_mutex);
    fprintf(log_fp ? log_fp : stdout, "[%s] [INFO] [%s] %s\n", 
            timestamp, component, message);
    fflush(log_fp ? log_fp : stdout);
    pthread_mutex_unlock(&log_mutex);
}

void log_warn(const char *component, const char *message) {
    char timestamp[64];
    get_timestamp(timestamp, sizeof(timestamp));
    
    pthread_mutex_lock(&log_mutex);
    fprintf(log_fp ? log_fp : stdout, "[%s] [WARN] [%s] %s\n", 
            timestamp, component, message);
    fflush(log_fp ? log_fp : stdout);
    pthread_mutex_unlock(&log_mutex);
}

void log_error(const char *component, const char *message) {
    char timestamp[64];
    get_timestamp(timestamp, sizeof(timestamp));
    
    pthread_mutex_lock(&log_mutex);
    fprintf(log_fp ? log_fp : stderr, "[%s] [ERROR] [%s] %s\n", 
            timestamp, component, message);
    fflush(log_fp ? log_fp : stderr);
    pthread_mutex_unlock(&log_mutex);
}

void log_operation(const char *component, const char *operation, 
                   const char *username, const char *filename,
                   ErrorCode status, const char *details) {
    char timestamp[64];
    get_timestamp(timestamp, sizeof(timestamp));
    
    pthread_mutex_lock(&log_mutex);
    fprintf(log_fp ? log_fp : stdout, 
            "[%s] [INFO] [%s] [%s] [%s] [%s] - %d: %s\n",
            timestamp, component, username ? username : "N/A", 
            operation, filename ? filename : "N/A", status, details);
    fflush(log_fp ? log_fp : stdout);
    pthread_mutex_unlock(&log_mutex);
}
