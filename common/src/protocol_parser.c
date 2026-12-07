/**
 * @file protocol_parser.c
 * @brief Implementation of the parking protocol parser.
 */

#include "protocol_parser.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>

/**
 * @brief Check whether a character is an ASCII digit.
 * @param ch Character to validate.
 * @return true if the character is a digit.
 */
static bool is_digit(char ch)
{
    return ch >= '0' && ch <= '9';
}

/**
 * @brief Parse a positive 32-bit customer identifier.
 * @param text Customer identifier string.
 * @param customer_id Output customer identifier.
 * @return true on successful conversion.
 */
static bool parse_customer_id(
    const char *text,
    uint32_t *customer_id)
{
    uint32_t value = 0U;

    if (*text == '\0')
    {
        return false;
    }

    while (*text != '\0')
    {
        if (!is_digit(*text))
        {
            return false;
        }

        uint32_t digit = (uint32_t)(*text - '0');

        if (value > (UINT32_MAX - digit) / 10U)
        {
            return false;
        }

        value = value * 10U + digit;
        text++;
    }

    if (value == 0U)
    {
        return false;
    }

    *customer_id = value;
    return true;
}

/**
 * @brief Validate the syntax of a decimal number.
 * @param text Decimal number string.
 * @return true if the syntax is valid.
 */
static bool is_decimal_number(const char *text)
{
    bool has_digit = false;
    bool has_dot = false;

    if (*text == '-' || *text == '+')
    {
        text++;
    }

    while (*text != '\0')
    {
        if (is_digit(*text))
        {
            has_digit = true;
        }
        else if (*text == '.' && !has_dot)
        {
            has_dot = true;
        }
        else
        {
            return false;
        }

        text++;
    }

    return has_digit;
}

/**
 * @brief Parse and validate a GPS coordinate.
 * @param text Coordinate string.
 * @param minimum Minimum allowed value.
 * @param maximum Maximum allowed value.
 * @param coordinate Output coordinate.
 * @return true on successful conversion.
 */
static bool parse_coordinate(
    const char *text,
    double minimum,
    double maximum,
    double *coordinate)
{
    char *end = NULL;
    double value;

    if (!is_decimal_number(text))
    {
        return false;
    }

    errno = 0;
    value = strtod(text, &end);

    if (errno != 0 ||
        end == text ||
        *end != '\0' ||
        !isfinite(value) ||
        value < minimum ||
        value > maximum)
    {
        return false;
    }

    *coordinate = value;
    return true;
}

parking_status_t parking_parse_request(
    const char *message,
    size_t length,
    parking_request_t *request)
{
    char buffer[PARKING_MESSAGE_BUFFER_SIZE];
    char *fields[PARKING_REQUEST_FIELD_COUNT];
    size_t field_count = 1U;
    parking_request_t parsed = {0};

    if (message == NULL || request == NULL)
    {
        return PARKING_ERROR_INVALID_FORMAT;
    }

    if (length > PARKING_MAX_MESSAGE_LENGTH)
    {
        return PARKING_ERROR_MESSAGE_TOO_LONG;
    }

    if (length == 0U ||
        message[length - 1U] != PARKING_MESSAGE_TERMINATOR)
    {
        return PARKING_ERROR_INVALID_FORMAT;
    }

    /* Reject non-printable and non-ASCII payload bytes. */
    for (size_t i = 0U; i < length - 1U; i++)
    {
        unsigned char ch = (unsigned char)message[i];

        if (ch < 32U || ch > 126U)
        {
            return PARKING_ERROR_INVALID_FORMAT;
        }
    }

    /* Copy the payload without modifying the input. */
    memcpy(buffer, message, length - 1U);
    buffer[length - 1U] = '\0';

    fields[0] = buffer;

    /* Split the message while preserving empty fields. */
    for (size_t i = 0U; i < length - 1U; i++)
    {
        if (buffer[i] == PARKING_FIELD_SEPARATOR)
        {
            if (field_count >= PARKING_REQUEST_FIELD_COUNT)
            {
                return PARKING_ERROR_INVALID_FORMAT;
            }

            buffer[i] = '\0';
            fields[field_count++] = &buffer[i + 1U];
        }
    }

    if (field_count != PARKING_REQUEST_FIELD_COUNT)
    {
        return PARKING_ERROR_INVALID_FORMAT;
    }

    /* Validate event type. */
    if (strcmp(fields[0], "START") == 0)
    {
        parsed.event = PARKING_EVENT_START;
    }
    else if (strcmp(fields[0], "END") == 0)
    {
        parsed.event = PARKING_EVENT_END;
    }
    else
    {
        return PARKING_ERROR_INVALID_EVENT;
    }

    /* Validate customer identifier. */
    if (!parse_customer_id(fields[1], &parsed.customer_id))
    {
        return PARKING_ERROR_INVALID_CUSTOMER_ID;
    }

    /* Validate GPS coordinates. */
    if (!parse_coordinate(
            fields[2],
            PARKING_MIN_LATITUDE,
            PARKING_MAX_LATITUDE,
            &parsed.latitude) ||
        !parse_coordinate(
            fields[3],
            PARKING_MIN_LONGITUDE,
            PARKING_MAX_LONGITUDE,
            &parsed.longitude))
    {
        return PARKING_ERROR_INVALID_COORDINATES;
    }

    /* Update the output only after successful validation. */
    *request = parsed;

    return PARKING_STATUS_OK;
}

const char *parking_status_to_string(
    parking_status_t status)
{
    switch (status)
    {
        case PARKING_STATUS_OK:
            return "OK";

        case PARKING_ERROR_INVALID_FORMAT:
            return "INVALID_FORMAT";

        case PARKING_ERROR_INVALID_EVENT:
            return "INVALID_EVENT";

        case PARKING_ERROR_INVALID_CUSTOMER_ID:
            return "INVALID_CUSTOMER_ID";

        case PARKING_ERROR_INVALID_COORDINATES:
            return "INVALID_COORDINATES";

        case PARKING_ERROR_MESSAGE_TOO_LONG:
            return "MESSAGE_TOO_LONG";

        case PARKING_ERROR_UNKNOWN_CITY:
            return "UNKNOWN_CITY";

        case PARKING_ERROR_ALREADY_ACTIVE:
            return "PARKING_ALREADY_ACTIVE";

        case PARKING_ERROR_NO_ACTIVE_SESSION:
            return "NO_ACTIVE_PARKING";

        case PARKING_ERROR_INTERNAL:
        default:
            return "INTERNAL_ERROR";
    }
}