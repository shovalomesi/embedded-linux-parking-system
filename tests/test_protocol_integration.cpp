/**
 * @file test_protocol_integration.cpp
 * @brief Verify C/C++ interoperability and integration
 *        between the parser, city resolver and fee calculator.
 */

#include "protocol_parser.h"
#include "city_resolver.hpp"
#include "parking_fee.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace
{

unsigned int passed = 0U;
unsigned int failed = 0U;

/**
 * @brief Record a test result.
 * @param name Test description.
 * @param condition True when the test passes.
 */
void check(const std::string& name, bool condition)
{
    if (condition)
    {
        std::cout << "[PASS] " << name << '\n';
        ++passed;
    }
    else
    {
        std::cout << "[FAIL] " << name << '\n';
        ++failed;
    }
}

} // anonymous namespace

/**
 * @brief Execute C/C++ integration tests.
 * @return EXIT_SUCCESS if all tests pass.
 */
int main()
{
    std::cout << "Protocol Integration Tests\n";
    std::cout << "=============================\n\n";

    /* Load geographic configuration. */
    parking::CityResolver resolver;
    std::string error_message;

    const bool loaded =
        resolver.load("config/cities.csv", error_message);

    check("Load city configuration", loaded);

    if (!loaded)
    {
        std::cerr << error_message << '\n';
        return EXIT_FAILURE;
    }

    /* Call the C parser from C++. */
    const std::string start_message =
        "START,1001,31.2520,34.7915\n";

    parking_request_t start_request{};

    const parking_status_t start_status =
        parking_parse_request(
            start_message.data(),
            start_message.size(),
            &start_request);

    check("Call C parser from C++",
          start_status == PARKING_STATUS_OK);

    check("Parse START event",
          start_request.event == PARKING_EVENT_START);

    check("Parse customer ID",
          start_request.customer_id == 1001U);

    /* Resolve city using parsed coordinates. */
    const auto city = resolver.resolve(
        start_request.latitude,
        start_request.longitude);

    check("Resolve city from parsed coordinates",
          city.has_value());

    check("Correct city ID",
          city.has_value() && city->city_id == 1U);

    check("Correct city name",
          city.has_value() &&
          city->city_name == "Beer Sheva");

    /* Parse END message. */
    const std::string end_message =
        "END,1001,31.2520,34.7915\n";

    parking_request_t end_request{};

    const parking_status_t end_status =
        parking_parse_request(
            end_message.data(),
            end_message.size(),
            &end_request);

    check("Parse END message",
          end_status == PARKING_STATUS_OK);

    check("Correct END event",
          end_request.event == PARKING_EVENT_END);

    check("Matching customer IDs",
          start_request.customer_id ==
          end_request.customer_id);

    /* Simulate a 90-minute parking session. */
    constexpr std::uint64_t duration_seconds = 5400U;
    constexpr std::uint32_t hourly_rate_agorot = 500U;

    const auto fee = parking::calculate_parking_fee(
        duration_seconds,
        hourly_rate_agorot);

    check("Calculate parking fee",
          fee.has_value());

    check("Correct fee for 90 minutes",
          fee.has_value() && fee.value() == 750U);

    /* Verify error handling across the C/C++ boundary. */
    const std::string invalid_message =
        "START,0,31.2520,34.7915\n";

    parking_request_t invalid_request{};

    const parking_status_t invalid_status =
        parking_parse_request(
            invalid_message.data(),
            invalid_message.size(),
            &invalid_request);

    check("Reject invalid customer ID",
          invalid_status ==
          PARKING_ERROR_INVALID_CUSTOMER_ID);

    check("Convert C status to error string",
          std::string(
              parking_status_to_string(invalid_status)) ==
          "INVALID_CUSTOMER_ID");

    /* Verify handling of an unknown city. */
    const std::string unknown_message =
        "START,1002,0.0,0.0\n";

    parking_request_t unknown_request{};

    const parking_status_t unknown_status =
        parking_parse_request(
            unknown_message.data(),
            unknown_message.size(),
            &unknown_request);

    check("Parse valid coordinates outside city zones",
          unknown_status == PARKING_STATUS_OK);

    const auto unknown_city = resolver.resolve(
        unknown_request.latitude,
        unknown_request.longitude);

    check("Reject unknown city",
          !unknown_city.has_value());

    /* Test summary. */
    std::cout << "\n=============================\n";
    std::cout << "Total:  " << passed + failed << '\n';
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';
    std::cout << "=============================\n";

    return failed == 0U ? EXIT_SUCCESS : EXIT_FAILURE;
}