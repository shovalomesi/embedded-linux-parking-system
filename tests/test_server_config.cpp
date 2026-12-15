
/**
 * @file test_server_config.cpp
 * @brief Automated tests for the TCP server configuration loader.
 */

#include "server_config.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

#include <unistd.h>

namespace {

int passed = 0;
int failed = 0;

const std::string VALID_CONFIG =
    "bind_address=127.0.0.1\n"
    "port=5000\n"
    "backlog=10\n"
    "cities_file=config/cities.csv\n"
    "prices_file=config/prices.csv\n";

/**
 * @brief Records and displays a test result.
 */
void check(const std::string& name, bool condition)
{
    if (condition) {
        ++passed;
        std::cout << "[PASS] " << name << '\n';
    }
    else {
        ++failed;
        std::cerr << "[FAIL] " << name << '\n';
    }
}

/**
 * @brief Manages a temporary directory for test fixtures.
 */
class TestDirectory {
public:
    TestDirectory()
    {
        char directory_template[] =
            "/tmp/parking_config_tests_XXXXXX";

        const char* directory = mkdtemp(directory_template);

        if (directory == nullptr) {
            throw std::runtime_error(
                "Unable to create temporary test directory");
        }

        path_ = directory;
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
 * @brief Creates a temporary configuration file.
 */
std::string write_fixture(
    const TestDirectory& directory,
    const std::string& content)
{
    const auto path = directory.path() / "server.conf";

    std::ofstream file(path, std::ios::binary);

    if (!file.is_open()) {
        throw std::runtime_error(
            "Unable to create test configuration");
    }

    file << content;
    file.close();

    if (file.fail()) {
        throw std::runtime_error(
            "Unable to write test configuration");
    }

    return path.string();
}

/**
 * @brief Replaces a specific part of a configuration string.
 */
std::string replace_text(
    std::string content,
    const std::string& original,
    const std::string& replacement)
{
    const auto position = content.find(original);

    if (position == std::string::npos) {
        throw std::runtime_error(
            "Test configuration replacement failed");
    }

    content.replace(
        position,
        original.size(),
        replacement);

    return content;
}

/**
 * @brief Compares all fields of two configurations.
 */
bool configs_equal(
    const parking::ServerConfig& first,
    const parking::ServerConfig& second)
{
    return first.bind_address == second.bind_address &&
           first.port == second.port &&
           first.backlog == second.backlog &&
           first.cities_file == second.cities_file &&
           first.prices_file == second.prices_file;
}

/**
 * @brief Verifies successful configuration loading.
 */
void test_valid(
    const TestDirectory& directory,
    const std::string& name,
    const std::string& content,
    const parking::ServerConfig& expected)
{
    parking::ServerConfig config;
    std::string error = "Previous error";

    const auto path = write_fixture(directory, content);

    const bool loaded =
        parking::load_server_config(path, config, error);

    check(
        name,
        loaded &&
        error.empty() &&
        configs_equal(config, expected));
}

/**
 * @brief Verifies rejection of an invalid configuration.
 *
 * Also checks that the previous configuration is preserved
 * and that an error message is provided.
 */
void test_invalid(
    const TestDirectory& directory,
    const std::string& name,
    const std::string& content,
    const parking::ServerConfig& previous)
{
    parking::ServerConfig config = previous;
    std::string error;

    const auto path = write_fixture(directory, content);

    const bool loaded =
        parking::load_server_config(path, config, error);

    check(
        name,
        !loaded &&
        !error.empty() &&
        configs_equal(config, previous));
}

} // anonymous namespace

int main()
{
    try {
        TestDirectory directory;

        const parking::ServerConfig expected {
            "127.0.0.1",
            5000,
            10,
            "config/cities.csv",
            "config/prices.csv"
        };

        parking::ServerConfig config;
        std::string error;

        // 1. Original configuration file: 7 tests.

        const bool loaded = parking::load_server_config(
            "config/server.conf", config, error);

        check("Load original configuration", loaded);
        check("No error after successful load", error.empty());

        check("Original bind address",
              config.bind_address == expected.bind_address);

        check("Original TCP port",
              config.port == expected.port);

        check("Original backlog",
              config.backlog == expected.backlog);

        check("Original cities file",
              config.cities_file == expected.cities_file);

        check("Original prices file",
              config.prices_file == expected.prices_file);

        // 2. IPv4 validation: 7 tests.

        for (const std::string address :
             {"0.0.0.0", "10.0.0.12", "192.168.1.100"}) {

            auto modified = expected;
            modified.bind_address = address;

            test_valid(
                directory,
                "Valid IPv4: " + address,
                replace_text(
                    VALID_CONFIG,
                    "127.0.0.1",
                    address),
                modified);
        }

        for (const std::string address :
             {"256.0.0.1", "localhost", "::1", "127.0.0"}) {

            test_invalid(
                directory,
                "Invalid IPv4: " + address,
                replace_text(
                    VALID_CONFIG,
                    "127.0.0.1",
                    address),
                expected);
        }

        // 3. TCP port validation: 10 tests.

        for (const unsigned int port : {1U, 65535U}) {
            auto modified = expected;
            modified.port =
                static_cast<std::uint16_t>(port);

            test_valid(
                directory,
                "Valid port: " + std::to_string(port),
                replace_text(
                    VALID_CONFIG,
                    "port=5000",
                    "port=" + std::to_string(port)),
                modified);
        }

        for (const std::string port :
             {"0", "65536", "-1", "abc", "5000abc",
              "5.5", "+5000", "999999999999999999999"}) {

            test_invalid(
                directory,
                "Invalid port: " + port,
                replace_text(
                    VALID_CONFIG,
                    "port=5000",
                    "port=" + port),
                expected);
        }

        // 4. Backlog validation: 6 tests.

        for (const int backlog :
             {1, std::numeric_limits<int>::max()}) {

            auto modified = expected;
            modified.backlog = backlog;

            test_valid(
                directory,
                "Valid backlog: " + std::to_string(backlog),
                replace_text(
                    VALID_CONFIG,
                    "backlog=10",
                    "backlog=" + std::to_string(backlog)),
                modified);
        }

        for (const std::string backlog :
             {"0", "-1", "abc", "999999999999999999999"}) {

            test_invalid(
                directory,
                "Invalid backlog: " + backlog,
                replace_text(
                    VALID_CONFIG,
                    "backlog=10",
                    "backlog=" + backlog),
                expected);
        }

        // 5. Configuration structure: 12 tests.

        test_invalid(
            directory, "Empty configuration",
            "", expected);

        test_invalid(
            directory, "Comments-only configuration",
            "# Comment\n\n", expected);

        test_invalid(
            directory, "Missing separator",
            VALID_CONFIG + "invalid_line\n", expected);

        test_invalid(
            directory, "Empty key",
            VALID_CONFIG + "=value\n", expected);

        test_invalid(
            directory, "Empty value",
            replace_text(
                VALID_CONFIG, "port=5000", "port="),
            expected);

        test_invalid(
            directory, "Duplicate key",
            VALID_CONFIG + "port=6000\n", expected);

        test_invalid(
            directory, "Unknown key",
            VALID_CONFIG + "unknown=value\n", expected);

        for (const std::string required_line :
             {"bind_address=127.0.0.1\n",
              "port=5000\n",
              "backlog=10\n",
              "cities_file=config/cities.csv\n",
              "prices_file=config/prices.csv\n"}) {

            const auto key =
                required_line.substr(
                    0, required_line.find('='));

            test_invalid(
                directory,
                "Missing required key: " + key,
                replace_text(
                    VALID_CONFIG, required_line, ""),
                expected);
        }

        // 6. Format compatibility: 5 tests.

        test_valid(
            directory, "Blank lines and comments",
            "\n# Comment\n" + VALID_CONFIG + "\n",
            expected);

        test_valid(
            directory, "Whitespace around keys and values",
            replace_text(
                VALID_CONFIG,
                "port=5000",
                "  port \t= \t5000  "),
            expected);

        std::string crlf_config;

        for (const char character : VALID_CONFIG) {
            if (character == '\n') {
                crlf_config += '\r';
            }

            crlf_config += character;
        }

        test_valid(
            directory, "Windows CRLF line endings",
            crlf_config, expected);

        test_valid(
            directory, "No final newline",
            VALID_CONFIG.substr(0, VALID_CONFIG.size() - 1),
            expected);

        test_valid(
            directory, "Different key order",
            "prices_file=config/prices.csv\n"
            "backlog=10\n"
            "port=5000\n"
            "cities_file=config/cities.csv\n"
            "bind_address=127.0.0.1\n",
            expected);

        // 7. Error handling and reload behavior: 3 tests.

        config = expected;
        error.clear();

        const bool missing_loaded =
            parking::load_server_config(
                (directory.path() / "missing.conf").string(),
                config,
                error);

        check(
            "Missing file preserves previous configuration",
            !missing_loaded &&
            !error.empty() &&
            configs_equal(config, expected));

        test_invalid(
            directory,
            "Embedded null character",
            replace_text(
                VALID_CONFIG,
                "port=5000",
                std::string("port=5000") + '\0' + "123"),
            expected);

        auto updated = expected;
        updated.port = 8080;

        const auto updated_path = write_fixture(
            directory,
            replace_text(
                VALID_CONFIG,
                "port=5000",
                "port=8080"));

        error = "Previous error";

        const bool reloaded =
            parking::load_server_config(
                updated_path, config, error);

        check(
            "Successful reload replaces configuration",
            reloaded &&
            error.empty() &&
            configs_equal(config, updated));

        std::cout << "\n==============================\n";
        std::cout << "Server Configuration Tests\n";
        std::cout << "Passed: " << passed << '\n';
        std::cout << "Failed: " << failed << '\n';
        std::cout << "Total:  " << passed + failed << '\n';
        std::cout << "==============================\n";

        return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    catch (const std::exception& exception) {
        std::cerr << "Test execution error: "
                  << exception.what() << '\n';

        return EXIT_FAILURE;
    }
}
