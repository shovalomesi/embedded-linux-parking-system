/**
 * @file protocol_parser.h
 * @brief Parking protocol parsing interface.
 *
 * Provides functions for validating and parsing parking
 * requests and converting status codes to text.
 */

#ifndef PARKING_PROTOCOL_PARSER_H
#define PARKING_PROTOCOL_PARSER_H

#include <stddef.h>
#include "protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Parse a complete parking request message.
 *
 * @param message Input message including the newline terminator.
 * @param length Message length in bytes, excluding any null terminator.
 * @param request Pointer to the output request structure.
 *
 * @return PARKING_STATUS_OK on success, or an error status.
 *
 * @note The output structure is unchanged on failure.
 * @note The input buffer is not modified.
 */
parking_status_t parking_parse_request(
    const char *message,
    size_t length,
    parking_request_t *request
);

/**
 * @brief Convert a protocol status code to text.
 *
 * @param status Protocol status code.
 * @return Pointer to a constant status string.
 */
const char *parking_status_to_string(
    parking_status_t status
);

#ifdef __cplusplus
}
#endif

#endif /* PARKING_PROTOCOL_PARSER_H */