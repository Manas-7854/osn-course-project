# Makefile for Docs++ Project

CC = gcc
CFLAGS = -Wall -Wextra -pthread -g
COMMON_DIR = common
CLIENT_DIR = client
NM_DIR = name_server
SS_DIR = storage_server

# Object files
COMMON_OBJ = $(COMMON_DIR)/common.o

# Executables
NM_SERVER = nm_server
CLIENT = docs_client
SS = ss_server

.PHONY: all clean client nm_server storage_server

all: $(NM_SERVER) $(CLIENT) $(SS)

# Common object
$(COMMON_OBJ): $(COMMON_DIR)/common.c $(COMMON_DIR)/common.h
	$(CC) $(CFLAGS) -c $(COMMON_DIR)/common.c -o $(COMMON_OBJ)

# Name Server
$(NM_SERVER): $(NM_DIR)/nm_server.c $(COMMON_OBJ)
	$(CC) $(CFLAGS) $(NM_DIR)/nm_server.c $(COMMON_OBJ) -o $(NM_SERVER)

# Client
$(CLIENT): $(CLIENT_DIR)/client.c $(COMMON_OBJ)
	$(CC) $(CFLAGS) $(CLIENT_DIR)/client.c $(COMMON_OBJ) -o $(CLIENT)

# Storage Server
$(SS): $(SS_DIR)/storage_server.c $(COMMON_OBJ)
	$(CC) $(CFLAGS) $(SS_DIR)/storage_server.c $(COMMON_OBJ) -o $(SS)

# Individual targets
nm_server: $(NM_SERVER)
client: $(CLIENT)
storage_server: $(SS)

clean:
	rm -f $(COMMON_OBJ) $(NM_SERVER) $(CLIENT) $(SS)
	rm -rf storage_ss*
	rm -f *.log

help:
	@echo "Docs++ Build System"
	@echo "==================="
	@echo "Targets:"
	@echo "  all            - Build all components (default)"
	@echo "  nm_server      - Build Name Server only"
	@echo "  client         - Build Client only"
	@echo "  storage_server - Build Storage Server only"
	@echo "  clean          - Remove all build artifacts"
	@echo "  help           - Show this help message"
	@echo ""
	@echo "Usage Examples:"
	@echo "  make"
	@echo "  make clean"
	@echo "  make nm_server"
	@echo ""
	@echo "Running the system:"
	@echo "  1. Start Name Server:        ./nm_server"
	@echo "  2. Start Storage Server:     ./ss_server -id SS1 -path ./storage_ss1"
	@echo "  3. Start Client:             ./docs_client -u Alice"
