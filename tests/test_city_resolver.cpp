/**
 * @file test_city_resolver.cpp
 * @brief Unit tests for the geographic city resolver.
 */

#include "city_resolver.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

#include <unistd.h>

namespace
{

unsigned int passed = 0U;
unsigned int failed = 0U;

const std::string CSV_HEADER =
    "city_id,city_name,min_lat,max_lat,min_lon,max_lon\n";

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
 * @brief Verify that coordinates resolve to the expected city.
 * @param resolver Configured city resolver.
 * @param name Test description.
 * @param latitude GPS latitude.
 * @param longitude GPS longitude.
 * @param expected_id Expected city identifier.
 * @param expected_name Expected city name.
 */
void test_city(
    const parking::CityResolver& resolver,
    const std::string& name,
    double latitude,
    double longitude,
    std::uint32_t expected_id,
    const std::string& expected_name)
{
    const auto result =
        resolver.resolve(latitude, longitude);

    check(
        name,
        result.has_value() &&
        result->city_id == expected_id &&
        result->city_name == expected_name);
}

/**
 * @brief Verify that coordinates do not resolve to a city.
 * @param resolver Configured city resolver.
 * @param name Test description.
 * @param latitude GPS latitude.
 * @param longitude GPS longitude.
 */
void test_unknown(
    const parking::CityResolver& resolver,
    const std::string& name,
    double latitude,
    double longitude)
{
    check(
        name,
        !resolver.resolve(latitude, longitude).has_value());
}

/**
 * @brief Manage an isolated temporary test directory.
 */
class TestDirectory
{
public:

    TestDirectory()
    {
        char pattern[] = "/tmp/parking_city_tests_XXXXXX";

        const char* result = mkdtemp(pattern);

        if (result == nullptr)
        {
            throw std::runtime_error(
                "Cannot create temporary test directory");
        }

        path_ = result;
    }

    ~TestDirectory()
    {
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }

    TestDirectory(const TestDirectory&) = delete;

    TestDirectory& operator=(const TestDirectory&) = delete;

    const std::filesystem::path& path() const noexcept
    {
        return path_;
    }

private:

    std::filesystem::path path_;
};

/**
 * @brief Write a temporary CSV test fixture.
 * @param path Destination file path.
 * @param content CSV content.
 */
void write_fixture(
    const std::filesystem::path& path,
    const std::string& content)
{
    std::ofstream file(path);

    if (!file.is_open())
    {
        throw std::runtime_error(
            "Cannot create test fixture");
    }

    file << content;
    file.close();

    if (file.fail())
    {
        throw std::runtime_error(
            "Cannot write test fixture");
    }
}

/**
 * @brief Verify that invalid configuration is rejected.
 *
 * Also checks that the previous valid configuration
 * remains available after the failed load.
 *
 * @param resolver Configured city resolver.
 * @param path Temporary CSV path.
 * @param name Test description.
 * @param content Invalid CSV content.
 */
void test_invalid_config(
    parking::CityResolver& resolver,
    const std::filesystem::path& path,
    const std::string& name,
    const std::string& content)
{
    write_fixture(path, content);

    std::string error_message;

    const bool loaded =
        resolver.load(path.string(), error_message);

    const auto previous_city =
        resolver.resolve(31.2520, 34.7915);

    check(
        name,
        !loaded &&
        !error_message.empty() &&
        resolver.size() == 5U &&
        previous_city.has_value() &&
        previous_city->city_id == 1U &&
        previous_city->city_name == "Beer Sheva");
}

} // anonymous namespace

/**
 * @brief Execute all city resolver unit tests.
 * @return EXIT_SUCCESS if all tests pass.
 */
