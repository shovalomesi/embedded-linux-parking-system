/**
 * @file test_parking_fee.cpp
 * @brief Unit tests for the parking fee calculator.
 */

#include "parking_fee.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>

namespace
{

unsigned int passed = 0U;
unsigned int failed = 0U;

constexpr std::uint64_t MAX_DURATION =
    std::numeric_limits<std::uint64_t>::max();

constexpr std::uint32_t MAX_RATE =
    std::numeric_limits<std::uint32_t>::max();

/**
 * @brief Record and display a test result.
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

/**
 * @brief Verify a valid parking fee calculation.
 * @param name Test description.
 * @param duration Parking duration in seconds.
 * @param rate Hourly rate in agorot.
 * @param expected Expected fee in agorot.
 */
void test_fee(
    const std::string& name,
    std::uint64_t duration,
    std::uint32_t rate,
    std::uint64_t expected)
{
    const auto result =
        parking::calculate_parking_fee(duration, rate);

    check(
        name,
        result.has_value() &&
        result.value() == expected);

    if (!result.has_value())
    {
        std::cout << "  Unexpected overflow\n";
    }
    else if (result.value() != expected)
    {
        std::cout << "  Expected: " << expected << '\n';
        std::cout << "  Actual:   " << result.value() << '\n';
    }
}

/**
 * @brief Verify rejection of an overflowing calculation.
 * @param name Test description.
 * @param duration Parking duration in seconds.
 * @param rate Hourly rate in agorot.
 */
void test_overflow(
    const std::string& name,
    std::uint64_t duration,
    std::uint32_t rate)
{
    const auto result =
        parking::calculate_parking_fee(duration, rate);

    check(name, !result.has_value());
}

} // anonymous namespace

/**
 * @brief Execute all parking fee unit tests.
 * @return EXIT_SUCCESS if all tests pass.
 */
int main()
{
    std::cout << "Parking Fee Calculator Tests\n";
    std::cout << "=============================\n\n";

    /* Zero duration and free parking. */

    test_fee(
        "Zero duration",
        0U, 500U, 0U);

    test_fee(
        "Zero hourly rate",
        3600U, 0U, 0U);

    test_fee(
        "Zero duration and zero rate",
        0U, 0U, 0U);

    test_fee(
        "Maximum duration with free parking",
        MAX_DURATION, 0U, 0U);

    test_fee(
        "Zero duration with maximum rate",
        0U, MAX_RATE, 0U);

    /* One-hour parking in all configured cities. */

    test_fee(
        "Beer Sheva hourly fee",
        3600U, 500U, 500U);

    test_fee(
        "Tel Aviv hourly fee",
        3600U, 1200U, 1200U);

    test_fee(
        "Jerusalem hourly fee",
        3600U, 800U, 800U);

    test_fee(
        "Haifa hourly fee",
        3600U, 600U, 600U);

    test_fee(
        "Ashdod hourly fee",
        3600U, 700U, 700U);

    /* Different parking durations. */

    test_fee(
        "One second",
        1U, 500U, 0U);

    test_fee(
        "Thirty seconds",
        30U, 500U, 4U);

    test_fee(
        "One minute",
        60U, 500U, 8U);

    test_fee(
        "Fifteen minutes",
        900U, 500U, 125U);

    test_fee(
        "Thirty minutes",
        1800U, 500U, 250U);

    test_fee(
        "Forty-five minutes",
        2700U, 500U, 375U);

    test_fee(
        "Ninety minutes",
        5400U, 500U, 750U);

    test_fee(
        "Two hours",
        7200U, 1200U, 2400U);

    test_fee(
        "Twenty-four hours",
        86400U, 800U, 19200U);

    test_fee(
        "Seven days",
        604800U, 500U, 84000U);

    /* Rounding behavior. */

    test_fee(
        "Round below half an agora",
        1799U, 1U, 0U);

    test_fee(
        "Round exactly half an agora",
        1800U, 1U, 1U);

    test_fee(
        "Round above half an agora",
        1801U, 1U, 1U);

    test_fee(
        "Round one and a half agorot",
        5400U, 1U, 2U);

    test_fee(
        "Round two and a half agorot",
        9000U, 1U, 3U);

    test_fee(
        "One second before complete hour",
        3599U, 500U, 500U);

    test_fee(
        "One second after complete hour",
        3601U, 500U, 500U);

    /* Large but valid calculations. */

    test_fee(
        "Maximum hourly rate for one hour",
        3600U, MAX_RATE, MAX_RATE);

    test_fee(
        "Maximum hourly rate for two hours",
        7200U, MAX_RATE, 8589934590ULL);

    test_fee(
        "Maximum hourly rate for half an hour",
        1800U, MAX_RATE, 2147483648ULL);

    test_fee(
        "Maximum duration at one agora per second",
        MAX_DURATION, 3600U, MAX_DURATION);

    test_fee(
        "Large duration without intermediate overflow",
        MAX_DURATION, 1800U, 9223372036854775808ULL);

    /* Overflow detection. */

    test_overflow(
        "Overflow with maximum duration and rate",
        MAX_DURATION, MAX_RATE);

    test_overflow(
        "Overflow in complete-hour multiplication",
        MAX_DURATION, 7200U);

    test_overflow(
        "Overflow when adding partial-hour fee",
        6148914691236517205ULL, 10801U);

    /* Exact upper boundary. */

    test_fee(
        "Fee exactly at uint64 maximum",
        MAX_DURATION / 3U,
        10800U,
        MAX_DURATION);

    test_overflow(
        "Fee exceeds uint64 maximum",
        MAX_DURATION / 3U + 1U,
        10800U);

    /* Test summary. */

    std::cout << "\n=============================\n";
    std::cout << "Total:  " << passed + failed << '\n';
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';
    std::cout << "=============================\n";

    return failed == 0U ? EXIT_SUCCESS : EXIT_FAILURE;
}