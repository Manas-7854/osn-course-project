# **Project TODO – Distributed File System**

A structured roadmap with completion tracking and implementation notes.

---

### **Part 1: Connection Establishment**

- [x] **Create NM (Name Manager) server**  
  - Manages all metadata  
  - Accepts SS (Storage Server) & client connections  
  - Maintains global file index  

- [x] **Create client and connect to NM server**  
  - Basic socket connection  
  - Client registration handshake  
  - Maintain client ID / username  

- [x] **Create Storage Server (SS) and connect to NM**  
  - SS registers itself  
  - Sends list of files on startup  
  - Sends heartbeat/ping to indicate it is alive  

- [x] **Allow multiple connections, disconnections, and reconnections**  
  - Maintain active connections set  
  - When SS disconnects → remove its files from index  
  - When SS reconnects → rebuild its file list  
  - When client disconnects → cleanup unnecessary state  

---

### **Part 2: File Creation, Viewing & Basic Functions**

- [x] **User must be able to create files**  
  - Client requests file creation  
  - NM selects SS to store file  
  - NM updates metadata  
  - SS creates the file physically  

- [] **User must be able to view the files**  (word count and character count is not working everything else is working)
  - NM returns list of all files currently present  
  - Filtered by access permissions (if applied)  

- [x] **Efficient search (Trie)**  
  **Trie approach:**  
  - Supports prefix search  
  - Useful for autocomplete or fuzzy search  

- [x] **User must be able to get metadata (additional information)**  
  - File owner  
  - File size  
  - Created at / modified at  
  - Permissions  
  - List of SS nodes containing replica  

- [x] **User must be able to delete the file (if authorized)**  
  - NM checks permissions  
  - NM instructs SS to delete  
  - NM removes file from metadata index  

- [x] **List users**  
  - Return list of active and registered user IDs  
  - Include online/offline status  

---

### **Part 3: Reading and Streaming**

- [x] **Read contents of a specific file**  
  - Line-by-line or whole content fetch  
  - NM resolves which SS holds the file  
  - SS sends content  

- [x] **Stream contents of a specific file**  
  - Word-by-word streaming with 0.1 second delay
  - Direct client-to-storage-server connection
  - TCP 3-way handshake for connection establishment
  - TCP 4-way handshake for proper connection teardown
  - Graceful error handling if SS disconnects mid-stream  

---

### **Part 4: Writing & Access Controls**

- [ ] **Implement access controls**  
  - Read / Write / Execute  
  - File owner + permission matrix  
  - ACL (Access Control List) or UNIX-like model  
  - Store permissions within NM metadata  

- [x] **Write to a file (with concurrency)**  
  - Locking mechanism  
    - Exclusive lock (write lock)  
    - Shared locks (read lock)  
  - SS implements file modification  
  - NM handles lock coordination  

- [ ] **Undo change**  
  - Versioning  
  - Store previous file states  
  - Allow rollback to last stable version  

- [x] **Execute a file**  
  - Users with read access can execute files
  - NM retrieves file content from SS
  - Commands executed on Name Server using popen()
  - Output piped back to client interface
  - Exit status tracked and reported

- [ ] **Modify access controls of the file**  
  - Owner or admin can update RWX permissions  
  - NM updates metadata  

- [ ] **Undo a change (permission changes)**  
  - Track permission modification history  
  - Revert to previous ACL  

---

### **Other Deliverables**

- [ ] **Logging**  (partially done)
  - Connection events  
  - File creation/deletion  
  - Read/write operations  
  - Errors  
  - Stored centrally on NM  

- [ ] **Error handling**  (partially done)
  - SS/NM connection drops  
  - File not found  
  - Permission denied  
  - Corrupted data  
  - Retry mechanism  

---

### **Bonus Functionalities (Optional but impressive)**

- [ ] **Requesting access**  
  - Users can request read/write access  
  - Owner receives notification  
  - Approve/deny workflow  

- [ ] **Checkpoints**  
  - Safe save points  
  - Auto-restore in case of crash  
  - Useful for long operations  

- [ ] **Folders**  
  - Directory tree  
  - Path-based search (e.g., `/home/user/abc.txt`)  
  - Implemented using hierarchical trie or nested hashmaps  

- [ ] **Fault tolerance**  
  - File replication on multiple SS  
  - Automatic failover  
  - Heartbeat monitoring  
  - NM detects dead SS and reroutes clients  

## errors
- [ ] Fix second user printing problems
  - VIEW -a -l should give all files, only gives files created by second user
  - VIEW is inconsistent