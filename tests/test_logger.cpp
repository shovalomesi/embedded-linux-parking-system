
/**
 * @file test_logger.cpp
 * @brief Functional tests for the shared Logger component.
 */

#include "logger.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <regex>
#include <stdexcept>
#include <string>
#include <type_traits>

namespace {

using parking::Logger;
using parking::LogLevel;

namespace fs = std::filesystem;

int passed = 0;
int failed = 0;

/**
 * @brief Records an individual test result.
 */
void check(
    const std::string& name,
    bool condition)
{
    if (condition) {
        ++passed;

        std::cout << "[PASS] "
                  << name << '\n';
    }
    else {
        ++failed;

        std::cerr << "[FAIL] "
                  << name << '\n';
    }
}

/**
 * @brief Owns an isolated temporary test directory.
 */
class TestDirectory {
public:

    TestDirectory()
    {
        std::string pattern =
            (fs::temp_directory_path() /
             "parking-logger-XXXXXX").string();

        char* result = ::mkdtemp(pattern.data());

        if (result == nullptr) {
            throw std::runtime_error(
                "Failed to create test directory");
        }

        path_ = result;
    }

    ~TestDirectory() noexcept
    {
        std::error_code error;

        fs::remove_all(path_, error);
    }

    TestDirectory(const TestDirectory&) = delete;

    TestDirectory& operator=(
        const TestDirectory&) = delete;

    const fs::path& path() const noexcept
    {
        return path_;
    }

private:

    fs::path path_;
};

/**
 * @brief Reads the complete contents of a log file.
 */
std::string read_file(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary);

    if (!input) {
        throw std::runtime_error(
            "Failed to read test log file");
    }

    return std::string(
        std::istreambuf_iterator<char>(input),
        std::istreambuf_iterator<char>());
}

/**
 * @brief Checks whether a string contains a substring.
 */
bool contains(
    const std::string& text,
    const std::string& value)
{
    return text.find(value) != std::string::npos;
}

/**
 * @brief Opens a test logger or reports a setup failure.
 */
void open_logger(
    Logger& logger,
    const fs::path& path)
{
    std::string error;

    logger.set_console_enabled(false);

    if (!logger.open(path.string(), error)) {
        throw std::runtime_error(
            "Logger setup failed: " + error);
    }
}

} // anonymous namespace

