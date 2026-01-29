#define _GNU_SOURCE
#include "items_db.h"
#include "../../include/ipc/shared_memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <ctype.h>
#include <libgen.h>

// Special keys for metadata
#define NEXT_ID_KEY "__next_id"
#define METADATA_PREFIX "__"

// Global database context (for mutex coordination)
static shared_state_t* g_shared_state = NULL;

/**
 * Set shared state for mutex coordination
 */
void items_db_set_shared_state(shared_state_t* state) {
    g_shared_state = state;
}

/**
 * Create database directory if it doesn't exist
 */
items_db_result_t items_db_ensure_directory(const char* path) {
    if (path == NULL) {
        return ITEMS_DB_ERROR_INVALID_PARAM;
    }
    
    struct stat st;
    if (stat(path, &st) == 0) {
        if (S_ISDIR(st.st_mode)) {
            return ITEMS_DB_SUCCESS; // Directory already exists
        } else {
            return ITEMS_DB_ERROR_INIT_FAILED; // Path exists but is not a directory
        }
    }
    
    // Create directory recursively
    char* path_copy = strdup(path);
    if (path_copy == NULL) {
        return ITEMS_DB_ERROR_OUT_OF_MEMORY;
    }
    
    char* dir = dirname(path_copy);
    if (strcmp(dir, ".") != 0 && strcmp(dir, "/") != 0) {
        items_db_result_t result = items_db_ensure_directory(dir);
        if (result != ITEMS_DB_SUCCESS) {
            free(path_copy);
            return result;
        }
    }
    
    if (mkdir(path, 0755) != 0 && errno != EEXIST) {
        free(path_copy);
        return ITEMS_DB_ERROR_INIT_FAILED;
    }
    
    free(path_copy);
    return ITEMS_DB_SUCCESS;
}

/**
 * Initialize items database
 */
items_db_result_t items_db_init(items_db_context_t* ctx) {
    if (ctx == NULL) {
        return ITEMS_DB_ERROR_INVALID_PARAM;
    }
    
    memset(ctx, 0, sizeof(items_db_context_t));
    
    // Ensure database directory exists
    items_db_result_t dir_result = items_db_ensure_directory(ITEMS_DB_PATH);
    if (dir_result != ITEMS_DB_SUCCESS) {
        return dir_result;
    }
    
    // Create MDBX environment
    int rc = mdbx_env_create(&ctx->env);
    if (rc != MDBX_SUCCESS) {
        return ITEMS_DB_ERROR_INIT_FAILED;
    }
    
    // Set maximum database size
    rc = mdbx_env_set_geometry(ctx->env, ITEMS_DB_MAX_SIZE, ITEMS_DB_MAX_SIZE, ITEMS_DB_MAX_SIZE, -1, -1, -1);
    if (rc != MDBX_SUCCESS) {
        mdbx_env_close(ctx->env);
        return ITEMS_DB_ERROR_INIT_FAILED;
    }
    
    // Open database
    rc = mdbx_env_open(ctx->env, ITEMS_DB_PATH, MDBX_ACCEDE, 0644);
    if (rc != MDBX_SUCCESS) {
        mdbx_env_close(ctx->env);
        return ITEMS_DB_ERROR_INIT_FAILED;
    }
    
    // Begin transaction to open DBI
    MDBX_txn* txn;
    rc = mdbx_txn_begin(ctx->env, NULL, 0, &txn);
    if (rc != MDBX_SUCCESS) {
        mdbx_env_close(ctx->env);
        return ITEMS_DB_ERROR_INIT_FAILED;
    }
    
    // Open/create database instance
    rc = mdbx_dbi_open(txn, NULL, MDBX_CREATE, &ctx->dbi);
    if (rc != MDBX_SUCCESS) {
        mdbx_txn_abort(txn);
        mdbx_env_close(ctx->env);
        return ITEMS_DB_ERROR_INIT_FAILED;
    }
    
    // Initialize next_id if it doesn't exist
    MDBX_val key = {(void*)NEXT_ID_KEY, strlen(NEXT_ID_KEY)};
    MDBX_val data;
    
    rc = mdbx_get(txn, ctx->dbi, &key, &data);
    if (rc == MDBX_NOTFOUND) {
        // Initialize with ID 1
        ctx->next_id = 1;
        data.iov_base = &ctx->next_id;
        data.iov_len = sizeof(ctx->next_id);
        
        rc = mdbx_put(txn, ctx->dbi, &key, &data, 0);
        if (rc != MDBX_SUCCESS) {
            mdbx_txn_abort(txn);
            mdbx_env_close(ctx->env);
            return ITEMS_DB_ERROR_INIT_FAILED;
        }
    } else if (rc == MDBX_SUCCESS) {
        // Load existing next_id
        if (data.iov_len == sizeof(uint32_t)) {
            ctx->next_id = *(uint32_t*)data.iov_base;
        } else {
            mdbx_txn_abort(txn);
            mdbx_env_close(ctx->env);
            return ITEMS_DB_ERROR_DB_CORRUPTION;
        }
    } else {
        mdbx_txn_abort(txn);
        mdbx_env_close(ctx->env);
        return ITEMS_DB_ERROR_INIT_FAILED;
    }
    
    // Commit transaction
    rc = mdbx_txn_commit(txn);
    if (rc != MDBX_SUCCESS) {
        mdbx_env_close(ctx->env);
        return ITEMS_DB_ERROR_INIT_FAILED;
    }
    
    ctx->is_initialized = 1;
    
    printf("✅ Items database initialized successfully (next_id: %u)\n", ctx->next_id);
    return ITEMS_DB_SUCCESS;
}

