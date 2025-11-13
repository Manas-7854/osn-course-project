# Docs++ Project Roadmap

**Team Members:** Aviral & Manas  

---

## Project Overview

Build a simplified distributed document system (like Google Docs) with:
- **User Clients** - Multiple concurrent users
- **Name Server (NM)** - Central coordinator (single instance)
- **Storage Servers (SS)** - Multiple servers for file storage

**Total Points:** 200 base + 50 bonus = 250 marks

---

## Work Distribution Strategy

### Division Philosophy
- **Aviral:** Name Server (NM) + Client-NM Integration
- **Manas:** Storage Server (SS) + Client-SS Integration
- **Shared:** Client Interface, Testing, Documentation

This division ensures each person owns a complete component while collaborating on integration points.

---

## Phase 1: Setup & Core Architecture (Day 1-2)

### Both (Together - 4 hours)
- [x] Read and understand complete project requirements
- [ ] Set up development environment
  - Install necessary libraries (POSIX C libraries)
  - Set up version control workflows
  - Create project directory structure
- [ ] Define communication protocols
  - Message formats between Client-NM
  - Message formats between NM-SS
  - Message formats between Client-SS
  - Error code definitions (universal error codes)
  - Packet structures for all operations
- [ ] Design data structures
  - File metadata structure
  - User access control lists
  - Server information structure
  - Lock/semaphore mechanisms

**Deliverable:** `design_doc.md` with all protocols, structures, and interfaces documented

---

## Phase 2: Core Components Development (Day 2-4)

### Aviral: Name Server Development (30 hours)

#### 2.1 Basic NM Setup (4 hours)
- [ ] Initialize Name Server with TCP socket
- [ ] Accept connections from multiple clients
- [ ] Accept connections from multiple storage servers
- [ ] Implement multi-threading for concurrent client handling
- [ ] Set up logging mechanism (timestamp, IP, port, operations)

#### 2.2 Storage Server Management (5 hours)
- [ ] Receive and store SS registration data (IP, ports, file list)
- [ ] Implement efficient data structure for SS lookup (HashMap/Trie)
- [ ] Handle dynamic SS addition during runtime
- [ ] Maintain file-to-SS mapping
- [ ] Implement SS failure detection (heartbeat/timeout mechanism)

#### 2.3 Client Management (4 hours)
- [ ] Receive client registration (username, IP, ports)
- [ ] Maintain active client list
- [ ] Store user-file access mappings
- [ ] Implement user authentication/authorization checks

#### 2.4 File Operations Routing (8 hours)
- [ ] **VIEW** - Query and return file lists based on flags (-a, -l, -al)
  - Aggregate files from all SSs
  - Filter based on user access
  - Format detailed information (-l flag)
- [ ] **CREATE** - Route to appropriate SS, update mappings
- [ ] **DELETE** - Route to SS, update mappings, clear access lists
- [ ] **INFO** - Return file metadata from local cache
- [ ] **LIST** - Return all registered users
- [ ] **ADDACCESS/REMACCESS** - Update access control lists locally

#### 2.5 Advanced Features (6 hours)
- [ ] **EXEC** - Receive file content from SS, execute shell commands, pipe output to client
- [ ] Implement efficient search with caching (LRU cache for recent searches)
- [ ] Cache invalidation on file modifications
- [ ] Handle READ/WRITE/STREAM by returning SS address to client

#### 2.6 Error Handling & Logging (3 hours)
- [ ] Implement all error codes
- [ ] Log all requests, acknowledgments, responses
- [ ] Display operation status in terminal

---

### Manas: Storage Server Development (30 hours)

#### 2.1 Basic SS Setup (4 hours)
- [ ] Initialize Storage Server with TCP sockets
- [ ] Connect to Name Server and register (send IP, ports, file list)
- [ ] Accept connections from clients
- [ ] Implement multi-threading for concurrent operations
- [ ] Set up logging mechanism

