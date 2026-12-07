/**
 * @file test_protocol_parser.c
 * @brief Unit tests for the parking protocol parser.
 */

#include "protocol_parser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static unsigned int passed = 0U;
static unsigned int failed = 0U;

/**
 * @brief Record and display a test result.
 * @param name Test description.
 * @param condition Nonzero when the test passes.
 */
static void check(const char *name, int condition)
{
    if (condition)
    {
        printf("[PASS] %s\n", name);
        passed++;
    }
    else
    {
        printf("[FAIL] %s\n", name);
        failed++;
    }
}

/**
 * @brief Test parsing of a valid request.
 * @param name Test description.
 * @param message Input message.
 * @param event Expected event.
 * @param customer_id Expected customer ID.
 * @param latitude Expected latitude.
 * @param longitude Expected longitude.
 */
static void test_valid(
    const char *name,
    const char *message,
    parking_event_t event,
    uint32_t customer_id,
    double latitude,
    double longitude)
{
    parking_request_t request = {0};

    parking_status_t status = parking_parse_request(
        message,
        strlen(message),
        &request);

    check(name,
          status == PARKING_STATUS_OK &&
          request.event == event &&
          request.customer_id == customer_id &&
          fabs(request.latitude - latitude) < 0.000001 &&
          fabs(request.longitude - longitude) < 0.000001);
}

/**
 * @brief Test rejection of an invalid request.
 * @param name Test description.
 * @param message Input message.
 * @param length Input length.
 * @param expected Expected error status.
 *
 * Also verifies that the output remains unchanged.
 */
static void test_invalid(
    const char *name,
    const char *message,
    size_t length,
    parking_status_t expected)
{
    parking_request_t request = {
        PARKING_EVENT_START,
        999U,
        12.5,
        45.5
    };

    parking_status_t status = parking_parse_request(
        message,
        length,
        &request);

    check(name,
          status == expected &&
          request.event == PARKING_EVENT_START &&
          request.customer_id == 999U &&
          request.latitude == 12.5 &&
          request.longitude == 45.5);
}

/**
 * @brief Test an invalid null-terminated message.
 * @param name Test description.
 * @param message Input message.
 * @param expected Expected error status.
 */
static void test_invalid_string(
    const char *name,
    const char *message,
    parking_status_t expected)
{
    test_invalid(
        name,
        message,
        strlen(message),
        expected);
}

/**
 * @brief Execute all protocol parser unit tests.
 * @return EXIT_SUCCESS if all tests pass, otherwise EXIT_FAILURE.
 */
