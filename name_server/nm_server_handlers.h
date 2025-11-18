#ifndef NM_SERVER_HANDLERS_H
#define NM_SERVER_HANDLERS_H

#include "../common/common.h"

// Handler function declarations
void* handle_client(void* arg);
void* handle_storage_server(void* arg);

#endif // NM_SERVER_HANDLERS_H
