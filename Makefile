# Compiler and flags
CC = gcc
CFLAGS = -Wall -Wextra -pthread -g
LDFLAGS = -pthread

# Directories
COMMON_DIR = common
NM_DIR = name_server

# Common object files
COMMON_OBJS = $(COMMON_DIR)/errors.o $(COMMON_DIR)/logging.o $(COMMON_DIR)/hashmap.o

# Name Server
NM_OBJS = $(NM_DIR)/main.o $(NM_DIR)/nm_server.o $(NM_DIR)/ss_manager.o $(NM_DIR)/client_manager.o
NM_TARGET = nm_server

# Default target
all: $(NM_TARGET)

# Name Server
$(NM_TARGET): $(NM_OBJS) $(COMMON_OBJS)
	$(CC) $(LDFLAGS) -o $@ $^

# Object file rules
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Clean
clean:
	rm -f $(COMMON_OBJS) $(NM_OBJS) $(NM_TARGET)
	rm -f *.log

run: $(NM_TARGET)
	./$(NM_TARGET)

# Phony targets
.PHONY: all clean run
