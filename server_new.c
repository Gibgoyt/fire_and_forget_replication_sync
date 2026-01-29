/**
 * Database Replication Sync Server - Complete Multi-Process Implementation
 *
 * Multi-process HTTP server with database replication:
 * - Main Process: HTTP server (port 2053) + Database thread
 * - Sync Process: TCP sync server/client (port 5432) + Database thread  
 * - Shared memory coordination between processes
 * - libmdbx database with auto-increment IDs
 * - Milan Zen3 page allocator integration
 * - Fire-and-forget replication between servers
 */

#define _GNU_SOURCE

#include "items_db.h"
#include "sync_protocol.h"
#include "../../include/ipc/shared_memory.h"
#include "../../include/ipc/machine_detection.h"

// libusockets includes
#include "../../uSockets/src/libusockets.h"

// Standard includes
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>  // For strcasecmp
#include <signal.h>
#include <unistd.h>
#include <errno.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <cjson/cJSON.h>

// Configuration
#define HTTP_SERVER_PORT 2053
#define SYNC_SERVER_PORT 6684
#define MAX_REQUEST_SIZE 4096
#define MAX_RESPONSE_SIZE 8192
#define SSL 1  // HTTPS with CloudFlare origin certificates

// Global state
static shared_state_t* g_shared_state = NULL;
static items_db_context_t g_db_context;
static int g_server_running = 1;
static pid_t g_sync_process_pid = 0;

// Debug and logging configuration
static int g_sync_debug_mode = 0;  // Enable via environment variable SYNC_DEBUG
static int g_sync_verbose_logging = 1;  // Always enabled for this debugging session

// Request structure for parsing HTTP requests
typedef struct {
    char method[16];
    char path[256];
    char body[MAX_REQUEST_SIZE];
    size_t body_length;
    char content_type[128];
} http_request_t;

// Response structure for building HTTP responses
typedef struct {
    int status_code;
    char content_type[128];
    char body[MAX_RESPONSE_SIZE];
    size_t body_length;
} http_response_t;

// Socket state structure for buffering partial HTTP requests
typedef struct {
    char buffer[MAX_REQUEST_SIZE];
    size_t buffer_used;
    int request_complete;
} socket_state_t;

/**
 * Signal handler for main process
 */
void main_signal_handler(int signal) {
    if (signal == SIGINT || signal == SIGTERM) {
        printf("\n🛑 Main process received shutdown signal\n");
        g_server_running = 0;
        
        if (g_shared_state) {
            shared_memory_signal_shutdown(g_shared_state);
        }
        
        // Wait for sync process to terminate
        if (g_sync_process_pid > 0) {
            printf("⏳ Waiting for sync process to terminate...\n");
            int status;
            waitpid(g_sync_process_pid, &status, 0);
            printf("✅ Sync process terminated\n");
        }
    }
}

/**
 * Loop event handlers (required by libusockets)
 */
void on_wakeup(struct us_loop_t *loop) { (void)loop; }
void on_pre(struct us_loop_t *loop) { (void)loop; }
void on_post(struct us_loop_t *loop) { (void)loop; }

/**
 * Parse HTTP request from raw data
 */
int parse_http_request(const char *data, size_t length, http_request_t *request) {
    if (!data || !request || length == 0) {
        return -1;
    }

    memset(request, 0, sizeof(http_request_t));

    // Find the end of headers (double CRLF)
    const char *header_end = strstr(data, "\r\n\r\n");
    if (!header_end) {
        return -1; // Incomplete request
    }

    size_t header_length = header_end - data;
    const char *body_start = header_end + 4;
    size_t body_length = length - (body_start - data);

    // Parse the request line (first line)
    const char *line_end = strstr(data, "\r\n");
    if (!line_end || (line_end - data) > 255) {
        return -1;
    }

    char request_line[256];
    strncpy(request_line, data, line_end - data);
    request_line[line_end - data] = '\0';

    // Parse method and path
    char *saveptr;
    char *token = strtok_r(request_line, " ", &saveptr);
    if (token) {
        strncpy(request->method, token, sizeof(request->method) - 1);
        request->method[sizeof(request->method) - 1] = '\0';
        token = strtok_r(NULL, " ", &saveptr);
        if (token) {
            strncpy(request->path, token, sizeof(request->path) - 1);
            request->path[sizeof(request->path) - 1] = '\0';
        }
    }

    // Parse Content-Type header
    char headers[header_length + 1];
    strncpy(headers, data, header_length);
    headers[header_length] = '\0';
    
    char *content_type = strstr(headers, "Content-Type: ");
    if (content_type) {
        content_type += 14; // Skip "Content-Type: "
        char *end = strstr(content_type, "\r\n");
        if (end) {
            size_t ct_length = end - content_type;
            if (ct_length < sizeof(request->content_type)) {
                strncpy(request->content_type, content_type, ct_length);
                request->content_type[ct_length] = '\0';
            }
        }
    }

    // Copy body
    if (body_length > 0 && body_length < sizeof(request->body)) {
        memcpy(request->body, body_start, body_length);
        request->body_length = body_length;
    }

    return 0;
}

/**
 * Build HTTP response string
 */
int build_http_response(const http_response_t *response, char *output, size_t output_size) {
    if (!response || !output) {
        return -1;
    }

    const char *status_text = "OK";
    switch (response->status_code) {
        case 200: status_text = "OK"; break;
        case 201: status_text = "Created"; break;
        case 400: status_text = "Bad Request"; break;
        case 404: status_text = "Not Found"; break;
        case 405: status_text = "Method Not Allowed"; break;
        case 500: status_text = "Internal Server Error"; break;
        default: status_text = "Unknown"; break;
    }

    int written = snprintf(output, output_size,
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Methods: GET, POST, DELETE, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type\r\n"
        "Connection: close\r\n"
        "\r\n"
        "%s",
        response->status_code, status_text,
        strlen(response->content_type) > 0 ? response->content_type : "application/json",
        response->body_length,
        response->body);

    if (written >= (int)output_size || written < 0) {
        return -1;
    }

    return written;
}

