#ifndef ITEMS_DB_H
#define ITEMS_DB_H

#include <stddef.h>
#include <stdint.h>
#include "../../libmdbx/mdbx.h"
#include "../../include/ipc/shared_memory.h"

/**
 * Items Database System with libmdbx
 * 
 * Provides CRUD operations for items with auto-incrementing IDs:
 * - Thread-safe access coordination via shared memory mutex
 * - Auto-incrementing integer IDs
 * - Item name validation (max 16 characters)
 * - Proper libmdbx transaction management
 */

// Maximum item name length (16 chars + null terminator)
#define MAX_ITEM_NAME_LENGTH 16
#define MAX_ITEM_NAME_BYTES (MAX_ITEM_NAME_LENGTH + 1)

// Database configuration
#define ITEMS_DB_PATH "/home/splitdo/splitdo/new/unit_testing/db_replication_sync/data/items"
#define ITEMS_DB_MAX_SIZE (1024 * 1024 * 100)  // 100MB max database size

// Item structure
typedef struct {
    uint32_t id;                           // Auto-incrementing ID
    char name[MAX_ITEM_NAME_BYTES];       // Item name (max 16 chars + null)
} item_t;

// Database context
typedef struct {
    MDBX_env* env;                        // MDBX environment
    MDBX_dbi dbi;                         // Database instance
    uint32_t next_id;                     // Next available ID
    int is_initialized;                   // Initialization flag
} items_db_context_t;

// Error codes
typedef enum {
    ITEMS_DB_SUCCESS = 0,
    ITEMS_DB_ERROR_INVALID_PARAM = -1,
    ITEMS_DB_ERROR_INIT_FAILED = -2,
    ITEMS_DB_ERROR_NOT_FOUND = -3,
    ITEMS_DB_ERROR_ALREADY_EXISTS = -4,
    ITEMS_DB_ERROR_NAME_TOO_LONG = -5,
    ITEMS_DB_ERROR_INVALID_NAME = -6,
    ITEMS_DB_ERROR_TRANSACTION_FAILED = -7,
    ITEMS_DB_ERROR_ID_OVERFLOW = -8,
    ITEMS_DB_ERROR_DB_CORRUPTION = -9,
    ITEMS_DB_ERROR_OUT_OF_MEMORY = -10
} items_db_result_t;

// Item validation result
typedef struct {
    int is_valid;
    const char* error_message;
} item_validation_t;

/**
 * Initialize items database
 * @param ctx Database context to initialize
 * @return ITEMS_DB_SUCCESS or error code
 */
items_db_result_t items_db_init(items_db_context_t* ctx);

/**
 * Cleanup and close database
 * @param ctx Database context
 * @return ITEMS_DB_SUCCESS or error code
 */
items_db_result_t items_db_cleanup(items_db_context_t* ctx);

/**
 * Create a new item with auto-generated ID
 * @param ctx Database context
 * @param name Item name (max 16 characters)
 * @param created_item Output: created item with assigned ID
 * @return ITEMS_DB_SUCCESS or error code
 */
items_db_result_t items_db_create_item(items_db_context_t* ctx, 
                                      const char* name, 
                                      item_t* created_item);

/**
 * Create a new item with specific ID (for replication)
 * @param ctx Database context
 * @param item Item to create with specific ID and name
 * @return ITEMS_DB_SUCCESS or error code
 */
items_db_result_t items_db_create_item_with_id(items_db_context_t* ctx, 
                                              const item_t* item);

/**
 * Create a new item with specific ID (for replication) - NO MUTEX LOCKING
 * This version assumes the caller already holds the database mutex
 * @param ctx Database context
 * @param item Item to create with specific ID and name
 * @return ITEMS_DB_SUCCESS or error code
 */
items_db_result_t items_db_create_item_with_id_unsafe(items_db_context_t* ctx, 
                                                     const item_t* item);

/**
 * Get item by ID
 * @param ctx Database context
 * @param id Item ID
 * @param item Output: retrieved item
 * @return ITEMS_DB_SUCCESS or error code
 */
items_db_result_t items_db_get_item(items_db_context_t* ctx, 
                                   uint32_t id, 
                                   item_t* item);

/**
 * Delete item by ID
 * @param ctx Database context
 * @param id Item ID to delete
 * @return ITEMS_DB_SUCCESS or error code
 */
items_db_result_t items_db_delete_item(items_db_context_t* ctx, 
                                      uint32_t id);

/**
 * Delete item by ID - NO MUTEX LOCKING
 * This version assumes the caller already holds the database mutex
 * @param ctx Database context
 * @param id Item ID to delete
 * @return ITEMS_DB_SUCCESS or error code
 */
items_db_result_t items_db_delete_item_unsafe(items_db_context_t* ctx, 
                                             uint32_t id);

/**
 * List all items
 * @param ctx Database context
 * @param items Output: array of items (caller must free)
 * @param count Output: number of items returned
 * @return ITEMS_DB_SUCCESS or error code
 */
items_db_result_t items_db_list_items(items_db_context_t* ctx, 
                                     item_t** items, 
                                     size_t* count);

/**
 * Get total count of items
 * @param ctx Database context
 * @param count Output: total number of items
 * @return ITEMS_DB_SUCCESS or error code
 */
items_db_result_t items_db_count_items(items_db_context_t* ctx, 
                                      size_t* count);

/**
 * Check if item exists by ID
 * @param ctx Database context
 * @param id Item ID to check
 * @param exists Output: 1 if exists, 0 if not
 * @return ITEMS_DB_SUCCESS or error code
 */
items_db_result_t items_db_item_exists(items_db_context_t* ctx, 
                                      uint32_t id, 
                                      int* exists);

/**
 * Validate item name
 * @param name Item name to validate
 * @return Validation result with error details
 */
item_validation_t items_db_validate_name(const char* name);

/**
 * Get next available ID (internal function)
 * @param ctx Database context
 * @param next_id Output: next available ID
 * @return ITEMS_DB_SUCCESS or error code
 */
items_db_result_t items_db_get_next_id(items_db_context_t* ctx, 
                                      uint32_t* next_id);

/**
 * Update next ID sequence (internal function)
 * @param ctx Database context
 * @param next_id New next ID value
 * @return ITEMS_DB_SUCCESS or error code
 */
items_db_result_t items_db_update_next_id(items_db_context_t* ctx, 
                                         uint32_t next_id);

/**
 * Convert error code to human-readable string
 * @param error Error code
 * @return Error description string
 */
const char* items_db_error_string(items_db_result_t error);

/**
 * Print database statistics
 * @param ctx Database context
 */
void items_db_print_stats(items_db_context_t* ctx);

/**
 * Validate database integrity
 * @param ctx Database context
 * @return ITEMS_DB_SUCCESS if valid, error code if corrupted
 */
items_db_result_t items_db_validate_integrity(items_db_context_t* ctx);

/**
 * Create database directory if it doesn't exist
 * @param path Database path
 * @return ITEMS_DB_SUCCESS or error code
 */
items_db_result_t items_db_ensure_directory(const char* path);

/**
 * Set shared state for mutex coordination (call before init)
 * @param state Shared state pointer
 */
void items_db_set_shared_state(shared_state_t* state);

#endif // ITEMS_DB_H