#### 2.2 File System Operations (6 hours)
- [ ] **CREATE** - Create empty file, acknowledge to NM
- [ ] **DELETE** - Remove file from disk, acknowledge to NM
- [ ] **READ** - Read and return complete file content to client
- [ ] Implement data persistence (all files stored on disk)
- [ ] Handle file I/O efficiently

#### 2.3 Write Operations with Locking (10 hours)
- [ ] **WRITE** - Implement sentence-level locking mechanism
  - Parse WRITE command with sentence_number
  - Lock specific sentence (prevent concurrent edits)
  - Handle multiple word index updates in single WRITE session
  - Handle sentence delimiters (. ! ?) mid-update
  - Update sentence indices after each write completion
  - Use temporary swap file strategy for atomic writes
  - Release lock on ETIRW command
- [ ] Implement concurrent read-write handling
  - Multiple readers allowed
  - Exclusive writer per sentence
  - Proper semaphore/mutex usage

#### 2.4 Undo Mechanism (4 hours)
- [ ] Maintain write history (last state before modification)
- [ ] **UNDO** - Revert file to previous state
- [ ] Store only one level of undo per file
- [ ] Handle undo across different users

#### 2.5 Streaming Feature (3 hours)
- [ ] **STREAM** - Send file content word-by-word
- [ ] Implement 0.1 second delay between words
- [ ] Send STOP packet at end
- [ ] Handle client disconnection gracefully

#### 2.6 Metadata Management (3 hours)
- [ ] Store file metadata (owner, timestamps, size, access list)
- [ ] Update metadata on file operations
- [ ] Send metadata to NM on request
- [ ] Calculate word count, character count dynamically

---

## Phase 3: Client Development (Day 3-4)

### Aviral: Client-NM Operations (8 hours)
- [ ] Client initialization (ask username, connect to NM)
- [ ] Implement command parser for all operations
- [ ] **VIEW** (with -a, -l, -al flags)
- [ ] **LIST** users
- [ ] **CREATE** file
- [ ] **DELETE** file
- [ ] **INFO** file
- [ ] **ADDACCESS** / **REMACCESS**
- [ ] **EXEC** file
- [ ] Format and display responses from NM

### Manas: Client-SS Operations (8 hours)
- [ ] Establish direct connection to SS (using address from NM)
- [ ] **READ** file from SS
- [ ] **WRITE** file to SS
  - Implement interactive WRITE session
  - Handle ETIRW termination
  - Show appropriate errors (locked sentence, invalid indices)
- [ ] **STREAM** file from SS
  - Display word-by-word with delay
  - Handle mid-stream SS failure
- [ ] **UNDO** file operation
- [ ] Handle all SS error responses

### Both: Client Polish (4 hours)
- [ ] Implement user-friendly command interface
- [ ] Add input validation
- [ ] Improve error message display
- [ ] Add help command/documentation
- [ ] Handle graceful shutdown

---

## Phase 4: Integration & Testing (Day 4-5)

### Aviral: NM-SS Integration
- [ ] Test SS registration and file list updates
- [ ] Test CREATE/DELETE routing to SS
- [ ] Test EXEC command (SS → NM → Client pipeline)
- [ ] Verify access control enforcement
- [ ] Test efficient search and caching

### Manas: Client-SS Direct Communication
- [ ] Test READ operation flow
- [ ] Test WRITE with concurrent access scenarios
- [ ] Test sentence locking mechanism
- [ ] Test STREAM with various file sizes
- [ ] Verify UNDO functionality

### Both: End-to-End Testing (12 hours)
- [ ] Test multiple concurrent clients
- [ ] Test file access control scenarios
- [ ] Test concurrent read-write on same file
- [ ] Test concurrent writes to different sentences
- [ ] Test concurrent writes to same sentence (locking)
- [ ] Test SS dynamic addition during runtime
- [ ] Test error scenarios:
  - Unauthorized access attempts
  - File not found
  - Invalid indices in WRITE
  - Locked sentence write attempts
  - SS failure during operations