/**
 * Cleanup and close database
 */
items_db_result_t items_db_cleanup(items_db_context_t* ctx) {
    if (ctx == NULL || !ctx->is_initialized) {
        return ITEMS_DB_ERROR_INVALID_PARAM;
    }
    
    mdbx_env_close(ctx->env);
    ctx->env = NULL;
    ctx->is_initialized = 0;
    
    printf("✅ Items database closed successfully\n");
    return ITEMS_DB_SUCCESS;
}

/**
 * Validate item name
 */
item_validation_t items_db_validate_name(const char* name) {
    item_validation_t result = {0, NULL};
    
    if (name == NULL) {
        result.error_message = "Name cannot be null";
        return result;
    }
    
    size_t len = strlen(name);
    if (len == 0) {
        result.error_message = "Name cannot be empty";
        return result;
    }
    
    if (len > MAX_ITEM_NAME_LENGTH) {
        result.error_message = "Name too long (max 16 characters)";
        return result;
    }
    
    // Check for null bytes in the middle of the string
    if (memchr(name, '\0', len) != NULL) {
        result.error_message = "Name cannot contain null bytes";
        return result;
    }
    
    // Check for invalid characters (strict validation)
    for (size_t i = 0; i < len; i++) {
        char c = name[i];
        if (!isalnum(c) && c != '_' && c != '-' && c != '.' && c != ' ') {
            result.error_message = "Name contains invalid characters (only alphanumeric, _, -, ., space allowed)";
            return result;
        }
        
        // No control characters
        if (iscntrl(c)) {
            result.error_message = "Name cannot contain control characters";
            return result;
        }
    }
    
    // Check for metadata prefix
    if (strncmp(name, METADATA_PREFIX, strlen(METADATA_PREFIX)) == 0) {
        result.error_message = "Name cannot start with reserved prefix";
        return result;
    }
    
    result.is_valid = 1;
    return result;
}

/**
 * Get next available ID (with mutex protection)
 */
