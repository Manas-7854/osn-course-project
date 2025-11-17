#include "errors.h"

const char* get_error_message(ErrorCode code) {
    switch(code) {
        case SUCCESS: return "Operation completed successfully";
        case SUCCESS_FILE_CREATED: return "File created successfully";
        case SUCCESS_FILE_DELETED: return "File deleted successfully";
        case ERR_UNAUTHORIZED: return "Unauthorized access";
        case ERR_FILE_NOT_FOUND: return "File not found";
        case ERR_FILE_ALREADY_EXISTS: return "File already exists";
        case ERR_SS_NOT_AVAILABLE: return "Storage server not available";
        default: return "Unknown error";
    }
}
