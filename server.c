/**
 * Database Replication Sync Server
 *
 * Multi-process HTTP server with database replication:
 * - HTTP server process: REST API for items (GET, POST, DELETE)
 * - Sync subprocess: Binary TCP protocol for server-to-server replication
 * - Shared memory coordination between processes
 * - libmdbx database with auto-increment IDs
 * - Milan Zen3 page allocator integration for performance
 */

#define _GNU_SOURCE

#include "items_db.h"
#include "sync_protocol.h"
#include "../../include/ipc/shared_memory.h"
#include "../../include/ipc/process_manager.h"

// libusockets includes
#include <libusockets.h>

// Standard includes
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <errno.h>
#include <sys/wait.h>
#include <arpa/inet.h>

// Configuration
#define HTTP_SERVER_PORT 2053
#define SYNC_SERVER_PORT 5432
#define MAX_REQUEST_SIZE 4096
#define MAX_RESPONSE_SIZE 8192
#define SSL 1  // HTTPS with CloudFlare origin certificates

// Global state
static shared_state_t* g_shared_state = NULL;
static items_db_context_t g_db_context;
static int g_server_running = 1;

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
 * Signal handler for graceful shutdown
 */
void signal_handler(int signal) {
    if (signal == SIGINT || signal == SIGTERM) {
        printf("\n🛑 Received shutdown signal, stopping server...\n");
        g_server_running = 0;
        
        if (g_shared_state) {
            shared_memory_signal_shutdown(g_shared_state);
        }
    }
}

/**
 * Loop event handlers (required by libusockets)
 */
void on_wakeup(struct us_loop_t *loop) {
    (void)loop;
}

void on_pre(struct us_loop_t *loop) {
    (void)loop;
}

void on_post(struct us_loop_t *loop) {
    (void)loop;
}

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
    char *line_end = strstr(data, "\r\n");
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

    // Parse headers
    char headers[header_length + 1];
    strncpy(headers, data, header_length);
    headers[header_length] = '\0';

    // Look for Content-Type header
    char *content_type = strstr(headers, "Content-Type: ");
    if (content_type) {
        content_type += 14;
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

    return (written >= (int)output_size || written < 0) ? -1 : written;
}

/**
 * Send replication message (fire-and-forget)
 */
void replicate_operation(char operation, uint32_t item_id, const char* name) {
    if (!g_shared_state) return;
    
    // TODO: Send to sync process via shared memory queue
    // For now, just update statistics
    shared_memory_update_stats(g_shared_state, operation, 0); // Assume failed for now
    
    printf("🔄 Replication queued: %c item_id=%u name=%s\n", 
           operation, item_id, name ? name : "");
}

/**
 * Generate JSON error response
 */
void generate_error_response(const char* error_message, char* output, size_t output_size) {
    snprintf(output, output_size, "{\"error\":\"%s\"}", error_message);
}

/**
 * Handle GET /api/v1/items - List all items
 */
void handle_get_items(http_response_t *response) {
    item_t* items = NULL;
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
    strcpy(response->content_type, "application/json");
    
    if (count == 0) {
        strcpy(response->body, "{\"items\":[]}");
    } else {
        // Build JSON array
        char* ptr = response->body;
        size_t remaining = sizeof(response->body);
        int written = snprintf(ptr, remaining, "{\"items\":[");
        ptr += written;
        remaining -= written;
        
        for (size_t i = 0; i < count && remaining > 50; i++) {
            written = snprintf(ptr, remaining, "%s{\"id\":%u,\"name\":\"%s\"}",
                             i > 0 ? "," : "", items[i].id, items[i].name);
            ptr += written;
            remaining -= written;
        }
        
        if (remaining > 2) {
            strcpy(ptr, "]}");
        }
    }
    
    response->body_length = strlen(response->body);
    response->status_code = 200;
    
    if (items) {
        free(items);
    }
}

/**
 * Handle POST /api/v1/items - Create new item
 */