- [ ] Performance testing with large files
- [ ] Stress testing with many concurrent operations

---

## Phase 5: Advanced Features & Polish (Day 5-6)

### Aviral: NM Optimizations
- [ ] Fine-tune caching mechanism
- [ ] Optimize search algorithms (ensure < O(N))
- [ ] Improve logging format
- [ ] Handle edge cases in access control
- [ ] Code cleanup and documentation

### Manas: SS Robustness
- [ ] Ensure data persistence across restarts
- [ ] Optimize concurrent access handling
- [ ] Add comprehensive error handling
- [ ] Test sentence delimiter edge cases
- [ ] Code cleanup and documentation

### Both: Final Integration
- [ ] Complete system testing
- [ ] Bug fixes
- [ ] Code review and refactoring
- [ ] Write comprehensive README
- [ ] Add code comments
- [ ] Prepare demo scenarios

---

## Bonus Features (Optional - If Time Permits)

### Aviral Takes Lead:
- [ ] **[10] Hierarchical Folder Structure** (6 hours)
  - CREATEFOLDER, MOVE, VIEWFOLDER commands
  - Update NM routing logic for folders
- [ ] **[5] Requesting Access** (3 hours)
  - Request queue management in NM
  - Approval/rejection mechanism

### Manas Takes Lead:
- [ ] **[15] Checkpoints** (8 hours)
  - CHECKPOINT, VIEWCHECKPOINT, REVERT, LISTCHECKPOINTS
  - Multiple version storage in SS
- [ ] **[15] Fault Tolerance** (10 hours)
  - Implement replication across SSs
  - Asynchronous write replication
  - SS failure detection and recovery

### Discuss Together:
- [ ] **[5] The Unique Factor** - Brainstorm innovative features

---

## Daily Milestones

### Day 1 (Nov 12)
- Complete Phase 1 (Setup & Architecture)
- Start Phase 2 core development

### Day 2 (Nov 13)
- Aviral: Complete NM basic setup + SS management
- Manas: Complete SS basic setup + file operations
- Evening: Sync up on protocols

### Day 3 (Nov 14)
- Aviral: Complete NM file routing + start client
- Manas: Complete SS write operations + start client
- Evening: Integration checkpoint

### Day 4 (Nov 15)
- Complete Phase 2 and Phase 3
- Start integration testing
- Fix critical bugs

### Day 5 (Nov 16)
- Complete integration testing
- Start Phase 5 optimizations
- Attempt 1-2 bonus features if time permits

### Day 6 (Nov 17)
- Final testing and bug fixes
- Documentation and code cleanup
- Prepare submission
- Buffer for unexpected issues

### Day 7 (Nov 18)
- Final review and submission
- Keep buffer time for last-minute fixes

---

## Communication & Collaboration

### Daily Standup (15 mins)
- What did I complete yesterday?
- What will I work on today?
- Any blockers?

### Integration Points (Require Both)
1. Protocol definitions (Day 1)
2. Client interface (Day 3-4)
3. End-to-end testing (Day 4-5)
4. Final integration (Day 5-6)

### Code Review
- Review each other's code before integration
- Focus on: correctness, error handling, edge cases
- Use Git for version control (commit frequently)

---

## Technical Guidelines

### For Aviral (Name Server)
- Use efficient data structures: HashMap for O(1) file lookup
- Implement Trie for prefix-based file search
- Use LRU cache for recent searches (linkedlist + hashmap)
- Multi-threading: pthread for concurrent client handling
- Logging: Write to `nameserver.log` with timestamps

### For Manas (Storage Server)
- File locking: Use pthread mutexes/semaphores per sentence
- Atomic writes: Write to `.tmp` file, then rename
- Metadata: Store in separate `.meta` files or JSON
- Undo: Keep `.backup` copy before each write
- Streaming: Use usleep(100000) for 0.1s delay

