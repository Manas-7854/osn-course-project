#ifndef LOGGING_H
#define LOGGING_H

#include "errors.h"

// Initialize logging system
void init_logging(const char *log_file);

// Close logging system
void close_logging();

// Log functions
void log_info(const char *component, const char *message);
void log_warn(const char *component, const char *message);
void log_error(const char *component, const char *message);

// Log operation with details
void log_operation(const char *component, const char *operation, 
                   const char *username, const char *filename,
                   ErrorCode status, const char *details);

#endif