int main(void)
{
    printf("Parking Protocol Parser Tests\n");
    printf("=============================\n\n");

    /* Valid requests. */

    test_valid(
        "Valid START",
        "START,1001,31.2520,34.7915\n",
        PARKING_EVENT_START,
        1001U, 31.2520, 34.7915);

    test_valid(
        "Valid END",
        "END,1001,31.2520,34.7915\n",
        PARKING_EVENT_END,
        1001U, 31.2520, 34.7915);

    test_valid(
        "Minimum customer ID",
        "START,1,31,34\n",
        PARKING_EVENT_START,
        1U, 31.0, 34.0);

    test_valid(
        "Maximum customer ID",
        "START,4294967295,31,34\n",
        PARKING_EVENT_START,
        UINT32_MAX, 31.0, 34.0);

    test_valid(
        "Minimum coordinate boundaries",
        "START,1,-90,-180\n",
        PARKING_EVENT_START,
        1U, -90.0, -180.0);

    test_valid(
        "Maximum coordinate boundaries",
        "START,1,90,180\n",
        PARKING_EVENT_START,
        1U, 90.0, 180.0);

    test_valid(
        "Zero coordinates",
        "START,1,0,0\n",
        PARKING_EVENT_START,
        1U, 0.0, 0.0);

    test_valid(
        "Negative coordinates",
        "END,1001,-31.25,-34.79\n",
        PARKING_EVENT_END,
        1001U, -31.25, -34.79);

    /* Invalid event types. */

    test_invalid_string(
        "Unsupported event",
        "STOP,1001,31,34\n",
        PARKING_ERROR_INVALID_EVENT);

    test_invalid_string(
        "Lowercase event",
        "start,1001,31,34\n",
        PARKING_ERROR_INVALID_EVENT);

    test_invalid_string(
        "Empty event",
        ",1001,31,34\n",
        PARKING_ERROR_INVALID_EVENT);

    /* Invalid customer identifiers. */

    test_invalid_string(
        "Zero customer ID",
        "START,0,31,34\n",
        PARKING_ERROR_INVALID_CUSTOMER_ID);

    test_invalid_string(
        "Negative customer ID",
        "START,-1,31,34\n",
        PARKING_ERROR_INVALID_CUSTOMER_ID);

    test_invalid_string(
        "Customer ID overflow",
        "START,4294967296,31,34\n",
        PARKING_ERROR_INVALID_CUSTOMER_ID);

    test_invalid_string(
        "Non-numeric customer ID",
        "START,ABC,31,34\n",
        PARKING_ERROR_INVALID_CUSTOMER_ID);

    test_invalid_string(
        "Empty customer ID",
        "START,,31,34\n",
        PARKING_ERROR_INVALID_CUSTOMER_ID);

    test_invalid_string(
        "Decimal customer ID",
        "START,1.5,31,34\n",
        PARKING_ERROR_INVALID_CUSTOMER_ID);

    /* Invalid coordinates. */

    test_invalid_string(
        "Latitude above maximum",
        "START,1,91,34\n",
        PARKING_ERROR_INVALID_COORDINATES);

    test_invalid_string(
        "Latitude below minimum",
        "START,1,-91,34\n",
        PARKING_ERROR_INVALID_COORDINATES);

    test_invalid_string(
        "Longitude above maximum",
        "START,1,31,181\n",
        PARKING_ERROR_INVALID_COORDINATES);

    test_invalid_string(
        "Longitude below minimum",
        "START,1,31,-181\n",
        PARKING_ERROR_INVALID_COORDINATES);

    test_invalid_string(
        "NaN coordinate",
        "START,1,NaN,34\n",
        PARKING_ERROR_INVALID_COORDINATES);

    test_invalid_string(
        "Infinite coordinate",
        "START,1,31,inf\n",
        PARKING_ERROR_INVALID_COORDINATES);

    test_invalid_string(
        "Empty latitude",
        "START,1,,34\n",
        PARKING_ERROR_INVALID_COORDINATES);

    test_invalid_string(
        "Empty longitude",
        "START,1,31,\n",
        PARKING_ERROR_INVALID_COORDINATES);

    test_invalid_string(
        "Multiple decimal points",
        "START,1,31.2.5,34\n",
        PARKING_ERROR_INVALID_COORDINATES);

    test_invalid_string(
        "Scientific notation",
        "START,1,3e1,34\n",
        PARKING_ERROR_INVALID_COORDINATES);

    test_invalid_string(
        "Whitespace in coordinate",
        "START,1, 31,34\n",
        PARKING_ERROR_INVALID_COORDINATES);

    /* Invalid message formats. */

    test_invalid_string(
        "Missing field",
        "START,1,31\n",
        PARKING_ERROR_INVALID_FORMAT);

    test_invalid_string(
        "Extra field",
        "START,1,31,34,55\n",
        PARKING_ERROR_INVALID_FORMAT);

    test_invalid_string(
        "Missing newline",
        "START,1,31,34",
        PARKING_ERROR_INVALID_FORMAT);

    test_invalid_string(
        "Empty message",
        "",
        PARKING_ERROR_INVALID_FORMAT);

    test_invalid_string(
        "Newline only",
        "\n",
        PARKING_ERROR_INVALID_FORMAT);

    test_invalid_string(
        "Embedded newline",
        "START,1,\n31,34\n",
        PARKING_ERROR_INVALID_FORMAT);

    test_invalid_string(
        "Unexpected carriage return",
        "START,1,31,34\r\n",
        PARKING_ERROR_INVALID_FORMAT);

    /* Buffer and pointer validation. */

    char oversized[PARKING_MAX_MESSAGE_LENGTH + 1U];

    memset(oversized, 'A', sizeof(oversized));
    oversized[sizeof(oversized) - 1U] = '\n';

    test_invalid(
        "Oversized message",
        oversized,
        sizeof(oversized),
        PARKING_ERROR_MESSAGE_TOO_LONG);

    char maximum[PARKING_MAX_MESSAGE_LENGTH];

    memcpy(maximum, "START,", 6U);
    memset(maximum + 6U, '0', sizeof(maximum) - 13U);
    memcpy(maximum + sizeof(maximum) - 7U, "1,0,0.0", 7U);

    /* Replace the last byte with the newline terminator. */
    maximum[sizeof(maximum) - 1U] = '\n';

    parking_request_t boundary_request = {0};

    check(
        "Maximum allowed message length",
        parking_parse_request(
            maximum,
            sizeof(maximum),
            &boundary_request) == PARKING_STATUS_OK &&
        boundary_request.customer_id == 1U);

    const char embedded_null[] = "START,1,31\0,34\n";

    test_invalid(
        "Embedded null byte",
        embedded_null,
        sizeof(embedded_null) - 1U,
        PARKING_ERROR_INVALID_FORMAT);

    const char non_ascii[] = "START,1,31,\xFF\n";

    test_invalid(
        "Non-ASCII byte",
        non_ascii,
        sizeof(non_ascii) - 1U,
        PARKING_ERROR_INVALID_FORMAT);

    test_invalid(
        "Null input pointer",
        NULL,
        0U,
        PARKING_ERROR_INVALID_FORMAT);

    check(
        "Null output pointer",
        parking_parse_request(
            "START,1,31,34\n",
            strlen("START,1,31,34\n"),
            NULL) == PARKING_ERROR_INVALID_FORMAT);

    /* Verify status strings. */

    const struct
    {
        parking_status_t status;
        const char *expected;
    } status_cases[] = {
        {PARKING_STATUS_OK, "OK"},
        {PARKING_ERROR_INVALID_FORMAT, "INVALID_FORMAT"},
        {PARKING_ERROR_INVALID_EVENT, "INVALID_EVENT"},
        {PARKING_ERROR_INVALID_CUSTOMER_ID, "INVALID_CUSTOMER_ID"},
        {PARKING_ERROR_INVALID_COORDINATES, "INVALID_COORDINATES"},
        {PARKING_ERROR_MESSAGE_TOO_LONG, "MESSAGE_TOO_LONG"},
        {PARKING_ERROR_UNKNOWN_CITY, "UNKNOWN_CITY"},
        {PARKING_ERROR_ALREADY_ACTIVE, "PARKING_ALREADY_ACTIVE"},
        {PARKING_ERROR_NO_ACTIVE_SESSION, "NO_ACTIVE_PARKING"},
        {PARKING_ERROR_INTERNAL, "INTERNAL_ERROR"}
    };

    for (size_t i = 0U;
         i < sizeof(status_cases) / sizeof(status_cases[0]);
         i++)
    {
        check(
            status_cases[i].expected,
            strcmp(
                parking_status_to_string(status_cases[i].status),
                status_cases[i].expected) == 0);
    }

    check(
        "Unknown status code",
        strcmp(
            parking_status_to_string((parking_status_t)999),
            "INTERNAL_ERROR") == 0);

    /* Test summary. */

    printf("\n=============================\n");
    printf("Total:  %u\n", passed + failed);
    printf("Passed: %u\n", passed);
    printf("Failed: %u\n", failed);
    printf("=============================\n");

    return failed == 0U ? EXIT_SUCCESS : EXIT_FAILURE;
}