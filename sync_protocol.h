#ifndef SYNC_PROTOCOL_H
#define SYNC_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>
#include <arpa/inet.h>

/**
 * Binary Synchronization Protocol with Strict Validation
 * 
 * EXTREMELY SOLID BINARY PROTOCOL WITH RIGOROUS VALIDATION:
 * - Fixed-size binary messages for performance and security
 * - Network byte order (big-endian) for cross-platform compatibility  
 * - Null byte validation and strict bounds checking
 * - Magic number corruption detection
 * - CRC32 checksums for message integrity
 * - Operation type validation with strict enum checking
 * - Length validation with maximum bounds enforcement
 * - No buffer overflows possible with fixed message format
 */

// Protocol version and magic numbers
#define SYNC_PROTOCOL_VERSION     1
#define SYNC_MESSAGE_MAGIC        0xDEADBEEF
#define SYNC_RESPONSE_MAGIC       0xCAFEBABE

// Maximum item name length in sync messages  
#define SYNC_MAX_NAME_LENGTH      15

// Message types (single byte, strict validation)
typedef enum {
    SYNC_OP_CREATE = 'C',    // 0x43 - Create item
    SYNC_OP_DELETE = 'D',    // 0x44 - Delete item  
    SYNC_OP_PING   = 'P',    // 0x50 - Ping/health check
    SYNC_OP_ACK    = 'A',    // 0x41 - Acknowledgment
    SYNC_OP_NACK   = 'N'     // 0x4E - Negative acknowledgment
} sync_operation_t;

// Error codes for sync operations
typedef enum {
    SYNC_SUCCESS = 0,
    SYNC_ERROR_INVALID_MAGIC = -1,
    SYNC_ERROR_INVALID_VERSION = -2,
    SYNC_ERROR_INVALID_OPERATION = -3,
    SYNC_ERROR_INVALID_LENGTH = -4,
    SYNC_ERROR_CHECKSUM_MISMATCH = -5,
    SYNC_ERROR_NULL_BYTE_FOUND = -6,
    SYNC_ERROR_NAME_TOO_LONG = -7,
    SYNC_ERROR_INVALID_ID = -8,
    SYNC_ERROR_BUFFER_OVERFLOW = -9,
    SYNC_ERROR_MALFORMED_MESSAGE = -10,
    SYNC_ERROR_CONNECTION_FAILED = -11,
    SYNC_ERROR_SEND_FAILED = -12,
    SYNC_ERROR_RECEIVE_FAILED = -13
} sync_result_t;

/**
 * FIXED-SIZE BINARY MESSAGE FORMAT (32 bytes total)
 * 
 * All integers are in network byte order (big-endian)
 * Fixed size prevents buffer overflow attacks
 * CRC32 checksum provides corruption detection
 */
typedef struct __attribute__((packed)) {
    uint32_t magic;              // 0x00: Magic number (0xDEADBEEF)
    uint8_t version;             // 0x04: Protocol version (1)
    uint8_t operation;           // 0x05: Operation type (C/D/P/A/N)
    uint16_t reserved;           // 0x06: Reserved for future use (must be 0)
    uint32_t item_id;           // 0x08: Item ID (network byte order)
    uint8_t name_length;         // 0x0C: Name length (0-16)
    char name[15];              // 0x0D: Item name (15 bytes max)
    uint32_t crc32;             // 0x1C: CRC32 checksum of preceding bytes
} sync_message_t;

/**
 * FIXED-SIZE BINARY RESPONSE FORMAT (16 bytes total)
 */
typedef struct __attribute__((packed)) {
    uint32_t magic;              // 0x00: Response magic (0xCAFEBABE)
    uint8_t version;             // 0x04: Protocol version
    uint8_t status;              // 0x05: Response status (A/N)
    uint16_t error_code;         // 0x06: Error code (if status is N)
    uint32_t item_id;           // 0x08: Item ID (echoed from request)
    uint32_t crc32;             // 0x0C: CRC32 checksum
} sync_response_t;

// Compile-time validations for protocol integrity
_Static_assert(sizeof(sync_message_t) == 32, "sync_message_t must be exactly 32 bytes");
_Static_assert(sizeof(sync_response_t) == 16, "sync_response_t must be exactly 16 bytes");
_Static_assert(SYNC_MAX_NAME_LENGTH <= 15, "Name length must not exceed 15 characters");

/**
 * Create a CREATE operation message with strict validation
 * @param msg Output message buffer
 * @param item_id Item ID (must be > 0)
 * @param name Item name (max 16 chars, null-terminated, no embedded nulls)
 * @return SYNC_SUCCESS or error code
 */