int main()
{
    try {
        TestDirectory directory;

        std::string error;

        // 1. Initial state and type properties: 5 tests.

        {
            Logger logger;

            check(
                "Logger initially closed",
                !logger.is_open());

            check(
                "Logger is not copy constructible",
                !std::is_copy_constructible_v<Logger>);

            check(
                "Logger is not copy assignable",
                !std::is_copy_assignable_v<Logger>);

            check(
                "Logger is not move constructible",
                !std::is_move_constructible_v<Logger>);

            check(
                "Logger is not move assignable",
                !std::is_move_assignable_v<Logger>);
        }

        // 2. Invalid paths: 4 tests.

        {
            Logger logger;

            check(
                "Empty path rejected",
                !logger.open("", error));

            check(
                "Invalid path reports error",
                !error.empty());

            const std::string invalid_path(
                "invalid\0path", 12);

            check(
                "Embedded NUL path rejected",
                !logger.open(invalid_path, error));

            check(
                "Missing parent directory rejected",
                !logger.open(
                    (directory.path() /
                     "missing" /
                     "test.log").string(),
                    error));
        }

        // 3. Open and close operations: 6 tests.

        {
            Logger logger;

            const auto path =
                directory.path() / "lifecycle.log";

            error = "Previous error";

            check(
                "Logger opens valid file",
                logger.open(path.string(), error));

            check(
                "Successful open clears error",
                error.empty());

            check(
                "Logger reports open state",
                logger.is_open());

            check(
                "Duplicate open rejected",
                !logger.open(path.string(), error));

            check(
                "Logger closes successfully",
                logger.close(error) &&
                !logger.is_open());

            check(
                "Repeated close is safe",
                logger.close(error) &&
                error.empty());
        }

        // 4. Logging and severity filtering: 7 tests.

        {
            Logger logger;

            const auto path =
                directory.path() / "severity.log";

            open_logger(logger, path);

            check(
                "Default DEBUG message filtered",
                logger.log(
                    LogLevel::Debug,
                    "hidden-debug",
                    error));

            check(
                "INFO message accepted",
                logger.log(
                    LogLevel::Info,
                    "info-message",
                    error));

            check(
                "WARNING message accepted",
                logger.log(
                    LogLevel::Warning,
                    "warning-message",
                    error));

            check(
                "ERROR message accepted",
                logger.log(
                    LogLevel::Error,
                    "error-message",
                    error));

            const std::string content =
                read_file(path);

            check(
                "Filtered DEBUG message absent",
                !contains(content, "hidden-debug"));

            check(
                "All accepted severity labels present",
                contains(content, "[INFO] info-message") &&
                contains(content, "[WARNING] warning-message") &&
                contains(content, "[ERROR] error-message"));

            logger.set_min_level(LogLevel::Debug);

            check(
                "DEBUG enabled by changing minimum level",
                logger.log(
                    LogLevel::Debug,
                    "visible-debug",
                    error) &&
                contains(
                    read_file(path),
                    "[DEBUG] visible-debug"));
        }

        // 5. Timestamp and entry format: 3 tests.

        {
            Logger logger;

            const auto path =
                directory.path() / "format.log";

            open_logger(logger, path);

            check(
                "Formatted entry written successfully",
                logger.log(
                    LogLevel::Info,
                    "format-test",
                    error));

            const std::string content =
                read_file(path);

            const std::regex pattern(
                R"(\[[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\] \[INFO\] format-test\n)");

            check(
                "Timestamp and entry format valid",
                std::regex_match(content, pattern));

            check(
                "Entry flushed and newline terminated",
                !content.empty() &&
                content.back() == '\n');
        }

        // 6. Control character escaping: 4 tests.

        {
            Logger logger;

            const auto path =
                directory.path() / "escaping.log";

            open_logger(logger, path);

            std::string message =
                "first\nsecond\rthird\tfourth\\";

            message.push_back('\0');
            message.push_back('\x1B');
            message.push_back('\x7F');

            check(
                "Control character message accepted",
                logger.log(
                    LogLevel::Warning,
                    message,
                    error));

            const std::string content =
                read_file(path);

            check(
                "Line breaks and tabs escaped",
                contains(
                    content,
                    "first\\nsecond\\rthird\\tfourth"));

            check(
                "Backslash and control bytes escaped",
                contains(
                    content,
                    "\\\\\\x00\\x1B\\x7F"));

            check(
                "Message occupies exactly one log line",
                content.find('\n') ==
                    content.size() - 1 &&
                content.find('\r') ==
                    std::string::npos &&
                content.find('\0') ==
                    std::string::npos);
        }

        // 7. Append mode and reopening: 4 tests.

        {
            Logger logger;

            const auto path =
                directory.path() / "append.log";

            open_logger(logger, path);

            check(
                "First entry written",
                logger.log(
                    LogLevel::Info,
                    "first-entry",
                    error));

            check(
                "Logger closes before reopening",
                logger.close(error));

            check(
                "Logger reopens existing file",
                logger.open(path.string(), error));

            check(
                "Append mode preserves previous entry",
                logger.log(
                    LogLevel::Info,
                    "second-entry",
                    error) &&
                contains(
                    read_file(path),
                    "first-entry") &&
                contains(
                    read_file(path),
                    "second-entry"));
        }

        // 8. Write failures: 4 tests.

        {
            Logger logger;

            logger.set_console_enabled(false);

            check(
                "Logging without open file rejected",
                !logger.log(
                    LogLevel::Info,
                    "closed-logger",
                    error) &&
                !error.empty());

            check(
                "Linux full device opens",
                logger.open("/dev/full", error));

            check(
                "Write failure detected",
                !logger.log(
                    LogLevel::Error,
                    "write-failure",
                    error) &&
                !error.empty());

            const bool close_result =
                logger.close(error);

            check(
                "Failed stream closed with error reported",
                !close_result &&
                !logger.is_open() &&
                !error.empty());
        }
    }
    catch (const std::exception& exception) {
        ++failed;

        std::cerr << "[FATAL] "
                  << exception.what()
                  << '\n';
    }

    std::cout << "\n==============================\n";
    std::cout << "Logger Functional Tests\n";
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';
    std::cout << "Total:  " << passed + failed << '\n';
    std::cout << "==============================\n";

    return failed == 0 && passed == 37
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}
