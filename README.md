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