int main()
{
    std::cout << "City Resolver Tests\n";
    std::cout << "=============================\n\n";

    try
    {
        parking::CityResolver resolver;
        std::string error_message;

        TestDirectory directory;

        const auto fixture =
            directory.path() / "cities.csv";

        /* Initial state and configuration loading. */

        check(
            "Initially empty resolver",
            resolver.size() == 0U);

        test_unknown(
            resolver,
            "Resolve before loading configuration",
            31.2520, 34.7915);

        const bool loaded =
            resolver.load(
                "config/cities.csv",
                error_message);

        check(
            "Load valid configuration",
            loaded && error_message.empty());

        if (!loaded)
        {
            std::cerr << error_message << '\n';
            return EXIT_FAILURE;
        }

        check(
            "Five cities loaded",
            resolver.size() == 5U);

        /* Resolve all configured cities. */

        test_city(
            resolver,
            "Resolve Beer Sheva",
            31.2520, 34.7915,
            1U, "Beer Sheva");

        test_city(
            resolver,
            "Resolve Tel Aviv",
            32.08088, 34.78057,
            2U, "Tel Aviv");

        test_city(
            resolver,
            "Resolve Jerusalem",
            31.76904, 35.21633,
            3U, "Jerusalem");

        test_city(
            resolver,
            "Resolve Haifa",
            32.81303, 34.99928,
            4U, "Haifa");

        test_city(
            resolver,
            "Resolve Ashdod",
            31.79213, 34.64966,
            5U, "Ashdod");

        /* Inclusive geographic boundaries. */

        test_city(
            resolver,
            "Minimum latitude and longitude",
            31.2200, 34.7500,
            1U, "Beer Sheva");

        test_city(
            resolver,
            "Maximum latitude and longitude",
            31.2900, 34.8400,
            1U, "Beer Sheva");

        test_city(
            resolver,
            "Minimum latitude boundary",
            31.2200, 34.7915,
            1U, "Beer Sheva");

        test_city(
            resolver,
            "Maximum longitude boundary",
            31.2520, 34.8400,
            1U, "Beer Sheva");

        /* Locations outside configured zones. */

        test_unknown(
            resolver,
            "Unknown location",
            0.0, 0.0);

        test_unknown(
            resolver,
            "Below minimum latitude",
            31.2199, 34.7915);

        test_unknown(
            resolver,
            "Above maximum latitude",
            31.2901, 34.7915);

        test_unknown(
            resolver,
            "Below minimum longitude",
            31.2520, 34.7499);

        test_unknown(
            resolver,
            "Above maximum longitude",
            31.2520, 34.8401);

        /* Invalid GPS coordinates. */

        test_unknown(
            resolver,
            "Invalid positive latitude",
            91.0, 34.0);

        test_unknown(
            resolver,
            "Invalid negative latitude",
            -91.0, 34.0);

        test_unknown(
            resolver,
            "Invalid positive longitude",
            31.0, 181.0);

        test_unknown(
            resolver,
            "Invalid negative longitude",
            31.0, -181.0);

        test_unknown(
            resolver,
            "NaN latitude",
            std::numeric_limits<double>::quiet_NaN(),
            34.0);

        test_unknown(
            resolver,
            "Infinite longitude",
            31.0,
            std::numeric_limits<double>::infinity());

        /* Missing configuration file. */

        const bool missing_loaded =
            resolver.load(
                (directory.path() / "missing.csv").string(),
                error_message);

        check(
            "Missing configuration file",
            !missing_loaded &&
            !error_message.empty() &&
            resolver.size() == 5U);

        /* Invalid configuration contents. */

        test_invalid_config(
            resolver, fixture,
            "Empty configuration",
            "");

        test_invalid_config(
            resolver, fixture,
            "Invalid CSV header",
            "invalid,header\n");

        test_invalid_config(
            resolver, fixture,
            "Header without cities",
            CSV_HEADER);

        test_invalid_config(
            resolver, fixture,
            "Missing CSV field",
            CSV_HEADER +
            "1,Test City,10,20,30\n");

        test_invalid_config(
            resolver, fixture,
            "Extra CSV field",
            CSV_HEADER +
            "1,Test City,10,20,30,40,50\n");

        test_invalid_config(
            resolver, fixture,
            "Zero city ID",
            CSV_HEADER +
            "0,Test City,10,20,30,40\n");

        test_invalid_config(
            resolver, fixture,
            "Negative city ID",
            CSV_HEADER +
            "-1,Test City,10,20,30,40\n");

        test_invalid_config(
            resolver, fixture,
            "City ID overflow",
            CSV_HEADER +
            "4294967296,Test City,10,20,30,40\n");

        test_invalid_config(
            resolver, fixture,
            "Non-numeric city ID",
            CSV_HEADER +
            "ABC,Test City,10,20,30,40\n");

        test_invalid_config(
            resolver, fixture,
            "Empty city name",
            CSV_HEADER +
            "1,,10,20,30,40\n");

        test_invalid_config(
            resolver, fixture,
            "Whitespace-only city name",
            CSV_HEADER +
            "1,   ,10,20,30,40\n");

        test_invalid_config(
            resolver, fixture,
            "Non-numeric coordinate",
            CSV_HEADER +
            "1,Test City,ABC,20,30,40\n");

        test_invalid_config(
            resolver, fixture,
            "NaN coordinate",
            CSV_HEADER +
            "1,Test City,NaN,20,30,40\n");

        test_invalid_config(
            resolver, fixture,
            "Latitude outside valid range",
            CSV_HEADER +
            "1,Test City,-91,20,30,40\n");

        test_invalid_config(
            resolver, fixture,
            "Longitude outside valid range",
            CSV_HEADER +
            "1,Test City,10,20,30,181\n");

        test_invalid_config(
            resolver, fixture,
            "Reversed latitude boundaries",
            CSV_HEADER +
            "1,Test City,20,10,30,40\n");

        test_invalid_config(
            resolver, fixture,
            "Reversed longitude boundaries",
            CSV_HEADER +
            "1,Test City,10,20,40,30\n");

        test_invalid_config(
            resolver, fixture,
            "Zero-area zone",
            CSV_HEADER +
            "1,Test City,10,10,30,40\n");

        /* Duplicate and overlapping zones. */

        test_invalid_config(
            resolver, fixture,
            "Duplicate city ID",
            CSV_HEADER +
            "1,City A,10,20,30,40\n"
            "1,City B,50,60,70,80\n");

        test_invalid_config(
            resolver, fixture,
            "Duplicate city name",
            CSV_HEADER +
            "1,City A,10,20,30,40\n"
            "2,City A,50,60,70,80\n");

        test_invalid_config(
            resolver, fixture,
            "Overlapping city zones",
            CSV_HEADER +
            "1,City A,10,20,30,40\n"
            "2,City B,15,25,35,45\n");

        test_invalid_config(
            resolver, fixture,
            "Shared geographic boundary",
            CSV_HEADER +
            "1,City A,10,20,30,40\n"
            "2,City B,20,30,30,40\n");

        test_invalid_config(
            resolver, fixture,
            "Fully contained geographic zone",
            CSV_HEADER +
            "1,City A,10,20,30,40\n"
            "2,City B,12,18,32,38\n");

        /* Valid configuration replacement. */

        write_fixture(
            fixture,
            CSV_HEADER +
            "10,New City,10,20,30,40\n");

        const bool reloaded =
            resolver.load(
                fixture.string(),
                error_message);

        check(
            "Reload valid configuration",
            reloaded && error_message.empty());

        check(
            "Previous configuration replaced",
            resolver.size() == 1U);

        test_city(
            resolver,
            "Resolve newly configured city",
            15.0, 35.0,
            10U, "New City");

        test_unknown(
            resolver,
            "Previous city no longer available",
            31.2520, 34.7915);

        /* CSV compatibility tests. */

        write_fixture(
            fixture,
            "city_id,city_name,min_lat,max_lat,"
            "min_lon,max_lon\r\n"
            "10,New City,10,20,30,40\r\n");

        check(
            "Support CRLF line endings",
            resolver.load(
                fixture.string(),
                error_message) &&
            resolver.size() == 1U);

        write_fixture(
            fixture,
            CSV_HEADER +
            "10,New City,10,20,30,40");

        check(
            "Support missing final newline",
            resolver.load(
                fixture.string(),
                error_message) &&
            resolver.size() == 1U);

        write_fixture(
            fixture,
            CSV_HEADER +
            "\n"
            "10,New City,10,20,30,40\n"
            "\n");

        check(
            "Support empty CSV lines",
            resolver.load(
                fixture.string(),
                error_message) &&
            resolver.size() == 1U);
    }
    catch (const std::exception& error)
    {
        std::cerr << "Test error: "
                  << error.what() << '\n';

        return EXIT_FAILURE;
    }

    std::cout << "\n=============================\n";
    std::cout << "Total:  " << passed + failed << '\n';
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';
    std::cout << "=============================\n";

    return failed == 0U ? EXIT_SUCCESS : EXIT_FAILURE;
}
