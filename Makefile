# Database Replication Sync Server Makefile
#
# Build system for multi-process HTTP server with database replication

CC = gcc
CFLAGS = -Wall -Wextra -std=c99 -O2 -g -DBORINGSSL_PREFIX=USOCKETS_BSSL

# libmdbx configuration (using existing build)
LIBMDBX_PATH = ../../libmdbx
LIBMDBX_INCLUDES = -I$(LIBMDBX_PATH)
LIBMDBX_LDFLAGS = -L$(LIBMDBX_PATH)/build -lmdbx -Wl,-rpath,$(LIBMDBX_PATH)/build

# uSockets configuration (using existing build with SSL for HTTPS support)
USOCKETS_PATH = ../../uSockets
USOCKETS_INCLUDES = -I$(USOCKETS_PATH)/src
USOCKETS_LDFLAGS = $(USOCKETS_PATH)/uSockets.a $(USOCKETS_PATH)/boringssl_safe/build/ssl/libssl.a $(USOCKETS_PATH)/boringssl_safe/build/crypto/libcrypto.a -lpthread -ldl -lstdc++ -lz -lm -lrt

# Additional libraries
LDFLAGS = -lcjson

# Architecture-specific page allocator
ARCH_PATH = ../page_allocators/hetzner/ccx/milan_zen_3
CFLAGS += -DARCH_PATH=\"$(ARCH_PATH)\" -I$(ARCH_PATH)

# Include directories  
INCLUDES = -I../../include -I$(ARCH_PATH) $(LIBMDBX_INCLUDES) $(USOCKETS_INCLUDES)

# Source directories
SRC_DIR = ../../src
IPC_SRC = $(SRC_DIR)/ipc
UNIT_SRC = .

# Object files
OBJECTS = \
	server_new.o \
	items_db.o \
	sync_protocol.o \
	$(IPC_SRC)/shared_memory.o \
	$(IPC_SRC)/machine_detection.o \
	$(ARCH_PATH)/page_allocator.o

# Main target
TARGET = server

# Default target
all: check-deps $(TARGET)

# Check dependencies
check-deps:
	@echo "🔍 Checking dependencies..."
	@if [ ! -f "$(USOCKETS_PATH)/uSockets.a" ]; then \
		echo "❌ uSockets not built. Run: cd $(USOCKETS_PATH) && make"; \
		exit 1; \
	fi
	@if [ ! -f "$(LIBMDBX_PATH)/build/libmdbx.so" ] && [ ! -f "$(LIBMDBX_PATH)/build/libmdbx.a" ]; then \
		echo "❌ libmdbx not found. Please build it first:"; \
		echo "   cd $(LIBMDBX_PATH) && make"; \
		exit 1; \
	fi
	@pkg-config --exists libcjson || { echo "❌ libcjson not found. Install with: sudo apt install libcjson-dev"; exit 1; }
	@echo "✅ Dependencies OK"

# Main executable
$(TARGET): $(OBJECTS)
	@echo "🔗 Linking $(TARGET)..."
	$(CC) -o $@ $^ $(USOCKETS_LDFLAGS) $(LIBMDBX_LDFLAGS) $(LDFLAGS)
	@echo "✅ Build complete: $(TARGET)"

# Server main file
server_new.o: server_new.c items_db.h
	@echo "🔨 Compiling server_new.c..."
	$(CC) $(CFLAGS) $(INCLUDES) -c server_new.c -o $@

# Items database
items_db.o: items_db.c items_db.h
	@echo "🔨 Compiling items_db.c..."
	$(CC) $(CFLAGS) $(INCLUDES) -c items_db.c -o $@

# Local sync protocol (robust 32-byte version)
sync_protocol.o: sync_protocol.c sync_protocol.h
	@echo "🔨 Compiling local sync_protocol.c..."
	$(CC) $(CFLAGS) $(INCLUDES) -c sync_protocol.c -o $@

# Machine detection
$(IPC_SRC)/machine_detection.o: $(IPC_SRC)/machine_detection.c
	@echo "🔨 Compiling machine_detection.c..."
	$(CC) $(CFLAGS) $(INCLUDES) -c $(IPC_SRC)/machine_detection.c -o $@

# IPC shared memory
$(IPC_SRC)/shared_memory.o: $(IPC_SRC)/shared_memory.c
	@echo "🔨 Compiling shared_memory.c..."
	$(CC) $(CFLAGS) $(INCLUDES) -c $(IPC_SRC)/shared_memory.c -o $@

# Milan Zen3 page allocator
$(ARCH_PATH)/page_allocator.o: $(ARCH_PATH)/page_allocator.c
	@echo "🔨 Compiling page_allocator.c..."
	$(CC) $(CFLAGS) $(INCLUDES) -c $(ARCH_PATH)/page_allocator.c -o $@



# Clean build artifacts
clean:
	@echo "🧹 Cleaning build artifacts..."
	rm -f $(TARGET) *.o $(IPC_SRC)/*.o $(ARCH_PATH)/*.o
	rm -f server server_new
	@echo "✅ Clean complete"

# Create database directory
setup:
	@echo "📁 Setting up database directory..."
	mkdir -p data/items
	@echo "✅ Setup complete"

# Initialize database directories (run this first on new servers)
init_data:
	@echo "🚀 Initializing database environment..."
	@./scripts/init_data.sh
	@echo "✅ Database initialization complete"

# Run server
run: $(TARGET)
	@echo "🚀 Starting server..."
	./$(TARGET)

# Test endpoints (requires server to be running)
test:
	@echo "🧪 Testing API endpoints..."
	@echo "GET /api/v1/items:"
	@curl -s http://localhost:2053/api/v1/items | python3 -m json.tool || echo "No items or server not running"
	@echo "\\nPOST /api/v1/items (create test item):"
	@curl -s -X POST http://localhost:2053/api/v1/items -H "Content-Type: application/json" -d '{"name":"test_item"}' | python3 -m json.tool || echo "Failed to create item"
	@echo "\\nGET /api/v1/items (after create):"
	@curl -s http://localhost:2053/api/v1/items | python3 -m json.tool || echo "Failed to list items"

# Debug build
debug: CFLAGS += -DDEBUG -g
debug: $(TARGET)

# Help target
help:
	@echo "Database Replication Sync Server Build System"
	@echo "=============================================="
	@echo ""
	@echo "Targets:"
	@echo "  all     - Build the server (default)"
	@echo "  clean   - Remove build artifacts"
	@echo "  setup   - Create database directory"
	@echo "  run     - Build and run the server"
	@echo "  test    - Test API endpoints (server must be running)"
	@echo "  debug   - Build with debug symbols"
	@echo "  help    - Show this help message"
	@echo ""
	@echo "Dependencies:"
	@echo "  - libmdbx (database)"
	@echo "  - libusockets (networking)"
	@echo "  - pthread (threading)"
	@echo "  - Milan Zen3 page allocator"

.PHONY: all clean setup run test debug help check-deps