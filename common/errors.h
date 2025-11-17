#ifndef ERRORS_H
#define ERRORS_H

typedef enum {
    SUCCESS = 0,
    SUCCESS_FILE_CREATED = 1,
    SUCCESS_FILE_DELETED = 2,
    
    ERR_INVALID_COMMAND = 100,
    ERR_CONNECTION_FAILED = 103,
    
    ERR_UNAUTHORIZED = 200,
    ERR_NO_READ_ACCESS = 201,
    ERR_NO_WRITE_ACCESS = 202,
    
    ERR_FILE_NOT_FOUND = 300,
    ERR_FILE_ALREADY_EXISTS = 301,
    
    ERR_SS_NOT_AVAILABLE = 500,
    ERR_NM_INTERNAL_ERROR = 505,
    
    ERR_UNKNOWN = 900
} ErrorCode;

const char* get_error_message(ErrorCode code);

#endif
