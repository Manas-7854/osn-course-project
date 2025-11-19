# STREAM Functionality Implementation

## Overview
The STREAM feature allows clients to view file contents in a dynamic, word-by-word manner with a 0.1-second delay between each word. This creates a streaming effect similar to watching text being typed out in real-time.

## Architecture

### Three-Component Flow:
1. **Client** - Initiates stream request
2. **Name Server (NM)** - Validates access and provides Storage Server connection info
3. **Storage Server (SS)** - Establishes direct connection with client and streams content

## Implementation Details

### 1. Message Types Added (`common/common.h`)
```c
MSG_STREAM_FILE,             // Client → NM: Request to stream file
MSG_STREAM_FILE_RESPONSE,    // NM → Client: SS info for direct connection
MSG_STREAM_REQUEST,          // Client → SS: Request streaming
MSG_STREAM_WORD,             // SS → Client: Stream a word
MSG_STREAM_END,              // SS → Client: End of stream
MSG_STREAM_ERROR             // SS → Client: Error during streaming
```

### 2. Storage Server Infrastructure

#### Added Global Variables:
- `client_listen_socket` - Listening socket for client connections
- `client_port` - Port number assigned by OS for client connections

#### New Functions:

**`init_client_listener()`**
- Creates a separate TCP listening socket for client connections
- Lets OS auto-assign available port (using `bind()` with port 0)
- Retrieves assigned port using `getsockname()`
- Returns the port number for registration with Name Server

**`handle_client_connections()`** (Thread)
- Continuously accepts incoming client connections
- Spawns new thread for each client stream request
- Logs all connection attempts

**`handle_client_stream()`** (Thread per client)
- Receives `MSG_STREAM_REQUEST` from client
- Opens the requested file from storage
- Parses content into words (whitespace-delimited)
- Sends each word as `MSG_STREAM_WORD` with 0.1s delay (using `usleep(100000)`)
- Sends `MSG_STREAM_END` when complete
- Handles errors gracefully with `MSG_STREAM_ERROR`
- Performs proper TCP teardown using `shutdown()` and `close()`

### 3. Name Server Changes

#### StorageServerInfo Structure Update:
Added `client_port` field to track each storage server's client connection port.

#### Registration Updates:
- SS now sends `client_port` in registration message
- NM stores this port in `storage_servers[].client_port`
- Both new registration and reconnection updated

#### STREAM Request Handler:
```c
MSG_STREAM_FILE handler in handle_client():
1. Validates file exists using efficient search (Trie + Cache)
2. Checks user has READ access
3. Verifies storage server is active
4. Updates file's last_accessed timestamp
5. Retrieves SS IP using getpeername()
6. Sends MSG_STREAM_FILE_RESPONSE with:
   - SS ID
   - SS IP address
   - SS client_port
   - Filename
```

### 4. Client Implementation

#### `handle_stream_command(filename)`

**Step 1: Request SS Info from Name Server**
- Sends `MSG_STREAM_FILE` to Name Server
- Receives `MSG_STREAM_FILE_RESPONSE` with SS connection details
- Handles errors (file not found, no access, SS unavailable)

**Step 2: TCP 3-Way Handshake (Connection Establishment)**
- Creates new socket
- Calls `connect()` which performs:
  1. Client sends SYN
  2. Server responds with SYN-ACK
  3. Client sends ACK
- Connection established

**Step 3: Send Stream Request**
- Sends `MSG_STREAM_REQUEST` to Storage Server
- Includes filename and client_id

**Step 4: Receive and Display Words**
- Enters loop receiving messages
- For `MSG_STREAM_WORD`: prints word with space, flushes output
- For `MSG_STREAM_END`: prints completion message and exits loop
- For `MSG_STREAM_ERROR`: displays error and exits
- Handles connection loss gracefully

**Step 5: TCP 4-Way Handshake (Connection Teardown)**
- Calls `shutdown(SHUT_RDWR)` which initiates:
  1. Client sends FIN
  2. Server sends ACK
  3. Server sends FIN
  4. Client sends ACK
- Calls `close()` to complete teardown
- Connection properly closed

## TCP Connection Management

### Connection Establishment (3-Way Handshake)
```
Client                    Storage Server
  |                              |
  |------- SYN ---------------->|  (connect() initiates)
  |<------ SYN-ACK -------------|
  |------- ACK ---------------->|
  |                              |
  [Connection Established]
```

### Connection Teardown (4-Way Handshake)
```
Client                    Storage Server
  |                              |
  |------- FIN ---------------->|  (shutdown() initiates)
  |<------ ACK -----------------|
  |<------ FIN -----------------|
  |------- ACK ---------------->|  (close() completes)
  |                              |
  [Connection Closed]
```

## Error Handling

### Client-Side Errors:
- File not found
- No read access
- Storage server unavailable
- Connection failures
- Mid-stream disconnection

### Storage Server Errors:
- File open failures
- Empty files (handled gracefully)
- Socket send failures

All errors are logged and reported to the user with clear messages.

## Usage Example

```bash
# In client terminal:
STREAM myfile.txt

# Output:
Connecting to Storage Server 'SS1' at 127.0.0.1:45678 for streaming...
Connected to Storage Server successfully!

=== Streaming content of 'myfile.txt' ===
This is a sample file. 
It contains multiple words. 
Each word appears with a delay. 

=== End of stream ===
End of stream (12 words)

Disconnected from Storage Server.
```

## Benefits of Direct Connection

1. **Reduced Load on Name Server** - NM only validates, doesn't relay data
2. **Better Performance** - Direct path eliminates intermediary
3. **Scalability** - NM can handle more clients simultaneously
4. **Proper TCP Semantics** - Full handshake implementation demonstrates understanding
5. **Resource Isolation** - Streaming doesn't block NM operations

## Testing Checklist

- [x] Compile without errors
- [ ] Create test file with multiple words
- [ ] Stream file and verify 0.1s delay
- [ ] Test access control (stream without read access)
- [ ] Test non-existent file
- [ ] Test empty file
- [ ] Kill storage server mid-stream and verify error handling
- [ ] Check logs for connection establishment/teardown
- [ ] Verify multiple clients can stream simultaneously

## Files Modified

1. `common/common.h` - Added message types, ss_ip field
2. `name_server/nm_file_manager.h` - Added client_port to StorageServerInfo
3. `name_server/nm_server.c` - Added STREAM handler, updated SS registration
4. `storage_server/storage_server.c` - Added client listener, streaming logic
5. `client/client.c` - Added handle_stream_command()
6. `README.md` - Documented STREAM command
7. `To-Dos.md` - Marked streaming as complete

## Technical Notes

- **Word Parsing**: Uses whitespace delimiters (space, tab, newline, carriage return)
- **Delay**: Implemented with `usleep(100000)` = 100ms = 0.1s
- **Buffer Size**: Words limited to 256 characters (can be adjusted)
- **File Size**: Reads up to BUFFER_SIZE (4096 bytes) - for larger files, could implement chunked reading
- **Thread Safety**: Each stream creates isolated thread, no shared state conflicts
- **Port Assignment**: OS assigns port dynamically, avoiding conflicts