void handle_post_items(const http_request_t *request, http_response_t *response) {
    // Simple JSON parsing - look for "name" field
    char *name_start = strstr(request->body, "\"name\"");
    if (!name_start) {
        response->status_code = 400;
        strcpy(response->content_type, "application/json");
        generate_error_response("Missing name field", response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
        return;
    }
    
    // Find the value after "name":"
    char *value_start = strchr(name_start, ':');
    if (!value_start) {
        response->status_code = 400;
        strcpy(response->content_type, "application/json");
        generate_error_response("Invalid JSON format", response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
        return;
    }
    
    // Skip whitespace and quote
    value_start++;
    while (*value_start == ' ' || *value_start == '\t') value_start++;
    if (*value_start != '\"') {
        response->status_code = 400;
        strcpy(response->content_type, "application/json");
        generate_error_response("Name must be a string", response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
        return;
    }
    value_start++; // Skip opening quote
    
    // Find closing quote
    char *value_end = strchr(value_start, '\"');
    if (!value_end) {
        response->status_code = 400;
        strcpy(response->content_type, "application/json");
        generate_error_response("Unterminated string", response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
        return;
    }
    
    // Extract name
    size_t name_length = value_end - value_start;
    if (name_length > MAX_ITEM_NAME_LENGTH) {
        response->status_code = 400;
        strcpy(response->content_type, "application/json");
        generate_error_response("Name too long (max 16 characters)", response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
        return;
    }
    
    char item_name[MAX_ITEM_NAME_LENGTH + 1];
    strncpy(item_name, value_start, name_length);
    item_name[name_length] = '\0';
    
    // Create item in database
    item_t created_item;
    items_db_result_t result = items_db_create_item(&g_db_context, item_name, &created_item);
    if (result != ITEMS_DB_SUCCESS) {
        response->status_code = 400;
        strcpy(response->content_type, "application/json");
        generate_error_response(items_db_error_string(result), response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
        return;
    }
    
    // Send replication (fire-and-forget)
    replicate_operation('C', created_item.id, created_item.name);
    
    // Generate success response
    response->status_code = 201;
    strcpy(response->content_type, "application/json");
    snprintf(response->body, sizeof(response->body), 
             "{\"id\":%u,\"name\":\"%s\"}", 
             created_item.id, created_item.name);
    response->body_length = strlen(response->body);
}

/**
 * Handle DELETE /api/v1/items/:itemId
 */
void handle_delete_item(const char* path, http_response_t *response) {
    // Extract item ID from path /api/v1/items/:itemId
    const char* id_start = strrchr(path, '/');
    if (!id_start) {
        response->status_code = 400;
        strcpy(response->content_type, "application/json");
        generate_error_response("Invalid path format", response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
        return;
    }
    id_start++; // Skip the '/'
    
    // Parse item ID
    char *endptr;
    unsigned long item_id = strtoul(id_start, &endptr, 10);
    if (*endptr != '\0' || item_id == 0 || item_id > UINT32_MAX) {
        response->status_code = 400;
        strcpy(response->content_type, "application/json");
        generate_error_response("Invalid item ID", response->body, sizeof(response->body));
        response->body_length = strlen(response->body);
        return;
    }
    
    // Delete item from database
    items_db_result_t result = items_db_delete_item(&g_db_context, (uint32_t)item_id);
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
    
    // Send replication (fire-and-forget)
    replicate_operation('D', (uint32_t)item_id, NULL);
    
    // Generate success response
    response->status_code = 200;
    strcpy(response->content_type, "application/json");
    strcpy(response->body, "{\"message\":\"Item deleted successfully\"}");
    response->body_length = strlen(response->body);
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
    if (strncmp(request->path, "/api/v1/items", 13) == 0) {
        if (strcmp(request->method, "GET") == 0 && strlen(request->path) == 13) {
            // GET /api/v1/items
            handle_get_items(response);
        } else if (strcmp(request->method, "POST") == 0 && strlen(request->path) == 13) {
            // POST /api/v1/items
            handle_post_items(request, response);
        } else if (strcmp(request->method, "DELETE") == 0 && strlen(request->path) > 13) {
            // DELETE /api/v1/items/:itemId
            handle_delete_item(request->path, response);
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
    const char *header_end = strstr(data, "\r\n\r\n");
    if (!header_end) {
        return 0;  // Headers incomplete
    }

    size_t header_length = header_end - data;
    size_t expected_body_length = 0;
    char *cl_start = strstr(data, "Content-Length: ");
    if (cl_start && cl_start < header_end) {
        cl_start += 16;
        char *cl_end = strstr(cl_start, "\r\n");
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

    size_t body_start = header_length + 4;
    size_t actual_body_length = (length > body_start) ? (length - body_start) : 0;

    if (expected_body_length > 0) {
        return actual_body_length >= expected_body_length ? 1 : 0;
    }

    return 1; // No body expected
}

/**
 * HTTP socket data handler
 */
struct us_socket_t *on_http_data(struct us_socket_t *s, char *data, int length) {
    if (length <= 0) {
        return s;
    }

    socket_state_t *state = (socket_state_t *)us_socket_ext(SSL, s);

    printf("📨 Received %d bytes: %.*s\n", length, length > 50 ? 50 : length, data);

    // Reset timeout on activity
    us_socket_timeout(SSL, s, 30);

    // Check if this is a new HTTP request (starts with method)
    if (length > 3 && (data[0] == 'G' || data[0] == 'P' || data[0] == 'D' || data[0] == 'H')) {
        // Reset buffer for new request
        state->buffer_used = 0;
    }

    if (state->buffer_used + length > MAX_REQUEST_SIZE) {
        const char *too_large =
            "HTTP/1.1 413 Payload Too Large\r\n"
            "Content-Type: application/json\r\n"
            "Content-Length: 33\r\n"
            "Connection: close\r\n"
            "\r\n"
            "{\"error\":\"Request too large\"}";
        us_socket_write(SSL, s, too_large, strlen(too_large), 0);
        return us_socket_close(SSL, s, 0, NULL);
    }

    memcpy(state->buffer + state->buffer_used, data, length);
    state->buffer_used += length;

    int complete_status = is_request_complete(state->buffer, state->buffer_used);
    if (complete_status == 0) {
        return s;  // Wait for more data
    }

    // Parse the complete HTTP request
    http_request_t request;
    if (parse_http_request(state->buffer, state->buffer_used, &request) != 0) {
        const char *bad_request =
            "HTTP/1.1 400 Bad Request\r\n"
            "Content-Type: application/json\r\n"
            "Content-Length: 27\r\n"
            "Connection: close\r\n"
            "\r\n"
            "{\"error\":\"Bad Request\"}";
        us_socket_write(SSL, s, bad_request, strlen(bad_request), 0);
        return us_socket_close(SSL, s, 0, NULL);
    }

    // Handle the request
    http_response_t response;
    handle_request(&request, &response);

    // Build response string
    char response_str[MAX_RESPONSE_SIZE + 512];
    if (build_http_response(&response, response_str, sizeof(response_str)) > 0) {
        us_socket_write(SSL, s, response_str, strlen(response_str), 0);
        printf("📤 Sent response: %d\n", response.status_code);
    }

    // Check if client wants to keep connection alive
    const char *connection_header = strstr(state->buffer, "Connection: keep-alive");
    if (connection_header && connection_header < strstr(state->buffer, "\r\n\r\n")) {
        printf("🔄 Keeping connection alive for next request\n");
        // Reset buffer for next request on same connection
        state->buffer_used = 0;
        state->request_complete = 0;
        return s;  // Keep connection open
    } else {
        printf("🔚 Closing connection as requested\n");
        return us_socket_close(SSL, s, 0, NULL);
    }
}

/**
 * HTTP socket handlers
 */
struct us_socket_t *on_http_close(struct us_socket_t *s, int code, void *reason) {
    (void)reason;
    (void)code;
    printf("📞 Client disconnected (code: %d)\n", code);
    return s;
}

struct us_socket_t *on_http_open(struct us_socket_t *s, int is_client, char *ip, int ip_length) {
    (void)is_client;

    socket_state_t *state = (socket_state_t *)us_socket_ext(SSL, s);
    memset(state, 0, sizeof(socket_state_t));
    us_socket_timeout(SSL, s, 30);
    
    printf("📞 Client connected from IP: %.*s\n", ip_length, ip);
    return s;
}

struct us_socket_t *on_http_timeout(struct us_socket_t *s) {
    printf("⏰ Connection timeout\n");
    return us_socket_close(SSL, s, 0, NULL);
}

struct us_socket_t *on_http_end(struct us_socket_t *s) {
    printf("📞 Client ended connection\n");
    return us_socket_close(SSL, s, 0, NULL);
}

/**
 * HTTP writable handler for response streaming
 */
struct us_socket_t *on_http_writable(struct us_socket_t *s) {
    printf("📝 Socket writable\n");
    return s;
}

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
    printf("🚀 Starting HTTP server process (PID: %d)\n", getpid());
    
    // Set up signal handlers
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    // Create shared memory
    shared_memory_result_t shm_result = shared_memory_create();
    if (shm_result == SHARED_MEMORY_ERROR_ALREADY_EXISTS) {
        // Try to attach to existing
        g_shared_state = shared_memory_attach();
        if (!g_shared_state) {
            printf("❌ Failed to attach to shared memory\n");
            return 1;
        }
    } else if (shm_result != SHARED_MEMORY_SUCCESS) {
        printf("❌ Failed to create shared memory: %s\n", shared_memory_error_string(shm_result));
        return 1;
    } else {
        g_shared_state = shared_memory_attach();
        if (!g_shared_state) {
            printf("❌ Failed to attach to shared memory after creation\n");
            return 1;
        }
    }
    
    // Set HTTP server PID in shared state
    g_shared_state->http_server_pid = getpid();
    
    // Initialize database
    items_db_set_shared_state(g_shared_state);
    items_db_result_t db_result = items_db_init(&g_db_context);
    if (db_result != ITEMS_DB_SUCCESS) {
        printf("❌ Failed to initialize database: %s\n", items_db_error_string(db_result));
        shared_memory_destroy();
        return 1;
    }
    g_shared_state->db_initialized = 1;
    
    // Create uSockets event loop
    struct us_loop_t *loop = us_create_loop(0, on_wakeup, on_pre, on_post, 0);
    if (!loop) {
        printf("❌ Failed to create event loop\n");
        items_db_cleanup(&g_db_context);
        shared_memory_destroy();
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
        printf("   Please ensure cert.pem and private/key.pem exist and are readable\n");
        us_loop_free(loop);
        items_db_cleanup(&g_db_context);
        shared_memory_destroy();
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
    on_http_listen(listen_socket, 0);
    
    if (!listen_socket) {
        printf("❌ Failed to start HTTPS server\n");
        us_socket_context_free(SSL, http_context);
        us_loop_free(loop);
        items_db_cleanup(&g_db_context);
        shared_memory_destroy();
        return 1;
    }
    
    printf("✅ HTTP server started successfully\n");
    
    // TODO: Start sync subprocess here
    
    // Run event loop
    printf("🔄 Running HTTP server event loop...\n");
    printf("✅ Server is now ready to accept connections on https://localhost:2053\n");
    while (g_server_running) {
        us_loop_run(loop);
    }
    
    printf("🛑 Shutting down HTTP server...\n");
    
    // Cleanup
    us_socket_context_free(SSL, http_context);
    us_loop_free(loop);
    items_db_cleanup(&g_db_context);
    shared_memory_destroy();
    
    printf("✅ HTTP server shutdown complete\n");
    return 0;
}

/**
 * Main entry point
 */
int main(int argc, char *argv[]) {
    (void)argc; // Suppress unused parameter warning
    (void)argv; // Suppress unused parameter warning
    printf("🔐 Database Replication Sync Server\n");
    printf("===================================\n\n");
    
    // For now, just run the HTTP server
    // TODO: Add multi-process support
    return run_http_server();
}