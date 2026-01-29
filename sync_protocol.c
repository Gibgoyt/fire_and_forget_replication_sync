#include "sync_protocol.h"
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include <sys/socket.h>
#include <ctype.h>

// CRC32 lookup table (standard IEEE 802.3 polynomial)
static const uint32_t crc32_table[256] = {
    0x00000000, 0x77073096, 0xee0e612c, 0x990951ba, 0x076dc419, 0x706af48f,
    0xe963a535, 0x9e6495a3, 0x0edb8832, 0x79dcb8a4, 0xe0d5e91e, 0x97d2d988,
    0x09b64c2b, 0x7eb17cbd, 0xe7b82d07, 0x90bf1d91, 0x1db71064, 0x6ab020f2,
    0xf3b97148, 0x84be41de, 0x1adad47d, 0x6ddde4eb, 0xf4d4b551, 0x83d385c7,
    0x136c9856, 0x646ba8c0, 0xfd62f97a, 0x8a65c9ec, 0x14015c4f, 0x63066cd9,
    0xfa0f3d63, 0x8d080df5, 0x3b6e20c8, 0x4c69105e, 0xd56041e4, 0xa2677172,
    0x3c03e4d1, 0x4b04d447, 0xd20d85fd, 0xa50ab56b, 0x35b5a8fa, 0x42b2986c,
    0xdbbbc9d6, 0xacbcf940, 0x32d86ce3, 0x45df5c75, 0xdcd60dcf, 0xabd13d59,
    0x26d930ac, 0x51de003a, 0xc8d75180, 0xbfd06116, 0x21b4f4b5, 0x56b3c423,
    0xcfba9599, 0xb8bda50f, 0x2802b89e, 0x5f058808, 0xc60cd9b2, 0xb10be924,
    0x2f6f7c87, 0x58684c11, 0xc1611dab, 0xb6662d3d, 0x76dc4190, 0x01db7106,
    0x98d220bc, 0xefd5102a, 0x71b18589, 0x06b6b51f, 0x9fbfe4a5, 0xe8b8d433,
    0x7807c9a2, 0x0f00f934, 0x9609a88e, 0xe10e9818, 0x7f6a0dbb, 0x086d3d2d,
    0x91646c97, 0xe6635c01, 0x6b6b51f4, 0x1c6c6162, 0x856530d8, 0xf262004e,
    0x6c0695ed, 0x1b01a57b, 0x8208f4c1, 0xf50fc457, 0x65b0d9c6, 0x12b7e950,
    0x8bbeb8ea, 0xfcb9887c, 0x62dd1ddf, 0x15da2d49, 0x8cd37cf3, 0xfbd44c65,
    0x4db26158, 0x3ab551ce, 0xa3bc0074, 0xd4bb30e2, 0x4adfa541, 0x3dd895d7,
    0xa4d1c46d, 0xd3d6f4fb, 0x4369e96a, 0x346ed9fc, 0xad678846, 0xda60b8d0,
    0x44042d73, 0x33031de5, 0xaa0a4c5f, 0xdd0d7cc9, 0x5005713c, 0x270241aa,
    0xbe0b1010, 0xc90c2086, 0x5768b525, 0x206f85b3, 0xb966d409, 0xce61e49f,
    0x5edef90e, 0x29d9c998, 0xb0d09822, 0xc7d7a8b4, 0x59b33d17, 0x2eb40d81,
    0xb7bd5c3b, 0xc0ba6cad, 0xedb88320, 0x9abfb3b6, 0x03b6e20c, 0x74b1d29a,
    0xead54739, 0x9dd277af, 0x04db2615, 0x73dc1683, 0xe3630b12, 0x94643b84,
    0x0d6d6a3e, 0x7a6a5aa8, 0xe40ecf0b, 0x9309ff9d, 0x0a00ae27, 0x7d079eb1,
    0xf00f9344, 0x8708a3d2, 0x1e01f268, 0x6906c2fe, 0xf762575d, 0x806567cb,
    0x196c3671, 0x6e6b06e7, 0xfed41b76, 0x89d32be0, 0x10da7a5a, 0x67dd4acc,
    0xf9b9df6f, 0x8ebeeff9, 0x17b7be43, 0x60b08ed5, 0xd6d6a3e8, 0xa1d1937e,
    0x38d8c2c4, 0x4fdff252, 0xd1bb67f1, 0xa6bc5767, 0x3fb506dd, 0x48b2364b,
    0xd80d2bda, 0xaf0a1b4c, 0x36034af6, 0x41047a60, 0xdf60efc3, 0xa867df55,
    0x316e8eef, 0x4669be79, 0xcb61b38c, 0xbc66831a, 0x256fd2a0, 0x5268e236,
    0xcc0c7795, 0xbb0b4703, 0x220216b9, 0x5505262f, 0xc5ba3bbe, 0xb2bd0b28,
    0x2bb45a92, 0x5cb36a04, 0xc2d7ffa7, 0xb5d0cf31, 0x2cd99e8b, 0x5bdeae1d,
    0x9b64c2b0, 0xec63f226, 0x756aa39c, 0x026d930a, 0x9c0906a9, 0xeb0e363f,
    0x72076785, 0x05005713, 0x95bf4a82, 0xe2b87a14, 0x7bb12bae, 0x0cb61b38,
    0x92d28e9b, 0xe5d5be0d, 0x7cdcefb7, 0x0bdbdf21, 0x86d3d2d4, 0xf1d4e242,
    0x68ddb3f8, 0x1fda836e, 0x81be16cd, 0xf6b9265b, 0x6fb077e1, 0x18b74777,
    0x88085ae6, 0xff0f6a70, 0x66063bca, 0x11010b5c, 0x8f659eff, 0xf862ae69,
    0x616bffd3, 0x166ccf45, 0xa00ae278, 0xd70dd2ee, 0x4e048354, 0x3903b3c2,
    0xa7672661, 0xd06016f7, 0x4969474d, 0x3e6e77db, 0xaed16a4a, 0xd9d65adc,
    0x40df0b66, 0x37d83bf0, 0xa9bcae53, 0xdebb9ec5, 0x47b2cf7f, 0x30b5ffe9,
    0xbdbdf21c, 0xcabac28a, 0x53b39330, 0x24b4a3a6, 0xbad03605, 0xcdd70693,
    0x54de5729, 0x23d967bf, 0xb3667a2e, 0xc4614ab8, 0x5d681b02, 0x2a6f2b94,
    0xb40bbe37, 0xc30c8ea1, 0x5a05df1b, 0x2d02ef8d
};