sync_result_t sync_create_message(sync_message_t* msg, uint32_t item_id, const char* name);

/**
 * Create a DELETE operation message with strict validation
 * @param msg Output message buffer  
 * @param item_id Item ID (must be > 0)
 * @return SYNC_SUCCESS or error code
 */
sync_result_t sync_delete_message(sync_message_t* msg, uint32_t item_id);

/**
 * Create a PING message for health checking
 * @param msg Output message buffer
 * @return SYNC_SUCCESS or error code
 */
sync_result_t sync_ping_message(sync_message_t* msg);

/**
 * Validate incoming message with RIGOROUS checks
 * @param msg Message to validate
 * @return SYNC_SUCCESS if valid, specific error code if invalid
 */
sync_result_t sync_validate_message(const sync_message_t* msg);

/**
 * Validate message name field with NULL byte detection
 * @param name Name field from message
 * @param length Declared length
 * @return SYNC_SUCCESS if valid, error code if invalid
 */
sync_result_t sync_validate_name(const char* name, uint8_t length);

/**
 * Create response message
 * @param response Output response buffer
 * @param item_id Item ID to echo
 * @param success 1 for ACK, 0 for NACK
 * @param error_code Error code (if NACK)
 * @return SYNC_SUCCESS or error code
 */
sync_result_t sync_create_response(sync_response_t* response, uint32_t item_id, 
                                 int success, uint16_t error_code);

/**
 * Validate incoming response message
 * @param response Response to validate
 * @return SYNC_SUCCESS if valid, error code if invalid
 */
sync_result_t sync_validate_response(const sync_response_t* response);

/**
 * Calculate CRC32 checksum for message validation
 * @param data Data buffer
 * @param length Length of data
 * @return CRC32 checksum
 */
uint32_t sync_calculate_crc32(const void* data, size_t length);

/**
 * Convert network byte order to host byte order for message parsing
 * @param msg Message to convert (modified in place)
 */
void sync_message_ntoh(sync_message_t* msg);

/**
 * Convert host byte order to network byte order for message transmission
 * @param msg Message to convert (modified in place)
 */
void sync_message_hton(sync_message_t* msg);

/**
 * Convert network byte order to host byte order for response parsing
 * @param response Response to convert (modified in place)
 */
void sync_response_ntoh(sync_response_t* response);

/**
 * Convert host byte order to network byte order for response transmission
 * @param response Response to convert (modified in place)
 */
void sync_response_hton(sync_response_t* response);

/**
 * Send message over TCP socket with validation
 * @param sockfd Socket file descriptor
 * @param msg Message to send
 * @return SYNC_SUCCESS or error code
 */
sync_result_t sync_send_message(int sockfd, const sync_message_t* msg);

/**
 * Receive message from TCP socket with validation
 * @param sockfd Socket file descriptor
 * @param msg Output message buffer
 * @return SYNC_SUCCESS or error code
 */
sync_result_t sync_receive_message(int sockfd, sync_message_t* msg);

/**
 * Send response over TCP socket
 * @param sockfd Socket file descriptor
 * @param response Response to send
 * @return SYNC_SUCCESS or error code
 */
sync_result_t sync_send_response(int sockfd, const sync_response_t* response);

/**
 * Receive response from TCP socket with validation
 * @param sockfd Socket file descriptor
 * @param response Output response buffer
 * @return SYNC_SUCCESS or error code
 */
sync_result_t sync_receive_response(int sockfd, sync_response_t* response);

/**
 * Convert error code to human-readable string
 * @param error Error code
 * @return Error description string
 */
const char* sync_error_string(sync_result_t error);

/**
 * Convert operation type to human-readable string
 * @param operation Operation type
 * @return Operation description string
 */
const char* sync_operation_string(sync_operation_t operation);

/**
 * Print message details for debugging (sanitized output)
 * @param msg Message to print
 */
void sync_print_message(const sync_message_t* msg);

/**
 * Print response details for debugging
 * @param response Response to print
 */
void sync_print_response(const sync_response_t* response);

/**
 * Validate operation type with strict enum checking
 * @param operation Operation byte
 * @return SYNC_SUCCESS if valid operation, error code if invalid
 */
sync_result_t sync_validate_operation(uint8_t operation);

/**
 * Sanitize string for safe printing (removes control characters)
 * @param str Input string
 * @param output Output buffer
 * @param output_size Output buffer size
 */
void sync_sanitize_string(const char* str, char* output, size_t output_size);

#endif // SYNC_PROTOCOL_H