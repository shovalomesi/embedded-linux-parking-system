/**
 * @file protocol.h
 * @brief Common parking system protocol definitions.
 *
 * Defines shared constants, event types, request structures,
 * and error codes for the parking system components.
 */

#ifndef PARKING_PROTOCOL_H
#define PARKING_PROTOCOL_H

#include <stdint.h>

/** Protocol version. */
#define PARKING_PROTOCOL_VERSION 1U

/** Maximum TCP message length, including newline. */
#define PARKING_MAX_MESSAGE_LENGTH 128U

/** Buffer size including the terminating null character. */
#define PARKING_MESSAGE_BUFFER_SIZE \
    (PARKING_MAX_MESSAGE_LENGTH + 1U)

/** Number of fields in a parking request. */
#define PARKING_REQUEST_FIELD_COUNT 4U

/** TCP message field separator. */
#define PARKING_FIELD_SEPARATOR ','

/** TCP message terminator. */
#define PARKING_MESSAGE_TERMINATOR '\n'

/** GPS coordinate limits. */
#define PARKING_MIN_LATITUDE  (-90.0)
#define PARKING_MAX_LATITUDE  (90.0)
#define PARKING_MIN_LONGITUDE (-180.0)
#define PARKING_MAX_LONGITUDE (180.0)

/** Time and currency conversion constants. */
#define PARKING_SECONDS_PER_HOUR 3600U
#define PARKING_AGOROT_PER_ILS 100U

/**
 * @brief Supported parking event types.
 */
typedef enum
{
    PARKING_EVENT_INVALID = 0,
    PARKING_EVENT_START,
    PARKING_EVENT_END
} parking_event_t;

/**
 * @brief Parsed parking request.
 *
 * This structure represents a request in local memory.
 * It must not be transmitted directly over TCP or I2C.
 */
typedef struct
{
    parking_event_t event;
    uint32_t customer_id;
    double latitude;
    double longitude;
} parking_request_t;

/**
 * @brief Parking protocol processing status codes.
 */
typedef enum
{
    PARKING_STATUS_OK = 0,
    PARKING_ERROR_INVALID_FORMAT,
    PARKING_ERROR_INVALID_EVENT,
    PARKING_ERROR_INVALID_CUSTOMER_ID,
    PARKING_ERROR_INVALID_COORDINATES,
    PARKING_ERROR_MESSAGE_TOO_LONG,
    PARKING_ERROR_UNKNOWN_CITY,
    PARKING_ERROR_ALREADY_ACTIVE,
    PARKING_ERROR_NO_ACTIVE_SESSION,
    PARKING_ERROR_INTERNAL
} parking_status_t;

#endif /* PARKING_PROTOCOL_H */