/**
 * Calculate CRC32 checksum for message validation
 */
uint32_t sync_calculate_crc32(const void* data, size_t length) {
    const uint8_t* bytes = (const uint8_t*)data;
    uint32_t crc = 0xFFFFFFFF;
    
    for (size_t i = 0; i < length; i++) {
        crc = crc32_table[(crc ^ bytes[i]) & 0xFF] ^ (crc >> 8);
    }
    
    return crc ^ 0xFFFFFFFF;
}

/**
 * Validate operation type with strict enum checking
 */
sync_result_t sync_validate_operation(uint8_t operation) {
    switch (operation) {
        case SYNC_OP_CREATE:
        case SYNC_OP_DELETE:
        case SYNC_OP_PING:
        case SYNC_OP_ACK:
        case SYNC_OP_NACK:
            return SYNC_SUCCESS;
        default:
            return SYNC_ERROR_INVALID_OPERATION;
    }
}

/**
 * Validate message name field with NULL byte detection
 */
sync_result_t sync_validate_name(const char* name, uint8_t length) {
    if (length > SYNC_MAX_NAME_LENGTH) {
        return SYNC_ERROR_NAME_TOO_LONG;
    }
    
    // Check for null bytes in declared length
    for (uint8_t i = 0; i < length; i++) {
        if (name[i] == '\0') {
            return SYNC_ERROR_NULL_BYTE_FOUND;
        }
    }
    
    return SYNC_SUCCESS;
}

/**
 * Create a CREATE operation message with strict validation
 */