items_db_result_t items_db_get_next_id(items_db_context_t* ctx, uint32_t* next_id) {
    if (ctx == NULL || !ctx->is_initialized || next_id == NULL) {
        return ITEMS_DB_ERROR_INVALID_PARAM;
    }
    
    // Lock database mutex if shared state is available
    if (g_shared_state != NULL) {
        shared_memory_result_t mutex_result = shared_memory_lock_database(g_shared_state);
        if (mutex_result != SHARED_MEMORY_SUCCESS) {
            return ITEMS_DB_ERROR_TRANSACTION_FAILED;
        }
    }
    
    MDBX_txn* txn;
    int rc = mdbx_txn_begin(ctx->env, NULL, MDBX_TXN_READWRITE, &txn);
    if (rc != MDBX_SUCCESS) {
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    // Get current next_id
    MDBX_val key = {(void*)NEXT_ID_KEY, strlen(NEXT_ID_KEY)};
    MDBX_val data;
    
    rc = mdbx_get(txn, ctx->dbi, &key, &data);
    if (rc != MDBX_SUCCESS || data.iov_len != sizeof(uint32_t)) {
        mdbx_txn_abort(txn);
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_DB_CORRUPTION;
    }
    
    uint32_t current_id = *(uint32_t*)data.iov_base;
    
    // Check for overflow
    if (current_id == UINT32_MAX) {
        mdbx_txn_abort(txn);
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_ID_OVERFLOW;
    }
    
    // Increment and update
    uint32_t new_next_id = current_id + 1;
    data.iov_base = &new_next_id;
    data.iov_len = sizeof(new_next_id);
    
    rc = mdbx_put(txn, ctx->dbi, &key, &data, 0);
    if (rc != MDBX_SUCCESS) {
        mdbx_txn_abort(txn);
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    rc = mdbx_txn_commit(txn);
    if (rc != MDBX_SUCCESS) {
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    ctx->next_id = new_next_id;
    *next_id = current_id;
    
    if (g_shared_state != NULL) {
        shared_memory_unlock_database(g_shared_state);
    }
    
    return ITEMS_DB_SUCCESS;
}

/**
 * Create a new item with auto-generated ID
 */
items_db_result_t items_db_create_item(items_db_context_t* ctx, 
                                      const char* name, 
                                      item_t* created_item) {
    if (ctx == NULL || !ctx->is_initialized || name == NULL || created_item == NULL) {
        return ITEMS_DB_ERROR_INVALID_PARAM;
    }
    
    // Validate item name
    item_validation_t validation = items_db_validate_name(name);
    if (!validation.is_valid) {
        printf("❌ Item name validation failed: %s\n", validation.error_message);
        return ITEMS_DB_ERROR_INVALID_NAME;
    }
    
    // Get next available ID
    uint32_t new_id;
    items_db_result_t id_result = items_db_get_next_id(ctx, &new_id);
    if (id_result != ITEMS_DB_SUCCESS) {
        return id_result;
    }
    
    // Lock database for the actual item creation
    if (g_shared_state != NULL) {
        shared_memory_result_t mutex_result = shared_memory_lock_database(g_shared_state);
        if (mutex_result != SHARED_MEMORY_SUCCESS) {
            return ITEMS_DB_ERROR_TRANSACTION_FAILED;
        }
    }
    
    // Create the item
    item_t item;
    item.id = new_id;
    strncpy(item.name, name, MAX_ITEM_NAME_BYTES - 1);
    item.name[MAX_ITEM_NAME_BYTES - 1] = '\0';
    
    // Begin transaction
    MDBX_txn* txn;
    int rc = mdbx_txn_begin(ctx->env, NULL, MDBX_TXN_READWRITE, &txn);
    if (rc != MDBX_SUCCESS) {
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    // Store item using ID as key
    MDBX_val key = {&item.id, sizeof(item.id)};
    MDBX_val data = {&item, sizeof(item)};
    
    rc = mdbx_put(txn, ctx->dbi, &key, &data, MDBX_NOOVERWRITE);
    if (rc == MDBX_KEYEXIST) {
        mdbx_txn_abort(txn);
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_ALREADY_EXISTS;
    } else if (rc != MDBX_SUCCESS) {
        mdbx_txn_abort(txn);
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    // Commit transaction
    rc = mdbx_txn_commit(txn);
    if (rc != MDBX_SUCCESS) {
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    // Return created item
    *created_item = item;
    
    if (g_shared_state != NULL) {
        shared_memory_unlock_database(g_shared_state);
    }
    
    printf("✅ Item created: ID=%u, Name='%s'\n", item.id, item.name);
    return ITEMS_DB_SUCCESS;
}

/**
 * Create a new item with specific ID (for replication)
 */
items_db_result_t items_db_create_item_with_id(items_db_context_t* ctx, 
                                              const item_t* item) {
    if (ctx == NULL || !ctx->is_initialized || item == NULL || item->id == 0) {
        return ITEMS_DB_ERROR_INVALID_PARAM;
    }
    
    // Validate item name
    item_validation_t validation = items_db_validate_name(item->name);
    if (!validation.is_valid) {
        return ITEMS_DB_ERROR_INVALID_NAME;
    }
    
    // Lock database
    if (g_shared_state != NULL) {
        shared_memory_result_t mutex_result = shared_memory_lock_database(g_shared_state);
        if (mutex_result != SHARED_MEMORY_SUCCESS) {
            return ITEMS_DB_ERROR_TRANSACTION_FAILED;
        }
    }
    
    // Begin transaction
    MDBX_txn* txn;
    int rc = mdbx_txn_begin(ctx->env, NULL, MDBX_TXN_READWRITE, &txn);
    if (rc != MDBX_SUCCESS) {
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    // Store item using ID as key (allow overwrite for replication)
    MDBX_val key = {&item->id, sizeof(item->id)};
    MDBX_val data = {(void*)item, sizeof(item_t)};
    
    rc = mdbx_put(txn, ctx->dbi, &key, &data, 0);  // Allow overwrite
    if (rc != MDBX_SUCCESS) {
        mdbx_txn_abort(txn);
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    // Update next_id if this ID is higher than current
    if (item->id >= ctx->next_id) {
        ctx->next_id = item->id + 1;
        
        // Update next_id in database
        MDBX_val next_id_key = {NEXT_ID_KEY, strlen(NEXT_ID_KEY)};
        MDBX_val next_id_data = {&ctx->next_id, sizeof(ctx->next_id)};
        
        rc = mdbx_put(txn, ctx->dbi, &next_id_key, &next_id_data, 0);
        if (rc != MDBX_SUCCESS) {
            mdbx_txn_abort(txn);
            if (g_shared_state != NULL) {
                shared_memory_unlock_database(g_shared_state);
            }
            return ITEMS_DB_ERROR_TRANSACTION_FAILED;
        }
    }
    
    // Commit transaction
    rc = mdbx_txn_commit(txn);
    if (rc != MDBX_SUCCESS) {
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    if (g_shared_state != NULL) {
        shared_memory_unlock_database(g_shared_state);
    }
    
    printf("✅ Item replicated: ID=%u, Name='%s'\n", item->id, item->name);
    return ITEMS_DB_SUCCESS;
}

/**
 * Create a new item with specific ID (for replication) - NO MUTEX LOCKING
 * This version assumes the caller already holds the database mutex
 */
items_db_result_t items_db_create_item_with_id_unsafe(items_db_context_t* ctx, 
                                                     const item_t* item) {
    if (ctx == NULL || !ctx->is_initialized || item == NULL || item->id == 0) {
        return ITEMS_DB_ERROR_INVALID_PARAM;
    }
    
    // Validate item name
    item_validation_t validation = items_db_validate_name(item->name);
    if (!validation.is_valid) {
        printf("❌ SYNC: Item name validation failed: %s\n", validation.error_message);
        return ITEMS_DB_ERROR_INVALID_NAME;
    }
    
    // NO MUTEX LOCKING - caller must already hold the mutex
    printf("💾 SYNC: Starting database transaction (mutex already held)...\n");
    
    // Begin transaction
    MDBX_txn* txn;
    int rc = mdbx_txn_begin(ctx->env, NULL, MDBX_TXN_READWRITE, &txn);
    if (rc != MDBX_SUCCESS) {
        printf("❌ SYNC: Failed to begin MDBX transaction: %d\n", rc);
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    // Store item using ID as key (allow overwrite for replication)
    MDBX_val key = {&item->id, sizeof(item->id)};
    MDBX_val data = {(void*)item, sizeof(item_t)};
    
    printf("💾 SYNC: Writing item to database - ID=%u, Name='%s'\n", item->id, item->name);
    rc = mdbx_put(txn, ctx->dbi, &key, &data, 0);  // Allow overwrite
    if (rc != MDBX_SUCCESS) {
        printf("❌ SYNC: Failed to write item to database: %d\n", rc);
        mdbx_txn_abort(txn);
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    // Update next_id if this ID is higher than current
    if (item->id >= ctx->next_id) {
        ctx->next_id = item->id + 1;
        
        // Update next_id in database
        MDBX_val next_id_key = {NEXT_ID_KEY, strlen(NEXT_ID_KEY)};
        MDBX_val next_id_data = {&ctx->next_id, sizeof(ctx->next_id)};
        
        printf("💾 SYNC: Updating next_id to %u\n", ctx->next_id);
        rc = mdbx_put(txn, ctx->dbi, &next_id_key, &next_id_data, 0);
        if (rc != MDBX_SUCCESS) {
            printf("❌ SYNC: Failed to update next_id: %d\n", rc);
            mdbx_txn_abort(txn);
            return ITEMS_DB_ERROR_TRANSACTION_FAILED;
        }
    }
    
    // Commit transaction
    printf("💾 SYNC: Committing database transaction...\n");
    rc = mdbx_txn_commit(txn);
    if (rc != MDBX_SUCCESS) {
        printf("❌ SYNC: Failed to commit transaction: %d\n", rc);
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    printf("✅ SYNC: Item successfully written to database: ID=%u, Name='%s'\n", item->id, item->name);
    return ITEMS_DB_SUCCESS;
}

/**
 * Get item by ID
 */
items_db_result_t items_db_get_item(items_db_context_t* ctx, 
                                   uint32_t id, 
                                   item_t* item) {
    if (ctx == NULL || !ctx->is_initialized || item == NULL || id == 0) {
        return ITEMS_DB_ERROR_INVALID_PARAM;
    }
    
    // Lock database
    if (g_shared_state != NULL) {
        shared_memory_result_t mutex_result = shared_memory_lock_database(g_shared_state);
        if (mutex_result != SHARED_MEMORY_SUCCESS) {
            return ITEMS_DB_ERROR_TRANSACTION_FAILED;
        }
    }
    
    MDBX_txn* txn;
    int rc = mdbx_txn_begin(ctx->env, NULL, MDBX_TXN_RDONLY, &txn);
    if (rc != MDBX_SUCCESS) {
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    MDBX_val key = {&id, sizeof(id)};
    MDBX_val data;
    
    rc = mdbx_get(txn, ctx->dbi, &key, &data);
    if (rc == MDBX_NOTFOUND) {
        mdbx_txn_abort(txn);
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_NOT_FOUND;
    } else if (rc != MDBX_SUCCESS) {
        mdbx_txn_abort(txn);
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    // Validate data size
    if (data.iov_len != sizeof(item_t)) {
        mdbx_txn_abort(txn);
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_DB_CORRUPTION;
    }
    
    // Copy item data
    memcpy(item, data.iov_base, sizeof(item_t));
    
    mdbx_txn_abort(txn); // Read-only transaction
    
    if (g_shared_state != NULL) {
        shared_memory_unlock_database(g_shared_state);
    }
    
    return ITEMS_DB_SUCCESS;
}

/**
 * Delete item by ID
 */
items_db_result_t items_db_delete_item(items_db_context_t* ctx, uint32_t id) {
    if (ctx == NULL || !ctx->is_initialized || id == 0) {
        return ITEMS_DB_ERROR_INVALID_PARAM;
    }
    
    // Lock database
    if (g_shared_state != NULL) {
        shared_memory_result_t mutex_result = shared_memory_lock_database(g_shared_state);
        if (mutex_result != SHARED_MEMORY_SUCCESS) {
            return ITEMS_DB_ERROR_TRANSACTION_FAILED;
        }
    }
    
    MDBX_txn* txn;
    int rc = mdbx_txn_begin(ctx->env, NULL, MDBX_TXN_READWRITE, &txn);
    if (rc != MDBX_SUCCESS) {
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    MDBX_val key = {&id, sizeof(id)};
    
    rc = mdbx_del(txn, ctx->dbi, &key, NULL);
    if (rc == MDBX_NOTFOUND) {
        mdbx_txn_abort(txn);
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_NOT_FOUND;
    } else if (rc != MDBX_SUCCESS) {
        mdbx_txn_abort(txn);
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    rc = mdbx_txn_commit(txn);
    if (rc != MDBX_SUCCESS) {
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    if (g_shared_state != NULL) {
        shared_memory_unlock_database(g_shared_state);
    }
    
    printf("✅ Item deleted: ID=%u\n", id);
    return ITEMS_DB_SUCCESS;
}

/**
 * Delete item by ID - NO MUTEX LOCKING
 * This version assumes the caller already holds the database mutex
 */
items_db_result_t items_db_delete_item_unsafe(items_db_context_t* ctx, uint32_t id) {
    if (ctx == NULL || !ctx->is_initialized || id == 0) {
        return ITEMS_DB_ERROR_INVALID_PARAM;
    }
    
    // NO MUTEX LOCKING - caller must already hold the mutex
    printf("💾 SYNC: Starting delete transaction (mutex already held)...\n");
    
    MDBX_txn* txn;
    int rc = mdbx_txn_begin(ctx->env, NULL, MDBX_TXN_READWRITE, &txn);
    if (rc != MDBX_SUCCESS) {
        printf("❌ SYNC: Failed to begin delete transaction: %d\n", rc);
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    MDBX_val key = {&id, sizeof(id)};
    
    printf("💾 SYNC: Deleting item from database - ID=%u\n", id);
    rc = mdbx_del(txn, ctx->dbi, &key, NULL);
    if (rc == MDBX_NOTFOUND) {
        printf("⚠️ SYNC: Item not found for deletion: ID=%u\n", id);
        mdbx_txn_abort(txn);
        return ITEMS_DB_ERROR_NOT_FOUND;
    } else if (rc != MDBX_SUCCESS) {
        printf("❌ SYNC: Failed to delete item: %d\n", rc);
        mdbx_txn_abort(txn);
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    printf("💾 SYNC: Committing delete transaction...\n");
    rc = mdbx_txn_commit(txn);
    if (rc != MDBX_SUCCESS) {
        printf("❌ SYNC: Failed to commit delete transaction: %d\n", rc);
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    printf("✅ SYNC: Item successfully deleted from database: ID=%u\n", id);
    return ITEMS_DB_SUCCESS;
}

/**
 * List all items
 */
items_db_result_t items_db_list_items(items_db_context_t* ctx, 
                                     item_t** items, 
                                     size_t* count) {
    if (ctx == NULL || !ctx->is_initialized || items == NULL || count == NULL) {
        return ITEMS_DB_ERROR_INVALID_PARAM;
    }
    
    // Lock database
    if (g_shared_state != NULL) {
        shared_memory_result_t mutex_result = shared_memory_lock_database(g_shared_state);
        if (mutex_result != SHARED_MEMORY_SUCCESS) {
            return ITEMS_DB_ERROR_TRANSACTION_FAILED;
        }
    }
    
    MDBX_txn* txn;
    int rc = mdbx_txn_begin(ctx->env, NULL, MDBX_TXN_RDONLY, &txn);
    if (rc != MDBX_SUCCESS) {
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    MDBX_cursor* cursor;
    rc = mdbx_cursor_open(txn, ctx->dbi, &cursor);
    if (rc != MDBX_SUCCESS) {
        mdbx_txn_abort(txn);
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_TRANSACTION_FAILED;
    }
    
    // Count items first (excluding metadata)
    MDBX_val key, data;
    size_t item_count = 0;
    
    rc = mdbx_cursor_get(cursor, &key, &data, MDBX_FIRST);
    while (rc == MDBX_SUCCESS) {
        // Skip metadata entries
        if (key.iov_len == sizeof(uint32_t)) {
            item_count++;
        }
        rc = mdbx_cursor_get(cursor, &key, &data, MDBX_NEXT);
    }
    
    if (item_count == 0) {
        *items = NULL;
        *count = 0;
        mdbx_cursor_close(cursor);
        mdbx_txn_abort(txn);
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_SUCCESS;
    }
    
    // Allocate memory for items
    item_t* result = malloc(item_count * sizeof(item_t));
    if (result == NULL) {
        mdbx_cursor_close(cursor);
        mdbx_txn_abort(txn);
        if (g_shared_state != NULL) {
            shared_memory_unlock_database(g_shared_state);
        }
        return ITEMS_DB_ERROR_OUT_OF_MEMORY;
    }
    
    // Collect items
    size_t collected = 0;
    rc = mdbx_cursor_get(cursor, &key, &data, MDBX_FIRST);
    while (rc == MDBX_SUCCESS && collected < item_count) {
        // Only collect actual item entries (not metadata)
        if (key.iov_len == sizeof(uint32_t) && data.iov_len == sizeof(item_t)) {
            memcpy(&result[collected], data.iov_base, sizeof(item_t));
            collected++;
        }
        rc = mdbx_cursor_get(cursor, &key, &data, MDBX_NEXT);
    }
    
    mdbx_cursor_close(cursor);
    mdbx_txn_abort(txn);
    
    if (g_shared_state != NULL) {
        shared_memory_unlock_database(g_shared_state);
    }
    
    *items = result;
    *count = collected;
    
    return ITEMS_DB_SUCCESS;
}

/**
 * Convert error code to human-readable string
 */
const char* items_db_error_string(items_db_result_t error) {
    switch (error) {
        case ITEMS_DB_SUCCESS:
            return "Success";
        case ITEMS_DB_ERROR_INVALID_PARAM:
            return "Invalid parameter";
        case ITEMS_DB_ERROR_INIT_FAILED:
            return "Database initialization failed";
        case ITEMS_DB_ERROR_NOT_FOUND:
            return "Item not found";
        case ITEMS_DB_ERROR_ALREADY_EXISTS:
            return "Item already exists";
        case ITEMS_DB_ERROR_NAME_TOO_LONG:
            return "Item name too long";
        case ITEMS_DB_ERROR_INVALID_NAME:
            return "Invalid item name";
        case ITEMS_DB_ERROR_TRANSACTION_FAILED:
            return "Database transaction failed";
        case ITEMS_DB_ERROR_ID_OVERFLOW:
            return "ID counter overflow";
        case ITEMS_DB_ERROR_DB_CORRUPTION:
            return "Database corruption detected";
        case ITEMS_DB_ERROR_OUT_OF_MEMORY:
            return "Out of memory";
        default:
            return "Unknown error";
    }
}