### Common Tools
- TCP Sockets: `socket()`, `bind()`, `listen()`, `accept()`, `connect()`
- Multi-threading: `pthread_create()`, `pthread_join()`, `pthread_mutex_*`
- File I/O: `open()`, `read()`, `write()`, `close()`, `fopen()`, `fread()`, `fwrite()`
- Debugging: Wireshark for packet inspection, GDB for debugging
- Testing: Use `netcat` for stub clients/servers

---

## Risk Management

### High Risk Items
1. **Concurrent write handling** - Most complex, start early
2. **Sentence locking mechanism** - Critical for correctness
3. **Integration testing** - Allocate sufficient time
4. **Edge cases in WRITE** - Delimiter handling needs care

### Mitigation
- Start high-risk items early
- Build testable modules
- Incremental integration (don't integrate everything at once)
- Keep buffer time in schedule

---

## Grading Checklist (200 marks + 50 bonus)

### User Functionalities (150 marks)
- [ ] [10] VIEW with flags
- [ ] [10] READ
- [ ] [10] CREATE
- [ ] [30] WRITE (most complex!)
- [ ] [15] UNDO
- [ ] [10] INFO
- [ ] [10] DELETE
- [ ] [15] STREAM
- [ ] [10] LIST
- [ ] [15] Access Control (ADDACCESS/REMACCESS)
- [ ] [15] EXEC

### System Requirements (40 marks)
- [ ] [10] Data Persistence
- [ ] [5] Access Control
- [ ] [5] Logging
- [ ] [5] Error Handling
- [ ] [15] Efficient Search (<O(N) with caching)

### Specifications (10 marks)
- [ ] Proper initialization
- [ ] NM functionality
- [ ] SS functionality
- [ ] Client functionality

---

## Resources Checklist

- [ ] Review all provided links in project doc
- [ ] Set up Wireshark for debugging
- [ ] Familiarize with POSIX C libraries
- [ ] Study socket programming examples
- [ ] Understand multi-threading concepts
- [ ] Review file locking mechanisms

---

## Success Criteria

✅ **Minimum Viable Product (160+ marks)**
- All core functionalities working
- Multiple concurrent clients supported
- Basic error handling
- Data persistence

✅ **Target Score (180+ marks)**
- All required features working smoothly
- Efficient search and caching
- Comprehensive error handling
- Good code quality

✅ **Stretch Goal (200+ marks)**
- All requirements + 1-2 bonus features
- Excellent code organization
- Thorough testing
- Innovative unique factor

---

## Notes & Assumptions

- Assume NM IP and port are publicly known
- NM failure = system down (out of scope)
- File size: No limits (handle efficiently)
- Word definition: ASCII characters without spaces
- Sentence delimiter: . ! ? (even mid-word like "e.g.")
- Command format: Flexible, maintain functionality

---

## Contact & Doubts

- [Questions Doc](https://hackmd.io/@osn-monsoon-2025/BJZtYxV6ex/edit)
- [Answers Doc](https://hackmd.io/@osn-monsoon-2025/r1vVieV6le)

---

**Let's build this! Good luck, Aviral and Manas! 🚀**

---

## Quick Reference: Who Does What

| Component | Primary Owner | Backup/Support |
|-----------|---------------|----------------|
| Name Server Core | Aviral | Manas |
| Storage Server Core | Manas | Aviral |
| Client-NM Interface | Aviral | Manas |
| Client-SS Interface | Manas | Aviral |
| Protocol Design | Both | Both |
| Integration Testing | Both | Both |
| Documentation | Both | Both |
| WRITE mechanism | Manas | Aviral |
| Access Control | Aviral | Manas |
| Efficient Search/Cache | Aviral | Manas |
| Sentence Locking | Manas | Aviral |