sync_result_t sync_create_message(sync_message_t* msg, uint32_t item_id, const char* name) {
    if (msg == NULL || name == NULL) {
        return SYNC_ERROR_INVALID_OPERATION;
    }
    
    if (item_id == 0) {
        return SYNC_ERROR_INVALID_ID;
    }
    
    size_t name_len = strlen(name);
    if (name_len > SYNC_MAX_NAME_LENGTH) {
        return SYNC_ERROR_NAME_TOO_LONG;
    }
    
    // Check for null bytes in name
    if (memchr(name, '\0', name_len) != NULL) {
        return SYNC_ERROR_NULL_BYTE_FOUND;
    }
    
    // Clear message structure
    memset(msg, 0, sizeof(sync_message_t));
    
    // Set fields
    msg->magic = SYNC_MESSAGE_MAGIC;
    msg->version = SYNC_PROTOCOL_VERSION;
    msg->operation = SYNC_OP_CREATE;
    msg->reserved = 0;
    msg->item_id = item_id;
    msg->name_length = (uint8_t)name_len;
    
    // Copy name with explicit null termination
    strncpy(msg->name, name, SYNC_MAX_NAME_LENGTH);
    msg->name[SYNC_MAX_NAME_LENGTH - 1] = '\0';  // Ensure null termination
    
    // Calculate CRC32 (excluding the CRC field itself)
    msg->crc32 = sync_calculate_crc32(msg, sizeof(sync_message_t) - sizeof(msg->crc32));
    
    return SYNC_SUCCESS;
}

/**
 * Create a DELETE operation message with strict validation
 */
sync_result_t sync_delete_message(sync_message_t* msg, uint32_t item_id) {
    if (msg == NULL) {
        return SYNC_ERROR_INVALID_OPERATION;
    }
    
    if (item_id == 0) {
        return SYNC_ERROR_INVALID_ID;
    }
    
    // Clear message structure
    memset(msg, 0, sizeof(sync_message_t));
    
    // Set fields
    msg->magic = SYNC_MESSAGE_MAGIC;
    msg->version = SYNC_PROTOCOL_VERSION;
    msg->operation = SYNC_OP_DELETE;
    msg->reserved = 0;
    msg->item_id = item_id;
    msg->name_length = 0;  // No name for delete
    
    // Name field is zeroed by memset
    
    // Calculate CRC32
    msg->crc32 = sync_calculate_crc32(msg, sizeof(sync_message_t) - sizeof(msg->crc32));
    
    return SYNC_SUCCESS;
}

/**
 * Create a PING message for health checking
 */
sync_result_t sync_ping_message(sync_message_t* msg) {
    if (msg == NULL) {
        return SYNC_ERROR_INVALID_OPERATION;
    }
    
    // Clear message structure
    memset(msg, 0, sizeof(sync_message_t));
    
    // Set fields
    msg->magic = SYNC_MESSAGE_MAGIC;
    msg->version = SYNC_PROTOCOL_VERSION;
    msg->operation = SYNC_OP_PING;
    msg->reserved = 0;
    msg->item_id = 0;  // No item ID for ping
    msg->name_length = 0;  // No name for ping
    
    // Calculate CRC32
    msg->crc32 = sync_calculate_crc32(msg, sizeof(sync_message_t) - sizeof(msg->crc32));
    
    return SYNC_SUCCESS;
}

/**
 * Validate incoming message with RIGOROUS checks
 */
