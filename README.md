[![Review Assignment Due Date](https://classroom.github.com/assets/deadline-readme-button-22041afd0340ce965d47ae6ef1cefeee28c7c493a6346c4f15d667ab976d596c.svg)](https://classroom.github.com/a/0ek2UV58)

# Docs++ - Distributed Document System

## Building the System

```bash
make
```

This will compile all three components:
- `nm_server` - Name Server
- `docs_client` - Client
- `ss_server` - Storage Server

## Running the System

### Step 1: Start the Name Server
In terminal 1:
```bash
./nm_server
```

The Name Server will start and listen on port 8080. It creates a log file `nm_server.log`.

### Step 2: Start Storage Servers
In terminal 2 (first storage server):
```bash
./ss_server -new -id SS1 -path ./storage_ss1
```

In terminal 3 (second storage server):
```bash
./ss_server -new -id SS2 -path ./storage_ss2
```

To reconnect an existing storage server (only ID required):
```bash
./ss_server -reconnect -id SS1
```

Each storage server creates its own log file: `ss_<id>.log`

### Step 3: Start Clients
In terminal 4 (first client):
```bash
./docs_client -new -u Alice
```

In terminal 5 (second client):
```bash
./docs_client -new -u Bob
```

To reconnect an existing client:
```bash
./docs_client -reconnect -u Alice
```

**Note:** The `-u` flag specifies the username/client ID for the client connection.

### Available Commands

#### Client Commands:
- `CREATE <filename>` - Create a new file
- `DELETE <filename>` - Delete a file (owner only)
- `READ <filename>` - Read and display the complete contents of a file
- `STREAM <filename>` - Stream file contents word-by-word with 0.1s delay between words
- `EXEC <filename>` - Execute file contents as shell commands on the name server
- `WRITE <filename> <sentence_number>` - Edit a file at the word level with sentence-level locking
- `ADD_SENTENCE <filename> [delimiter]` - Add a new sentence to a file (delimiter: `.` `!` `?`)
- `VIEW` - View files you own or have access to
- `VIEW -a` - View all files in the system
- `VIEW -l` - View files with detailed information (word count, owner, etc.)
- `VIEW -al` - View all files with detailed information
- `INFO <filename>` - Display detailed information about a specific file (size, access rights, timestamps, metadata)
- `LIST` - List all registered users in the system
- `help` - Show available commands
- `status` - Show connection status
- `exit` - Disconnect and exit

#### Storage Server Commands:
- `help` - Show available commands
- `status` - Show connection status and storage path
- `exit` - Disconnect and exit

### Current Features

✅ Name Server initialization with logging
✅ Multiple client connections with unique client IDs
✅ Multiple storage server connections with unique IDs and storage paths
✅ Client and Storage Server reconnection support
✅ Duplicate ID/path detection with error messages
✅ Connection management and logging
✅ Timestamped logging for all components
✅ Log files for Name Server and Storage Servers
✅ **File Creation (CREATE)** - Users can create files, automatically distributed to available storage servers
✅ **File Viewing (VIEW)** - Users can view files with various filters and display options
✅ **Storage Capacity Management** - Maximum 1000 files per storage server
✅ **Access Control Framework** - File ownership tracking (access control to be implemented)
✅ **Error Handling** - Comprehensive error messages for all failure scenarios
✅ **Active Server Tracking** - Only shows files from currently connected storage servers
✅ **Automatic Failover** - If a storage server disconnects, file creation automatically tries next available server
✅ **File Streaming (STREAM)** - Direct client-to-storage-server connection for word-by-word streaming with 0.1s delay
  - Proper TCP 3-way handshake for connection establishment (SYN, SYN-ACK, ACK)
  - Proper TCP 4-way handshake for connection teardown (FIN, ACK, FIN, ACK)
  - Graceful error handling if storage server disconnects mid-stream
✅ **File Execution (EXEC)** - Execute file contents as shell commands on the name server
  - Requires read access to the file
  - Commands executed using `popen()` on the name server
  - Output piped back to client in real-time
  - Exit status tracking and error reporting
✅ **Disconnection Detection** - System detects when storage servers disconnect and marks them inactive
✅ **Efficient File Search** - Trie data structure for O(m) file lookup (m = filename length)
✅ **Search Caching** - LRU cache for frequently accessed files with automatic invalidation
✅ **Performance Optimization** - Sub-millisecond file search times for cached entries
✅ **File Information (INFO)** - Display detailed metadata for any file (size, timestamps, access rights)
✅ **User Listing (LIST)** - View all registered users in the system
✅ **File Deletion (DELETE)** - Owners can delete their files from the system
✅ **File Reading (READ)** - All users can read and display complete file contents
✅ **File Writing (WRITE)** - Word-level editing with sentence-level locking for concurrent collaboration

### Usage Examples

#### Creating Files
```bash
Alice> CREATE myfile.txt
Success: File 'myfile.txt' created successfully on storage server 'SS1'

Alice> CREATE anotherfile.txt
Success: File 'anotherfile.txt' created successfully on storage server 'SS1'
```

#### Viewing Files
```bash
Alice> VIEW
Files:
--> myfile.txt
--> anotherfile.txt

Alice> VIEW -l
Filename                       Words      Chars      Last Access          Owner           Storage Server 
=================================================================================================
myfile.txt                     0          0          2025-11-17 18:30     Alice           SS1            
anotherfile.txt                0          0          2025-11-17 18:31     Alice           SS1            

Bob> VIEW
No files found.

Bob> VIEW -a
Files:
--> myfile.txt
--> anotherfile.txt
```

#### Getting File Information
```bash
Alice> INFO myfile.txt

=== File Information: myfile.txt ===
Owner:          Alice
Storage Server: SS1
File Size:      0 bytes
Word Count:     0
Character Count: 0
Created:        2025-11-17 18:30:15
Last Accessed:  2025-11-17 18:30:15

Access Rights:
  Owner:  Alice (full access)
  No additional users with access

Bob> INFO myfile.txt
Error: Access denied to file 'myfile.txt'

Alice> INFO nonexistent.txt
Error: File 'nonexistent.txt' not found
```

#### Listing Users
```bash
Alice> LIST

=== Registered Users (3) ===
  1. Alice
  2. Bob
  3. Charlie
```

#### Deleting Files
```bash
Alice> DELETE myfile.txt
Success: File 'myfile.txt' deleted successfully

Alice> VIEW
Files:
--> anotherfile.txt

Bob> DELETE anotherfile.txt
Error: Only the owner can delete this file

Alice> DELETE nonexistent.txt
Error: File 'nonexistent.txt' not found
```

#### Reading Files
```bash
# First, let's write some content to a file (using echo command on storage server)
# In SS1 storage directory: echo "Hello, World!" > myfile.txt

Alice> READ myfile.txt

=== Content of 'myfile.txt' ===
Hello, World!
=== End of file ===

Bob> READ myfile.txt

=== Content of 'myfile.txt' ===
Hello, World!
=== End of file ===

# All users can read any file
Charlie> READ myfile.txt

=== Content of 'myfile.txt' ===
Hello, World!
=== End of file ===

Alice> READ nonexistent.txt
Error: File 'nonexistent.txt' not found
```

#### Writing to Files

Users with write permission can edit files at the word level with sentence-level locking:

```bash
# Example 1: Writing to an EMPTY file (newly created)
Alice> CREATE myfile.txt
Success: File 'myfile.txt' created successfully on storage server 'SS1'

# You can now write directly to the empty file!
Alice> WRITE myfile.txt 0
Requesting lock on sentence 0 of 'myfile.txt'...
Lock acquired! You can now edit sentence 0.
Enter word updates in format: <word_index> <content>
Type 'ETIRW' when done.

Alice> 0 Hello
✓ Word 0 updated successfully
Alice> 1 world
✓ Word 1 updated successfully
Alice> ETIRW

Releasing lock...
Lock released successfully.

Summary: 2 word(s) updated in sentence 0 of 'myfile.txt'

# The file now contains: "Hello world."

# Example 2: Editing EXISTING content
# (If file already has content, you can modify specific words)
Alice> WRITE myfile.txt 0
Requesting lock on sentence 0 of 'myfile.txt'...
Lock acquired! You can now edit sentence 0.
Enter word updates in format: <word_index> <content>
Type 'ETIRW' when done.

Alice> 0 Modified
✓ Word 0 updated successfully

Alice> 1 content
✓ Word 1 updated successfully

Alice> ETIRW
Releasing lock...
Lock released successfully.

Summary: 2 word(s) updated in sentence 0 of 'myfile.txt'

# Now the file contains: "Modified content. This is great. Testing works."

Alice> READ myfile.txt

=== Content of 'myfile.txt' ===
Modified content. This is great. Testing works.
=== End of file ===
```

**WRITE Features:**
- **Empty File Support**: Can write to newly created empty files - words are added sequentially
- **Add New Sentences**: Use `ADD_SENTENCE` command to dynamically add new sentences to files
- **Sentence-Level Locking**: Only one user can edit a specific sentence at a time
- **Concurrent Editing**: Multiple users can edit different sentences simultaneously
- **Word-by-Word Precision**: Update individual words by their index within a sentence
- **Automatic Lock Timeout**: Locks automatically expire after 5 minutes to prevent deadlocks
- **Permission Control**: Only users with write access can edit files
- **Sentence Delimiters**: Sentences are separated by `.` `!` `?` characters

**Concurrent Editing Example:**
```bash
# Terminal 1 - Alice editing sentence 0
Alice> WRITE myfile.txt 0
Lock acquired! You can now edit sentence 0.
Alice> 0 Updated
✓ Word 0 updated successfully

# Terminal 2 - Bob editing sentence 1 (simultaneously)
Bob> WRITE myfile.txt 1
Lock acquired! You can now edit sentence 1.
Bob> 0 Modified
✓ Word 0 updated successfully

# Both users can edit different sentences at the same time!
```

**Lock Contention Example:**
```bash
# Terminal 1 - Alice has locked sentence 0
Alice> WRITE myfile.txt 0
Lock acquired! You can now edit sentence 0.

# Terminal 2 - Bob tries to edit the same sentence
Bob> WRITE myfile.txt 0
Error: Sentence 0 is locked by user 'Alice'
# Bob must wait until Alice releases the lock with ETIRW

# After Alice finishes
Alice> ETIRW
Lock released successfully.

# Now Bob can acquire the lock
Bob> WRITE myfile.txt 0
Lock acquired! You can now edit sentence 0.
```

**Error Handling:**
```bash
# Invalid sentence number (for files with content)
Alice> WRITE myfile.txt 99
Error: Invalid sentence number: 99 (file has 3 sentences)

# Word indices beyond current count are automatically added
# (Empty files and sentences now supported!)
Alice> WRITE emptyfile.txt 0
Lock acquired!
Alice> 0 First
✓ Word 0 updated successfully
Alice> 1 word
✓ Word 1 updated successfully
Alice> ETIRW
# Works! Empty files are now supported.

# Permission denied
Bob> WRITE alice_private.txt 0
Error: You don't have write permission for file 'alice_private.txt'

# Negative indices still rejected
Alice> WRITE myfile.txt -1
Error: Invalid sentence number: -1
```

### Adding New Sentences (ADD_SENTENCE)

You can dynamically add new sentences to existing files using the `ADD_SENTENCE` command:

```bash
# Create a file and add first sentence
Alice> CREATE story.txt
Alice> WRITE story.txt 0
Edit> 0 Once
Edit> 1 upon
Edit> 2 a
Edit> 3 time.
Edit> ETIRW

# Add a second sentence with period delimiter
Alice> ADD_SENTENCE story.txt .
✓ New sentence added successfully!
  Sentence number: 1
  Delimiter: '.'
You can now use WRITE to edit this sentence:
  WRITE story.txt 1

# Write to the new sentence
Alice> WRITE story.txt 1
Edit> 0 There
Edit> 1 was
Edit> 2 a
Edit> 3 kingdom.
Edit> ETIRW

# Add a sentence with exclamation mark
Alice> ADD_SENTENCE story.txt !
✓ New sentence added successfully!
  Sentence number: 2

Alice> WRITE story.txt 2
Edit> 0 What
Edit> 1 an
Edit> 2 adventure!
Edit> ETIRW

# Add a sentence with question mark
Alice> ADD_SENTENCE story.txt ?
✓ New sentence added successfully!
  Sentence number: 3

Alice> WRITE story.txt 3
Edit> 0 Will
Edit> 1 they
Edit> 2 succeed?
Edit> ETIRW

# Read the complete story
Alice> READ story.txt
File Content:
Once upon a time. There was a kingdom. What an adventure! Will they succeed?
```

**ADD_SENTENCE Features:**
- **Dynamic Growth**: Add new sentences without manually editing the file
- **Custom Delimiters**: Choose between period (`.`), exclamation (`!`), or question mark (`?`)
- **Seamless Integration**: New sentences can be edited immediately with WRITE
- **Returns Sentence Number**: Tells you the index of the newly added sentence
- **Default Delimiter**: If no delimiter specified, defaults to period (`.`)

#### Error Handling
```bash
Alice> CREATE myfile.txt
Error: File 'myfile.txt' already exists

# If no storage servers are running
Alice> CREATE newfile.txt
Error: No storage servers available

# If all storage servers are at capacity (1000 files each)
Alice> CREATE yetanotherfile.txt
Error: All active storage servers failed to create file or are at full capacity
```

### Storage Server Connection Behavior

#### Disconnection Handling
When a storage server disconnects:
- The Name Server automatically detects the disconnection
- The storage server is marked as **inactive**
- Files stored on that server will **not appear** in VIEW commands
- New files will **not be created** on that server
- File creation automatically tries the next available active server

Example:
```bash
# With SS1 and SS2 connected
Alice> CREATE file1.txt
Success: File 'file1.txt' created successfully on storage server 'SS1'

Alice> VIEW
Files:
--> file1.txt

# Now SS1 disconnects (Ctrl+C on SS1 terminal)

Alice> VIEW
No files found.  # file1.txt not shown because SS1 is disconnected

Alice> CREATE file2.txt
Success: File 'file2.txt' created successfully on storage server 'SS2'
# Automatically used SS2 instead
```

#### Reconnection
When a storage server reconnects:
- Use `-reconnect` flag with the same ID
- The server is marked as **active** again
- Files stored on that server will **reappear** in VIEW commands
- The server can store new files again

Example:
```bash
# In SS1 terminal (after disconnection)
./ss_server -reconnect -id SS1

# Now in client
Alice> VIEW
Files:
--> file1.txt  # file1.txt is visible again
--> file2.txt
```

### Efficient File Search Implementation

The Name Server implements a **Trie (prefix tree)** data structure combined with an **LRU cache** for efficient file lookups:

#### Search Performance
- **Trie Search**: O(m) time complexity where m = filename length (vs O(n) linear search)
- **Cache Hit**: O(1) constant time for recently accessed files
- **Memory Efficient**: Shared prefixes reduce memory overhead

#### Three-Tier Search Strategy
1. **Cache Lookup** (Fastest): Check if file is in the 50-entry LRU cache
2. **Trie Search** (Fast): Search in Trie if not cached
3. **Linear Fallback** (Rare): Only used if Trie is out of sync

#### Cache Management
- **Size**: 50 most recently accessed files
- **Eviction**: Least Recently Used (LRU) policy
- **Auto-Invalidation**: Cache entries invalidated when files are deleted
- **Thread-Safe**: Protected by mutex for concurrent access

#### Example Performance
```bash
# First access - Trie search
Alice> CREATE bigfile.txt
[Trie insert: O(m)]

# Subsequent accesses - Cache hit
Alice> VIEW
[Cache hit: O(1) - file found instantly]

# After 50 other files accessed
Alice> VIEW
[Cache miss, Trie hit: O(m) - file found from Trie]
```

#### Logging
The system logs search performance:
- "Cache hit for file: filename" - File found in cache
- "Trie hit for file: filename" - File found in Trie
- "Linear search fallback for file: filename" - Rare fallback case

### Configuration Limits

- Maximum files per storage server: 1,000
- Maximum total files in system: 10,000
- Maximum storage servers: 50
- Maximum concurrent clients: 100
- Maximum users with access per file: 50

### Features Not Yet Implemented

The following features from the project specification are planned for future implementation:
- ADDACCESS/REMACCESS (managing access rights)
- EXEC operation (executing files)
- STREAM operation (streaming content)
- UNDO operation (reverting changes)

### Project Structure

```
.
├── common/              # Shared code and headers
│   ├── common.h        # Common definitions and message types
│   └── common.c        # Logging utilities
├── name_server/        # Name Server implementation
│   └── nm_server.c     # Main NM server code
├── client/             # Client implementation
│   └── client.c        # Client code
├── storage_server/     # Storage Server implementation
│   └── storage_server.c # Storage server code
├── Makefile            # Build configuration
└── README.md           # This file
```

## Cleaning Up

To remove all compiled files:
```bash
make clean
```

## Troubleshooting

**Port already in use:**
If you get a "bind: Address already in use" error, make sure no other Name Server is running:
```bash
pkill nm_server
```

**Connection refused:**
Make sure the Name Server is running before starting clients or storage servers.

**Duplicate ID error:**
If you see "Client/Storage Server with this ID already exists", use a different ID or use `-reconnect` flag.