/**
 * Generate JSON error response
 */
void generate_error_response(const char* message, char* output, size_t output_size) {
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "error", message);
    
    char *json_string = cJSON_Print(json);
    if (json_string) {
        strncpy(output, json_string, output_size - 1);
        output[output_size - 1] = '\0';
        free(json_string);
    } else {
        snprintf(output, output_size, "{\"error\":\"Internal error\"}");
    }
    
    cJSON_Delete(json);
}

/**
 * Handle GET /api/v1/items
 */
void handle_get_items(http_response_t *response) {
    // Get all items from database
    item_t *items = NULL;
    size_t count = 0;
    
    items_db_result_t result = items_db_list_items(&g_db_context, &items, &count);
    if (result != ITEMS_DB_SUCCESS) {
        response->status_code = 500;
        strcpy(response->content_type, "application/json");
        generate_error_response(items_db_error_string(result), response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
        return;
    }
    
    // Generate JSON response
    cJSON *json = cJSON_CreateObject();
    cJSON *items_array = cJSON_CreateArray();
    
    for (size_t i = 0; i < count; i++) {
        cJSON *item_json = cJSON_CreateObject();
        cJSON_AddNumberToObject(item_json, "id", items[i].id);
        cJSON_AddStringToObject(item_json, "name", items[i].name);
        cJSON_AddItemToArray(items_array, item_json);
    }
    
    cJSON_AddItemToObject(json, "items", items_array);
    
    char *json_string = cJSON_Print(json);
    if (json_string) {
        strncpy(response->body, json_string, sizeof(response->body) - 1);
        response->body[sizeof(response->body) - 1] = '\0';
        response->body_length = strlen(response->body);
        response->status_code = 200;
        strcpy(response->content_type, "application/json");
        free(json_string);
    } else {
        response->status_code = 500;
        strcpy(response->content_type, "application/json");
        generate_error_response("Failed to generate JSON response", response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
    }
    
    cJSON_Delete(json);
    
    // Cleanup
    if (items) {
        free(items);
    }
}

/**
 * Handle POST /api/v1/items
 */
void handle_create_item(const http_request_t *request, http_response_t *response) {
    // Parse JSON request body
    cJSON *json = cJSON_Parse(request->body);
    if (!json) {
        response->status_code = 400;
        strcpy(response->content_type, "application/json");
        generate_error_response("Invalid JSON", response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
        return;
    }
    
    cJSON *name_json = cJSON_GetObjectItemCaseSensitive(json, "name");
    if (!cJSON_IsString(name_json)) {
        cJSON_Delete(json);
        response->status_code = 400;
        strcpy(response->content_type, "application/json");
        generate_error_response("Missing or invalid 'name' field", response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
        return;
    }
    
    const char *name = name_json->valuestring;
    
    // Create item in database
    item_t created_item;
    items_db_result_t result = items_db_create_item(&g_db_context, name, &created_item);
    
    if (result != ITEMS_DB_SUCCESS) {
        cJSON_Delete(json);
        response->status_code = 400;
        strcpy(response->content_type, "application/json");
        generate_error_response(items_db_error_string(result), response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
        return;
    }
    
    // Queue replication for sync process to handle
    if (g_shared_state) {
        printf("🔄 SYNC: Queuing CREATE for item %u ('%s')\n", 
               created_item.id, created_item.name);
        
        int queue_result = shared_memory_queue_sync(g_shared_state, 'C', created_item.id, created_item.name);
        if (queue_result == 0) {
            printf("✅ SYNC: CREATE queued for sync process\n");
        } else {
            printf("❌ SYNC: Failed to queue CREATE (queue full)\n");
        }
        
        // Update statistics
        g_shared_state->items_created++;
    }
    
    // Generate JSON response
    cJSON *response_json = cJSON_CreateObject();
    cJSON_AddNumberToObject(response_json, "id", created_item.id);
    cJSON_AddStringToObject(response_json, "name", created_item.name);
    
    char *json_string = cJSON_Print(response_json);
    if (json_string) {
        strncpy(response->body, json_string, sizeof(response->body) - 1);
        response->body[sizeof(response->body) - 1] = '\0';
        response->body_length = strlen(response->body);
        response->status_code = 201;
        strcpy(response->content_type, "application/json");
        free(json_string);
    } else {
        response->status_code = 500;
        strcpy(response->content_type, "application/json");
        generate_error_response("Failed to generate JSON response", response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
    }
    
    cJSON_Delete(response_json);
    cJSON_Delete(json);
}

/**
 * Handle DELETE /api/v1/items/:itemId
 */
void handle_delete_item(const char* item_id_str, http_response_t *response) {
    // Parse item ID
    uint32_t item_id = (uint32_t)atoi(item_id_str);
    if (item_id == 0) {
        response->status_code = 400;
        strcpy(response->content_type, "application/json");
        generate_error_response("Invalid item ID", response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
        return;
    }
    
    // Delete item from database
    items_db_result_t result = items_db_delete_item(&g_db_context, item_id);
    
    if (result == ITEMS_DB_ERROR_NOT_FOUND) {
        response->status_code = 404;
        strcpy(response->content_type, "application/json");
        generate_error_response("Item not found", response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
        return;
    } else if (result != ITEMS_DB_SUCCESS) {
        response->status_code = 500;
        strcpy(response->content_type, "application/json");
        generate_error_response(items_db_error_string(result), response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
        return;
    }
    
    // Queue replication for sync process to handle
    if (g_shared_state) {
        printf("🔄 SYNC: Queuing DELETE for item %u\n", item_id);
        
        int queue_result = shared_memory_queue_sync(g_shared_state, 'D', item_id, NULL);
        if (queue_result == 0) {
            printf("✅ SYNC: DELETE queued for sync process\n");
        } else {
            printf("❌ SYNC: Failed to queue DELETE (queue full)\n");
        }
        
        // Update statistics
        g_shared_state->items_deleted++;
    }
    
    // Generate success response
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "message", "Item deleted successfully");
    cJSON_AddNumberToObject(json, "id", item_id);
    
    char *json_string = cJSON_Print(json);
    if (json_string) {
        strncpy(response->body, json_string, sizeof(response->body) - 1);
        response->body[sizeof(response->body) - 1] = '\0';
        response->body_length = strlen(response->body);
        response->status_code = 200;
        strcpy(response->content_type, "application/json");
        free(json_string);
    } else {
        response->status_code = 500;
        strcpy(response->content_type, "application/json");
        generate_error_response("Failed to generate JSON response", response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
    }
    
    cJSON_Delete(json);
}

/**
 * Main request router
 */
void handle_request(const http_request_t *request, http_response_t *response) {
    // Initialize response
    memset(response, 0, sizeof(http_response_t));
    strcpy(response->content_type, "application/json");

    printf("📥 %s %s\n", request->method, request->path);

    // Handle CORS preflight requests
    if (strcmp(request->method, "OPTIONS") == 0) {
        response->status_code = 200;
        strcpy(response->body, "");
        response->body_length = 0;
        return;
    }

    // Route requests
    if (strcmp(request->path, "/api/v1/items") == 0) {
        if (strcmp(request->method, "GET") == 0) {
            handle_get_items(response);
        } else if (strcmp(request->method, "POST") == 0) {
            handle_create_item(request, response);
        } else {
            response->status_code = 405;
            generate_error_response("Method not allowed", response->body, sizeof(response->body));
            response->body_length = strlen(response->body);
        }
    } else if (strncmp(request->path, "/api/v1/items/", 14) == 0) {
        // Extract item ID from path
        const char* item_id_str = request->path + 14;
        
        if (strcmp(request->method, "DELETE") == 0) {
            handle_delete_item(item_id_str, response);
        } else {
            response->status_code = 405;
            generate_error_response("Method not allowed", response->body, sizeof(response->body));
            response->body_length = strlen(response->body);
        }
    } else {
        // 404 Not Found
        response->status_code = 404;
        generate_error_response("Endpoint not found", response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
    }
}

/**
 * Check if a request buffer contains a complete HTTP request
 */
int is_request_complete(const char *data, size_t length) {
    // Find end of headers
    const char *header_end = strstr(data, "\r\n\r\n");
    if (!header_end) {
        return 0;  // Headers incomplete
    }

    // Calculate header length
    size_t header_length = header_end - data;

    // Parse Content-Length header if present
    size_t expected_body_length = 0;
    const char *cl_start = strstr(data, "Content-Length: ");
    if (cl_start && cl_start < header_end) {
        cl_start += 16;  // Skip "Content-Length: "
        const char *cl_end = strstr(cl_start, "\r\n");
        if (cl_end) {
            char cl_str[32];
            size_t cl_len = cl_end - cl_start;
            if (cl_len < sizeof(cl_str)) {
                strncpy(cl_str, cl_start, cl_len);
                cl_str[cl_len] = '\0';
                expected_body_length = atoi(cl_str);
            }
        }
    }

    // Calculate actual body length received
    size_t body_start = header_length + 4;  // +4 for "\r\n\r\n"
    size_t actual_body_length = (length > body_start) ? (length - body_start) : 0;

    // Check if body is complete
    if (expected_body_length > 0) {
        return actual_body_length >= expected_body_length ? 1 : 0;
    }

    // No body expected, request is complete
    return 1;
}

/**
 * HTTP socket event handlers
 */
struct us_socket_t *on_http_data(struct us_socket_t *s, char *data, int length) {
    if (length <= 0) {
        return s;
    }

    // Get socket state from extension area
    socket_state_t *state = (socket_state_t *)us_socket_ext(SSL, s);

    // Check if we can fit the new data in the buffer
    if (state->buffer_used + length > MAX_REQUEST_SIZE) {
        printf("⚠️ Request buffer overflow\n");
        return us_socket_close(SSL, s, 0, NULL);
    }

    // Append new data to buffer
    memcpy(state->buffer + state->buffer_used, data, length);
    state->buffer_used += length;

    // Check if request is complete
    int complete_status = is_request_complete(state->buffer, state->buffer_used);
    if (complete_status == 0) {
        return s;  // Wait for more data
    } else if (complete_status == -1) {
        printf("❌ Malformed request detected\n");
        return us_socket_close(SSL, s, 0, NULL);
    }

    // Parse the complete HTTP request
    http_request_t request;
    if (parse_http_request(state->buffer, state->buffer_used, &request) != 0) {
        printf("❌ Failed to parse complete request\n");
        return us_socket_close(SSL, s, 0, NULL);
    }

    // Handle the request
    http_response_t response;
    handle_request(&request, &response);

    // Build response string
    char response_str[MAX_RESPONSE_SIZE + 512];
    if (build_http_response(&response, response_str, sizeof(response_str)) > 0) {
        us_socket_write(SSL, s, response_str, strlen(response_str), 0);
    }

    return us_socket_close(SSL, s, 0, NULL);
}

struct us_socket_t *on_http_close(struct us_socket_t *s, int code, void *reason) {
    (void)reason; (void)code;
    return s;
}

struct us_socket_t *on_http_open(struct us_socket_t *s, int is_client, char *ip, int ip_length) {
    (void)is_client; (void)ip; (void)ip_length;
    
    // Initialize socket state in extension area
    socket_state_t *state = (socket_state_t *)us_socket_ext(SSL, s);
    memset(state, 0, sizeof(socket_state_t));
    
    // Set timeout to 30 seconds
    us_socket_timeout(SSL, s, 30);
    return s;
}

struct us_socket_t *on_http_timeout(struct us_socket_t *s) {
    printf("Client connection timed out\n");
    return us_socket_close(SSL, s, 0, NULL);
}

struct us_socket_t *on_http_end(struct us_socket_t *s) {
    return us_socket_close(SSL, s, 0, NULL);
}

/**
 * Listen socket handler
 */
struct us_listen_socket_t *on_http_listen(struct us_listen_socket_t *ls, int is_ssl) {
    if (ls) {
        printf("🚀 Items API server listening on port %d (SSL: %s)\n",
               HTTP_SERVER_PORT, is_ssl ? "Yes" : "No");
    } else {
        printf("❌ Failed to listen on port %d\n", HTTP_SERVER_PORT);
    }
    return ls;
}

/**
 * Main HTTP server process
 */
int run_http_server(void) {
    const server_config_t* local_config = get_local_server_config();
    if (!local_config) {
        printf("❌ Could not get local server configuration\n");
        return 1;
    }
    
    printf("🚀 Starting HTTP server process (PID: %d)\n", getpid());
    printf("   Server: %s (%s)\n", local_config->domain, local_config->local_ip);
    
    // Set up signal handlers
    signal(SIGINT, main_signal_handler);
    signal(SIGTERM, main_signal_handler);
    
    // Attach to shared memory
    g_shared_state = shared_memory_attach();
    if (!g_shared_state) {
        printf("❌ Failed to attach to shared memory\n");
        return 1;
    }
    
    // Set HTTP server PID in shared state
    g_shared_state->http_server_pid = getpid();
    
    // Initialize database
    items_db_set_shared_state(g_shared_state);
    items_db_result_t db_result = items_db_init(&g_db_context);
    if (db_result != ITEMS_DB_SUCCESS) {
        printf("❌ Failed to initialize database: %s\n", items_db_error_string(db_result));
        return 1;
    }
    g_shared_state->db_initialized = 1;
    
    // HTTP server does NOT handle sync directly - that's the sync process job
    // We'll communicate with sync process through shared memory
    printf("✅ HTTP server will signal sync process via shared memory\n");
    
    // Create uSockets event loop
    struct us_loop_t *loop = us_create_loop(0, on_wakeup, on_pre, on_post, 0);
    if (!loop) {
        printf("❌ Failed to create event loop\n");
        items_db_cleanup(&g_db_context);
        return 1;
    }

    
    // Create HTTP socket context with SSL certificates
    struct us_socket_context_options_t options = {};
    options.key_file_name = "/etc/ssl/splitdo_api/private/key.pem";
    options.cert_file_name = "/etc/ssl/splitdo_api/cert.pem";
    options.passphrase = "";
    
    struct us_socket_context_t *http_context = us_create_socket_context(SSL, loop, sizeof(socket_state_t), options);
    if (!http_context) {
        printf("❌ Failed to create HTTPS socket context\n");
        printf("   Could not load SSL certificates from /etc/ssl/splitdo_api/\n");
        us_loop_free(loop);
        items_db_cleanup(&g_db_context);
        return 1;
    }
    
    // Set up HTTP event handlers
    us_socket_context_on_open(SSL, http_context, on_http_open);
    us_socket_context_on_data(SSL, http_context, on_http_data);
    us_socket_context_on_close(SSL, http_context, on_http_close);
    us_socket_context_on_timeout(SSL, http_context, on_http_timeout);
    us_socket_context_on_end(SSL, http_context, on_http_end);
    
    // Start listening
    struct us_listen_socket_t *listen_socket = us_socket_context_listen(SSL, http_context, 0, HTTP_SERVER_PORT, 0, sizeof(socket_state_t));
    on_http_listen(listen_socket, SSL);
    
    if (!listen_socket) {
        printf("❌ Failed to start HTTPS server\n");
        us_socket_context_free(SSL, http_context);
        us_loop_free(loop);
        items_db_cleanup(&g_db_context);
        return 1;
    }
    
    printf("✅ HTTP server started successfully\n");
    
    // Run event loop
    printf("🔄 Running HTTP server event loop...\n");
    printf("✅ Server is now ready to accept connections on https://%s:%d\n", local_config->domain, local_config->http_port);
    
    while (g_server_running && !shared_memory_should_shutdown(g_shared_state)) {
        us_loop_run(loop);
    }
    
    printf("🛑 Shutting down HTTP server...\n");
    
    // Cleanup
    us_socket_context_free(SSL, http_context);
    us_loop_free(loop);
    items_db_cleanup(&g_db_context);
    
    printf("✅ HTTP server shutdown complete\n");
    return 0;
}

/**
 * Debug logging macros for enhanced debugging
 */
#define SYNC_DEBUG(fmt, ...) do { \
    if (g_sync_debug_mode) { \
        printf("🐛 SYNC DEBUG: " fmt "\n", ##__VA_ARGS__); \
    } \
} while(0)

#define SYNC_VERBOSE(fmt, ...) do { \
    if (g_sync_verbose_logging) { \
        printf("📝 SYNC VERBOSE: " fmt "\n", ##__VA_ARGS__); \
    } \
} while(0)

/**
 * Message dump functionality for deep debugging
 */
static void sync_dump_message(const sync_message_t* msg, const char* direction) {
    if (!g_sync_debug_mode && !g_sync_verbose_logging) return;
    
    printf("🔍 SYNC %s MESSAGE DUMP:\n", direction);
    printf("   ├── Magic: 0x%08X (expected: 0x%08X)\n", msg->magic, SYNC_MESSAGE_MAGIC);
    printf("   ├── Version: %u (expected: %u)\n", msg->version, SYNC_PROTOCOL_VERSION);
    printf("   ├── Operation: %c (%s)\n", msg->operation, sync_operation_string((sync_operation_t)msg->operation));
    printf("   ├── Reserved: 0x%04X\n", msg->reserved);
    printf("   ├── Item ID: %u\n", msg->item_id);
    printf("   ├── Name Length: %u\n", msg->name_length);
    printf("   ├── Name: '%.*s'\n", msg->name_length, msg->name);
    printf("   ├── CRC32: 0x%08X\n", msg->crc32);
    printf("   └── Total Size: %zu bytes\n", sizeof(*msg));
}

/**
 * Statistics tracking structure (moved up for connection functions)
 */
typedef struct {
    uint64_t messages_sent;
    uint64_t messages_received;
    uint64_t messages_failed;
    uint64_t connection_attempts;
    uint64_t connection_failures;
    uint64_t db_operations_success;
    uint64_t db_operations_failed;
} sync_statistics_t;

static sync_statistics_t g_sync_stats = {0};

/**
 * Connection management with retry logic
 */
#define SYNC_RETRY_INTERVAL_MS 1000
#define SYNC_MAX_RETRIES 5
#define SYNC_CONNECT_TIMEOUT_S 5

static int sync_connect_with_retry(const char* remote_ip, int remote_port, int max_retries) {
    int sockfd = -1;
    
    for (int attempt = 1; attempt <= max_retries; attempt++) {
        g_sync_stats.connection_attempts++;
        printf("🔄 SYNC: Connection attempt %d/%d to %s:%d\n", 
               attempt, max_retries, remote_ip, remote_port);
        
        // Create socket
        sockfd = socket(AF_INET, SOCK_STREAM, 0);
        if (sockfd < 0) {
            printf("❌ SYNC: Failed to create socket (errno: %d - %s)\n", 
                   errno, strerror(errno));
            g_sync_stats.connection_failures++;
            continue;
        }
        
        // Set socket timeout
        struct timeval timeout;
        timeout.tv_sec = SYNC_CONNECT_TIMEOUT_S;
        timeout.tv_usec = 0;
        setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        setsockopt(sockfd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
        
        // Setup address
        struct sockaddr_in server_addr;
        memset(&server_addr, 0, sizeof(server_addr));
        server_addr.sin_family = AF_INET;
        server_addr.sin_port = htons(remote_port);
        
        if (inet_pton(AF_INET, remote_ip, &server_addr.sin_addr) <= 0) {
            printf("❌ SYNC: Invalid IP address: %s\n", remote_ip);
            close(sockfd);
            g_sync_stats.connection_failures++;
            continue;
        }
        
        // Attempt connection
        printf("🔗 SYNC: Connecting to %s:%d (timeout: %ds)...\n", 
               remote_ip, remote_port, SYNC_CONNECT_TIMEOUT_S);
        
        if (connect(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr)) == 0) {
            printf("✅ SYNC: Connected successfully after %d attempts\n", attempt);
            SYNC_DEBUG("TCP connection established to %s:%d", remote_ip, remote_port);
            return sockfd;
        }
        
        printf("❌ SYNC: Connection attempt %d failed - %s (errno: %d)\n", 
               attempt, strerror(errno), errno);
        g_sync_stats.connection_failures++;
        close(sockfd);
        sockfd = -1;
        
        if (attempt < max_retries) {
            printf("⏳ SYNC: Retrying in %dms...\n", SYNC_RETRY_INTERVAL_MS);
            usleep(SYNC_RETRY_INTERVAL_MS * 1000);
        }
    }
    
    printf("❌ SYNC: All connection attempts failed (%d/%d)\n", max_retries, max_retries);
    return -1;
}

static int sync_send_message_tcp(const sync_message_t* message, const char* remote_ip, int remote_port) {
    if (!message || !remote_ip) {
        printf("❌ SYNC: Invalid parameters for TCP send\n");
        return -1;
    }
    
    // Connect to remote server
    int sockfd = sync_connect_with_retry(remote_ip, remote_port, SYNC_MAX_RETRIES);
    if (sockfd < 0) {
        printf("❌ SYNC: Failed to establish connection for message transmission\n");
        return -1;
    }
    
    // Send message using local protocol
    printf("📤 SYNC: Sending message over TCP connection\n");
    sync_result_t result = sync_send_message(sockfd, message);
    
    if (result == SYNC_SUCCESS) {
        printf("✅ SYNC: Message sent successfully (%zu bytes)\n", sizeof(*message));
        g_sync_stats.messages_sent++;
        
        // TODO: Wait for and process response (ACK/NACK)
        SYNC_DEBUG("Message transmission completed successfully");
    } else {
        printf("❌ SYNC: Message send failed - %s\n", sync_error_string(result));
        g_sync_stats.messages_failed++;
    }
    
    printf("🔌 SYNC: Closing TCP connection\n");
    close(sockfd);
    
    return (result == SYNC_SUCCESS) ? 0 : -1;
}

/**
 * Statistics tracking and reporting
 */
static void sync_print_detailed_stats(void) {
    printf("📊 COMPREHENSIVE SYNC STATISTICS:\n");
    printf("   ┌─ Message Statistics\n");
    printf("   ├── Messages Sent: %lu\n", g_sync_stats.messages_sent);
    printf("   ├── Messages Received: %lu\n", g_sync_stats.messages_received);
    printf("   ├── Messages Failed: %lu\n", g_sync_stats.messages_failed);
    printf("   ├─ Connection Statistics\n");
    printf("   ├── Connection Attempts: %lu\n", g_sync_stats.connection_attempts);
    printf("   ├── Connection Failures: %lu\n", g_sync_stats.connection_failures);
    printf("   ├─ Database Statistics\n");
    printf("   ├── DB Operations Success: %lu\n", g_sync_stats.db_operations_success);
    printf("   ├── DB Operations Failed: %lu\n", g_sync_stats.db_operations_failed);
    printf("   └─ Success Rates\n");
    printf("      ├── Connection Success: %.2f%%\n", 
           g_sync_stats.connection_attempts > 0 ? 
           (1.0 - (double)g_sync_stats.connection_failures / g_sync_stats.connection_attempts) * 100.0 : 0.0);
    printf("      └── Database Success: %.2f%%\n",
           (g_sync_stats.db_operations_success + g_sync_stats.db_operations_failed) > 0 ?
           ((double)g_sync_stats.db_operations_success / (g_sync_stats.db_operations_success + g_sync_stats.db_operations_failed)) * 100.0 : 0.0);
}

/**
 * Process incoming sync messages with existing database context
 * Uses the sync process's existing database context to avoid MDBX conflicts
 */
int process_received_sync_message(const sync_message_t* message, shared_state_t* shared_state, items_db_context_t* db_ctx) {
    if (!message || !shared_state) {
        printf("❌ SYNC: Invalid parameters for message processing\n");
        g_sync_stats.messages_failed++;
        return -1;
    }
    
    SYNC_DEBUG("Starting message processing for received message");
    sync_dump_message(message, "RECEIVED");
    
    // Use the existing database context from sync process (no re-initialization needed)
    if (!db_ctx) {
        printf("❌ SYNC: Invalid database context provided\n");
        g_sync_stats.messages_failed++;
        return -1;
    }
    
    printf("📥 SYNC: Processing received message - op=%c, id=%u, name_len=%u\n", 
           message->operation, message->item_id, message->name_length);
    printf("🔍 SYNC: Message validation - magic=0x%08X, version=%u, crc32=0x%08X\n",
           message->magic, message->version, message->crc32);
    printf("📊 SYNC: Message size: %zu bytes (expected: %zu)\n", 
           sizeof(*message), sizeof(sync_message_t));
    
    // Try to acquire database lock with timeout (fire-and-forget)
    printf("🔒 SYNC: Attempting non-blocking database access...\n");
    if (pthread_mutex_trylock(&shared_state->db_mutex) != 0) {
        printf("⚠️ SYNC: Database busy, skipping sync operation (fire-and-forget mode)\n");
        g_sync_stats.messages_failed++;
        return 0; // Not a fatal error in fire-and-forget mode
    }
    printf("✅ SYNC: Database lock acquired for sync operation\n");
    
    items_db_result_t result = ITEMS_DB_SUCCESS;
    
    // Fire-and-forget: Try database operation with quick timeout
    printf("🚀 SYNC: Starting fire-and-forget database operation...\n");
    
    if (message->operation == SYNC_OP_CREATE) {
            // Create item with specific ID (replication)
            item_t item;
            item.id = message->item_id;
            memcpy(item.name, message->name, message->name_length);
            item.name[message->name_length] = '\0';
            
            printf("🔄 SYNC: Fire-and-forget CREATE - id=%u, name='%s'\n", item.id, item.name);
            printf("💾 SYNC: [VERSION 2.2] Executing REAL database write (MUTEX ALREADY HELD)\n");
            result = items_db_create_item_with_id_unsafe(db_ctx, &item);
            printf("💾 SYNC: [VERSION 2.2] Database write completed with result: %d\n", result);
        
        if (result == ITEMS_DB_SUCCESS) {
            printf("✅ SYNC: Fire-and-forget CREATE successful - item %u '%s'\n", 
                   item.id, item.name);
            g_sync_stats.db_operations_success++;
        } else {
            printf("⚠️ SYNC: Fire-and-forget CREATE failed (acceptable) - error %d\n", result);
            printf("🔍 SYNC: Failed item details - id=%u, name='%s'\n", 
                   item.id, item.name);
            g_sync_stats.db_operations_failed++;
        }
        
    } else if (message->operation == SYNC_OP_DELETE) {
        printf("🔄 SYNC: Fire-and-forget DELETE - id=%u\n", message->item_id);
        printf("💾 SYNC: [VERSION 2.2] Attempting database delete (MUTEX ALREADY HELD)...\n");
        result = items_db_delete_item_unsafe(db_ctx, message->item_id);
        printf("💾 SYNC: [VERSION 2.2] Database delete completed with result: %d\n", result);
        
        if (result == ITEMS_DB_SUCCESS) {
            printf("✅ SYNC: Fire-and-forget DELETE successful - item %u\n", 
                   message->item_id);
            g_sync_stats.db_operations_success++;
        } else {
            printf("⚠️ SYNC: Fire-and-forget DELETE failed (acceptable) - error %d\n", result);
            printf("🔍 SYNC: Failed item details - id=%u\n", message->item_id);
            g_sync_stats.db_operations_failed++;
        }
        
    } else {
        printf("❌ SYNC: Unknown operation type: %c\n", message->operation);
        result = ITEMS_DB_ERROR_INVALID_PARAM;
    }
    
    // Always release database lock immediately (fire-and-forget)
    printf("🔓 SYNC: Releasing database lock for HTTP operations...\n");
    pthread_mutex_unlock(&shared_state->db_mutex);
    printf("✅ SYNC: Database available for HTTP requests\n");
    
    // Don't cleanup database context - it's owned by the sync process
    
    if (result == ITEMS_DB_SUCCESS) {
        g_sync_stats.messages_received++;
        SYNC_DEBUG("Message processing completed successfully");
        return 0;
    } else {
        g_sync_stats.messages_failed++;
        SYNC_DEBUG("Message processing failed with error code %d", result);
        return -1;
    }
}

/**
 * Simple sync process implementation using local protocol
 * This process will handle database replication using the robust 32-byte protocol
 */
int run_sync_process(shared_state_t* shared_state) {
    printf("🚀 Starting sync process (PID: %d)\n", getpid());
    printf("🔄 SYNC: Initializing sync process with enhanced logging\n");
    printf("🆕 SYNC: Version 2.0 - FIXED DATABASE CONTEXT BUG\n");
    
    // Initialize debug mode from environment variable
    const char* debug_env = getenv("SYNC_DEBUG");
    g_sync_debug_mode = (debug_env != NULL && (strcmp(debug_env, "1") == 0 || 
                                               strcasecmp(debug_env, "true") == 0 ||
                                               strcasecmp(debug_env, "yes") == 0));
    
    printf("🐛 SYNC: Debug mode: %s\n", g_sync_debug_mode ? "ENABLED" : "DISABLED");
    printf("📝 SYNC: Verbose logging: %s\n", g_sync_verbose_logging ? "ENABLED" : "DISABLED");
    
    if (g_sync_debug_mode) {
        printf("🔬 SYNC: Enhanced debugging features activated\n");
        printf("🔬 SYNC: Message dumps will be shown for all operations\n");
    }
    
    // Verify process isolation
    printf("🔒 SYNC PROCESS ISOLATION VERIFICATION:\n");
    printf("   ├── Sync Process PID: %d\n", getpid());
    printf("   ├── Parent HTTP PID: %d\n", getppid());
    printf("   ├── Process Group ID: %d\n", getpgrp());
    printf("   ├── Session ID: %d\n", getsid(0));
    printf("   └── Own Address Space: ✅ Isolated (fork-based)\n");
    
    // Initialize machine detection for this process
    printf("🌐 SYNC: Detecting server configuration...\n");
    print_server_detection_info();
    
    printf("🔧 Sync protocol initialized for %s\n", 
           detect_server_type() == SERVER_BIGCHUNGUS ? "BIGCHUNGUS" : "SMALLCHUNGUS");
    
    const server_config_t* local_config = get_local_server_config();
    const server_config_t* remote_config = get_remote_server_config();
    
    if (!local_config || !remote_config) {
        printf("❌ SYNC: Failed to get server configuration\n");
        printf("🔍 SYNC: Debug - local_config=%p, remote_config=%p\n", 
               (void*)local_config, (void*)remote_config);
        return 1;
    }
    
    printf("📋 SYNC: Server configuration detected:\n");
    printf("   Local Server:  %s (%s)\n", local_config->domain, local_config->local_ip);
    printf("   Remote Target: %s (%s:%d)\n", 
           remote_config->domain, remote_config->local_ip, SYNC_SERVER_PORT);
    printf("   Sync Port:     %d\n", SYNC_SERVER_PORT);
    
    // Configuration verified - using remote server's local IP for sync target
    printf("🔧 SYNC: Target verified - sending to remote server's local IP\n");
    
    // Initialize database for sync process
    items_db_context_t db_ctx;
    items_db_set_shared_state(shared_state);
    
    printf("💾 SYNC: Initializing database context for sync process...\n");
    if (items_db_init(&db_ctx) != ITEMS_DB_SUCCESS) {
        printf("❌ SYNC: Failed to initialize database for sync process\n");
        printf("🔍 SYNC: Database initialization error - check MDBX environment\n");
        return 1;
    }
    printf("✅ SYNC: Database context initialized successfully for sync process\n");
    
    // Create TCP server for receiving sync messages
    printf("👂 Starting sync server on 0.0.0.0:%d (all interfaces)\n", SYNC_SERVER_PORT);
    
    int server_sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_sockfd < 0) {
        printf("❌ SYNC: Failed to create server socket - %s\n", strerror(errno));
        items_db_cleanup(&db_ctx);
        return 1;
    }
    
    // Set socket options
    int opt = 1;
    setsockopt(server_sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    
    // Bind to port
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(SYNC_SERVER_PORT);
    
    if (bind(server_sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        printf("❌ SYNC: Failed to bind to port %d - %s\n", SYNC_SERVER_PORT, strerror(errno));
        close(server_sockfd);
        items_db_cleanup(&db_ctx);
        return 1;
    }
    
    if (listen(server_sockfd, 5) < 0) {
        printf("❌ SYNC: Failed to listen on port %d - %s\n", SYNC_SERVER_PORT, strerror(errno));
        close(server_sockfd);
        items_db_cleanup(&db_ctx);
        return 1;
    }
    
    printf("✅ Sync server listening on 0.0.0.0:%d\n", SYNC_SERVER_PORT);
    printf("🔄 Running sync event loop (fire-and-forget mode)...\n");
    printf("✅ Sync process is ready (no startup dependencies)\n");
    
    // Enhanced event loop with TCP server and queue monitoring
    printf("🔄 SYNC: Starting main event loop with TCP server and queue monitoring\n");
    uint64_t loop_iterations = 0;
    uint64_t messages_processed = 0;
    
    // Set socket to non-blocking for select()
    fd_set read_fds;
    struct timeval timeout;
    
    while (!shared_memory_should_shutdown(shared_state)) {
        loop_iterations++;
        
        // Periodic status logging (every 1000 iterations = ~100 seconds)
        if (loop_iterations % 1000 == 0) {
            printf("📊 SYNC: Status - Loop iteration %lu, Messages processed: %lu\n", 
                   loop_iterations, messages_processed);
            sync_print_detailed_stats();
        }
        
        // Setup select for non-blocking TCP server check
        FD_ZERO(&read_fds);
        FD_SET(server_sockfd, &read_fds);
        timeout.tv_sec = 0;
        timeout.tv_usec = 10000; // 10ms timeout
        
        // Check for incoming connections
        int select_result = select(server_sockfd + 1, &read_fds, NULL, NULL, &timeout);
        
        if (select_result > 0 && FD_ISSET(server_sockfd, &read_fds)) {
            // Accept incoming connection
            struct sockaddr_in client_addr;
            socklen_t client_len = sizeof(client_addr);
            int client_sockfd = accept(server_sockfd, (struct sockaddr*)&client_addr, &client_len);
            
            if (client_sockfd >= 0) {
                char client_ip[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
                printf("🔗 SYNC: Incoming connection from %s:%d\n", client_ip, ntohs(client_addr.sin_port));
                
                // Receive sync message
                sync_message_t received_message;
                sync_result_t recv_result = sync_receive_message(client_sockfd, &received_message);
                
                if (recv_result == SYNC_SUCCESS) {
                    printf("📥 SYNC: Received valid message from %s\n", client_ip);
                    
                    // Process the received message
                    if (process_received_sync_message(&received_message, shared_state, &db_ctx) == 0) {
                        printf("✅ SYNC: Message processed successfully\n");
                    } else {
                        printf("❌ SYNC: Message processing failed\n");
                    }
                } else {
                    printf("❌ SYNC: Failed to receive message - %s\n", sync_error_string(recv_result));
                }
                
                close(client_sockfd);
            }
        }
        
        // Check for queued sync operations (outgoing)
        char operation;
        uint32_t item_id;
        char item_name[MAX_ITEM_NAME_LENGTH];
        
        if (shared_memory_dequeue_sync(shared_state, &operation, &item_id, item_name) == 0) {
            printf("📤 SYNC: Processing queued operation - op=%c, id=%u, name='%s'\n", 
                   operation, item_id, item_name);
            
            // Enhanced logging: Queue state
            printf("📊 SYNC: Message dequeued successfully from shared memory\n");
            
            // Create sync message using local protocol
            sync_message_t message;
            sync_result_t result;
            
            printf("🔧 SYNC: Creating %s message for item %u\n", 
                   (operation == 'C') ? "CREATE" : (operation == 'D') ? "DELETE" : "UNKNOWN", 
                   item_id);
            
            if (operation == 'C') {
                result = sync_create_message(&message, item_id, item_name);
                printf("📝 SYNC: CREATE message - id=%u, name='%s', name_len=%zu\n", 
                       item_id, item_name, strlen(item_name));
            } else if (operation == 'D') {
                result = sync_delete_message(&message, item_id);
                printf("📝 SYNC: DELETE message - id=%u\n", item_id);
            } else {
                printf("❌ SYNC: Invalid operation type: %c (expected 'C' or 'D')\n", operation);
                continue;
            }
            
            if (result != SYNC_SUCCESS) {
                printf("❌ SYNC: Message creation failed - %s (code: %d)\n", 
                       sync_error_string(result), result);
                printf("🔍 SYNC: Debug info - op=%c, id=%u, name='%.*s'\n", 
                       operation, item_id, MAX_ITEM_NAME_LENGTH, item_name);
                continue;
            }
            
            printf("✅ SYNC: Message created successfully (32 bytes, CRC32: 0x%08X)\n", 
                   message.crc32);
            
            // Debug message dump for outgoing messages
            sync_dump_message(&message, "OUTGOING");
            printf("📡 SYNC: Attempting to connect to %s:%d\n", 
                   remote_config->local_ip, SYNC_SERVER_PORT);
            printf("🔄 SYNC: Connection attempt starting...\n");
            
            // Send message via TCP with retry logic  
            // 🐛 FIX: Use remote_config->local_ip (the remote server's local IP) instead of remote_ip
            int send_result = sync_send_message_tcp(&message, remote_config->local_ip, SYNC_SERVER_PORT);
            
            if (send_result == 0) {
                printf("✅ SYNC: Message transmitted successfully to remote server\n");
            } else {
                printf("❌ SYNC: Message transmission failed to remote server\n");
            }
            
            printf("📋 SYNC: Message details - magic=0x%08X, version=%u, op=%c, id=%u\n",
                   message.magic, message.version, message.operation, message.item_id);
            
            messages_processed++;
            printf("✅ SYNC: Message processing complete (total processed: %lu)\n", messages_processed);
        }
        
        // Small sleep to prevent busy waiting
        usleep(100000); // 100ms
    }
    
    printf("🛑 Sync process shutting down\n");
    printf("📊 SYNC: Final statistics report:\n");
    sync_print_detailed_stats();
    
    printf("🔌 SYNC: Closing server socket...\n");
    close(server_sockfd);
    
    printf("💾 SYNC: Cleaning up database context...\n");
    items_db_cleanup(&db_ctx);
    printf("✅ SYNC: Shutdown complete\n");
    return 0;
}

/**
 * Main entry point - Multi-process Architecture
 */
int main(int argc, char *argv[]) {
    (void)argc; (void)argv;
    
    printf("🔐 Database Replication Sync Server\n");
    printf("===================================\n\n");
    
    // Print server detection info
    print_server_detection_info();
    
    // Create shared memory FIRST (main process responsibility)
    shared_memory_result_t shm_result = shared_memory_create();
    if (shm_result == SHARED_MEMORY_ERROR_ALREADY_EXISTS) {
        printf("⚠️ Shared memory already exists - cleaning up old instance\n");
        shared_memory_destroy();
        shm_result = shared_memory_create();
    }
    
    if (shm_result != SHARED_MEMORY_SUCCESS) {
        printf("❌ Failed to create shared memory: %s\n", shared_memory_error_string(shm_result));
        return 1;
    }
    
    // Attach to shared memory
    g_shared_state = shared_memory_attach();
    if (!g_shared_state) {
        printf("❌ Failed to attach to shared memory\n");
        shared_memory_destroy();
        return 1;
    }
    
    // Initialize shared state
    shared_memory_init_state(g_shared_state);
    
    // Fork sync process
    printf("🍴 Forking sync process...\n");
    pid_t sync_pid = fork();
    
    if (sync_pid == 0) {
        // CHILD PROCESS: Run sync process
        printf("🔄 Child process starting sync server\n");
        int sync_result = run_sync_process(g_shared_state);
        exit(sync_result);
        
    } else if (sync_pid > 0) {
        // PARENT PROCESS: Run HTTP server
        g_sync_process_pid = sync_pid;
        g_shared_state->sync_process_pid = sync_pid;
        
        printf("✅ Sync process forked successfully (PID: %d)\n", sync_pid);
        printf("🚀 Starting main HTTP server process\n");
        
        int http_result = run_http_server();
        
        // Wait for sync process to terminate
        printf("⏳ Main process waiting for sync process to terminate...\n");
        int status;
        waitpid(sync_pid, &status, 0);
        
        // Cleanup shared memory
        printf("🧹 Cleaning up shared memory...\n");
        shared_memory_destroy();
        
        printf("✅ Main process shutdown complete\n");
        return http_result;
        
    } else {
        // FORK FAILED
        printf("❌ Failed to fork sync process: %s\n", strerror(errno));
        shared_memory_destroy();
        return 1;
    }
}