sync_result_t sync_validate_message(const sync_message_t* msg) {
    if (msg == NULL) {
        return SYNC_ERROR_INVALID_OPERATION;
    }
    
    // Check magic number
    if (msg->magic != SYNC_MESSAGE_MAGIC) {
        return SYNC_ERROR_INVALID_MAGIC;
    }
    
    // Check protocol version
    if (msg->version != SYNC_PROTOCOL_VERSION) {
        return SYNC_ERROR_INVALID_VERSION;
    }
    
    // Validate operation type
    sync_result_t op_result = sync_validate_operation(msg->operation);
    if (op_result != SYNC_SUCCESS) {
        return op_result;
    }
    
    // Check reserved field (must be 0)
    if (msg->reserved != 0) {
        return SYNC_ERROR_MALFORMED_MESSAGE;
    }
    
    // Validate CRC32
    uint32_t expected_crc = sync_calculate_crc32(msg, sizeof(sync_message_t) - sizeof(msg->crc32));
    if (msg->crc32 != expected_crc) {
        return SYNC_ERROR_CHECKSUM_MISMATCH;
    }
    
    // Validate name field
    if (msg->name_length > 0) {
        sync_result_t name_result = sync_validate_name(msg->name, msg->name_length);
        if (name_result != SYNC_SUCCESS) {
            return name_result;
        }
        
        // For operations that require names, validate ID is not 0
        if (msg->operation == SYNC_OP_CREATE && msg->item_id == 0) {
            return SYNC_ERROR_INVALID_ID;
        }
    }
    
    // For delete operations, ensure no name
    if (msg->operation == SYNC_OP_DELETE) {
        if (msg->name_length != 0) {
            return SYNC_ERROR_MALFORMED_MESSAGE;
        }
        if (msg->item_id == 0) {
            return SYNC_ERROR_INVALID_ID;
        }
    }
    
    return SYNC_SUCCESS;
}

/**
 * Create response message
 */
sync_result_t sync_create_response(sync_response_t* response, uint32_t item_id, 
                                 int success, uint16_t error_code) {
    if (response == NULL) {
        return SYNC_ERROR_INVALID_OPERATION;
    }
    
    // Clear response structure
    memset(response, 0, sizeof(sync_response_t));
    
    // Set fields
    response->magic = SYNC_RESPONSE_MAGIC;
    response->version = SYNC_PROTOCOL_VERSION;
    response->status = success ? SYNC_OP_ACK : SYNC_OP_NACK;
    response->error_code = error_code;
    response->item_id = item_id;
    
    // Calculate CRC32
    response->crc32 = sync_calculate_crc32(response, sizeof(sync_response_t) - sizeof(response->crc32));
    
    return SYNC_SUCCESS;
}

/**
 * Validate incoming response message
 */
sync_result_t sync_validate_response(const sync_response_t* response) {
    if (response == NULL) {
        return SYNC_ERROR_INVALID_OPERATION;
    }
    
    // Check magic number
    if (response->magic != SYNC_RESPONSE_MAGIC) {
        return SYNC_ERROR_INVALID_MAGIC;
    }
    
    // Check protocol version
    if (response->version != SYNC_PROTOCOL_VERSION) {
        return SYNC_ERROR_INVALID_VERSION;
    }
    
    // Validate status
    if (response->status != SYNC_OP_ACK && response->status != SYNC_OP_NACK) {
        return SYNC_ERROR_INVALID_OPERATION;
    }
    
    // Validate CRC32
    uint32_t expected_crc = sync_calculate_crc32(response, sizeof(sync_response_t) - sizeof(response->crc32));
    if (response->crc32 != expected_crc) {
        return SYNC_ERROR_CHECKSUM_MISMATCH;
    }
    
    return SYNC_SUCCESS;
}

/**
 * Convert network byte order to host byte order for message parsing
 */
void sync_message_ntoh(sync_message_t* msg) {
    if (msg == NULL) return;
    
    msg->magic = ntohl(msg->magic);
    msg->reserved = ntohs(msg->reserved);
    msg->item_id = ntohl(msg->item_id);
    msg->crc32 = ntohl(msg->crc32);
    // version, operation, name_length, and name are single bytes or byte arrays
}

/**
 * Convert host byte order to network byte order for message transmission
 */
void sync_message_hton(sync_message_t* msg) {
    if (msg == NULL) return;
    
    msg->magic = htonl(msg->magic);
    msg->reserved = htons(msg->reserved);
    msg->item_id = htonl(msg->item_id);
    msg->crc32 = htonl(msg->crc32);
    // version, operation, name_length, and name are single bytes or byte arrays
}

/**
 * Convert network byte order to host byte order for response parsing
 */
void sync_response_ntoh(sync_response_t* response) {
    if (response == NULL) return;
    
    response->magic = ntohl(response->magic);
    response->error_code = ntohs(response->error_code);
    response->item_id = ntohl(response->item_id);
    response->crc32 = ntohl(response->crc32);
    // version and status are single bytes
}

/**
 * Convert host byte order to network byte order for response transmission
 */
void sync_response_hton(sync_response_t* response) {
    if (response == NULL) return;
    
    response->magic = htonl(response->magic);
    response->error_code = htons(response->error_code);
    response->item_id = htonl(response->item_id);
    response->crc32 = htonl(response->crc32);
    // version and status are single bytes
}

/**
 * Send message over TCP socket with validation
 */
sync_result_t sync_send_message(int sockfd, const sync_message_t* msg) {
    if (sockfd < 0 || msg == NULL) {
        return SYNC_ERROR_INVALID_OPERATION;
    }
    
    // Validate message before sending
    sync_result_t validation = sync_validate_message(msg);
    if (validation != SYNC_SUCCESS) {
        return validation;
    }
    
    // Convert to network byte order
    sync_message_t network_msg = *msg;
    sync_message_hton(&network_msg);
    
    // Send message
    ssize_t sent = send(sockfd, &network_msg, sizeof(network_msg), MSG_NOSIGNAL);
    if (sent != sizeof(network_msg)) {
        if (sent < 0) {
            return SYNC_ERROR_SEND_FAILED;
        } else {
            return SYNC_ERROR_SEND_FAILED; // Partial send
        }
    }
    
    return SYNC_SUCCESS;
}

/**
 * Receive message from TCP socket with validation
 */
sync_result_t sync_receive_message(int sockfd, sync_message_t* msg) {
    if (sockfd < 0 || msg == NULL) {
        return SYNC_ERROR_INVALID_OPERATION;
    }
    
    // Receive message
    ssize_t received = recv(sockfd, msg, sizeof(*msg), MSG_WAITALL);
    if (received != sizeof(*msg)) {
        if (received < 0) {
            return SYNC_ERROR_RECEIVE_FAILED;
        } else if (received == 0) {
            return SYNC_ERROR_CONNECTION_FAILED; // Connection closed
        } else {
            return SYNC_ERROR_RECEIVE_FAILED; // Partial receive
        }
    }
    
    // Convert from network byte order
    sync_message_ntoh(msg);
    
    // Validate received message
    return sync_validate_message(msg);
}

/**
 * Send response over TCP socket
 */
sync_result_t sync_send_response(int sockfd, const sync_response_t* response) {
    if (sockfd < 0 || response == NULL) {
        return SYNC_ERROR_INVALID_OPERATION;
    }
    
    // Validate response before sending
    sync_result_t validation = sync_validate_response(response);
    if (validation != SYNC_SUCCESS) {
        return validation;
    }
    
    // Convert to network byte order
    sync_response_t network_response = *response;
    sync_response_hton(&network_response);
    
    // Send response
    ssize_t sent = send(sockfd, &network_response, sizeof(network_response), MSG_NOSIGNAL);
    if (sent != sizeof(network_response)) {
        return SYNC_ERROR_SEND_FAILED;
    }
    
    return SYNC_SUCCESS;
}

/**
 * Receive response from TCP socket with validation
 */
sync_result_t sync_receive_response(int sockfd, sync_response_t* response) {
    if (sockfd < 0 || response == NULL) {
        return SYNC_ERROR_INVALID_OPERATION;
    }
    
    // Receive response
    ssize_t received = recv(sockfd, response, sizeof(*response), MSG_WAITALL);
    if (received != sizeof(*response)) {
        if (received < 0) {
            return SYNC_ERROR_RECEIVE_FAILED;
        } else if (received == 0) {
            return SYNC_ERROR_CONNECTION_FAILED;
        } else {
            return SYNC_ERROR_RECEIVE_FAILED;
        }
    }
    
    // Convert from network byte order
    sync_response_ntoh(response);
    
    // Validate received response
    return sync_validate_response(response);
}

/**
 * Convert error code to human-readable string
 */
const char* sync_error_string(sync_result_t error) {
    switch (error) {
        case SYNC_SUCCESS:
            return "Success";
        case SYNC_ERROR_INVALID_MAGIC:
            return "Invalid magic number";
        case SYNC_ERROR_INVALID_VERSION:
            return "Invalid protocol version";
        case SYNC_ERROR_INVALID_OPERATION:
            return "Invalid operation";
        case SYNC_ERROR_INVALID_LENGTH:
            return "Invalid length";
        case SYNC_ERROR_CHECKSUM_MISMATCH:
            return "Checksum mismatch";
        case SYNC_ERROR_NULL_BYTE_FOUND:
            return "Null byte found in name";
        case SYNC_ERROR_NAME_TOO_LONG:
            return "Name too long";
        case SYNC_ERROR_INVALID_ID:
            return "Invalid item ID";
        case SYNC_ERROR_BUFFER_OVERFLOW:
            return "Buffer overflow";
        case SYNC_ERROR_MALFORMED_MESSAGE:
            return "Malformed message";
        case SYNC_ERROR_CONNECTION_FAILED:
            return "Connection failed";
        case SYNC_ERROR_SEND_FAILED:
            return "Send failed";
        case SYNC_ERROR_RECEIVE_FAILED:
            return "Receive failed";
        default:
            return "Unknown error";
    }
}

/**
 * Convert operation type to human-readable string
 */
const char* sync_operation_string(sync_operation_t operation) {
    switch (operation) {
        case SYNC_OP_CREATE:
            return "CREATE";
        case SYNC_OP_DELETE:
            return "DELETE";
        case SYNC_OP_PING:
            return "PING";
        case SYNC_OP_ACK:
            return "ACK";
        case SYNC_OP_NACK:
            return "NACK";
        default:
            return "UNKNOWN";
    }
}

/**
 * Sanitize string for safe printing (removes control characters)
 */
void sync_sanitize_string(const char* str, char* output, size_t output_size) {
    if (str == NULL || output == NULL || output_size == 0) {
        return;
    }
    
    size_t i, j;
    for (i = 0, j = 0; str[i] && j < output_size - 1; i++) {
        if (isprint(str[i]) || str[i] == ' ') {
            output[j++] = str[i];
        } else {
            // Replace non-printable with '?'
            output[j++] = '?';
        }
    }
    output[j] = '\0';
}

/**
 * Print message details for debugging (sanitized output)
 */
void sync_print_message(const sync_message_t* msg) {
    if (msg == NULL) {
        printf("❌ NULL message\\n");
        return;
    }
    
    char sanitized_name[SYNC_MAX_NAME_LENGTH + 1];
    sync_sanitize_string(msg->name, sanitized_name, sizeof(sanitized_name));
    
    printf("📤 Sync Message:\\n");
    printf("   Magic: 0x%08X\\n", msg->magic);
    printf("   Version: %u\\n", msg->version);
    printf("   Operation: %c (%s)\\n", msg->operation, sync_operation_string(msg->operation));
    printf("   Reserved: %u\\n", msg->reserved);
    printf("   Item ID: %u\\n", msg->item_id);
    printf("   Name Length: %u\\n", msg->name_length);
    printf("   Name: '%s'\\n", sanitized_name);
    printf("   CRC32: 0x%08X\\n", msg->crc32);
}

/**
 * Print response details for debugging
 */
void sync_print_response(const sync_response_t* response) {
    if (response == NULL) {
        printf("❌ NULL response\\n");
        return;
    }
    
    printf("📥 Sync Response:\\n");
    printf("   Magic: 0x%08X\\n", response->magic);
    printf("   Version: %u\\n", response->version);
    printf("   Status: %c (%s)\\n", response->status, sync_operation_string(response->status));
    printf("   Error Code: %u\\n", response->error_code);
    printf("   Item ID: %u\\n", response->item_id);
    printf("   CRC32: 0x%08X\\n", response->crc32);
}