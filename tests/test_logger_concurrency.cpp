
/**
 * @file test_logger_concurrency.cpp
 * @brief Concurrent logging tests for the shared Logger.
 */

#include "logger.hpp"

#include <array>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using parking::Logger;
using parking::LogLevel;

namespace fs = std::filesystem;

constexpr int THREAD_COUNT = 8;
constexpr int MESSAGES_PER_THREAD = 250;

constexpr int TOTAL_MESSAGES =
    THREAD_COUNT * MESSAGES_PER_THREAD;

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
    } else {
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
             "parking-logger-concurrency-XXXXXX").string();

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
 * @brief Joins all joinable worker threads.
 */
void join_threads(
    std::vector<std::thread>& workers)
{
    for (auto& worker : workers) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}

} // anonymous namespace

int main()
{
    try {
        TestDirectory directory;

        const auto path =
            directory.path() / "concurrent.log";

        Logger logger;

        logger.set_console_enabled(false);

        std::string error;

        const bool opened =
            logger.open(path.string(), error);

        check(
            "Shared logger opens successfully",
            opened);

        if (!opened) {
            throw std::runtime_error(error);
        }

        std::atomic<bool> start{false};

        std::atomic<int> completed_threads{0};
        std::atomic<int> successful_writes{0};
        std::atomic<int> failed_writes{0};
        std::atomic<int> worker_exceptions{0};

        std::vector<std::thread> workers;

        workers.reserve(THREAD_COUNT);

        // Create workers with a shared start gate.

        try {
            for (int thread_id = 0;
                 thread_id < THREAD_COUNT;
                 ++thread_id) {

                workers.emplace_back(
                    [&, thread_id]() {
                        try {
                            while (!start.load()) {
                                std::this_thread::yield();
                            }

                            std::string local_error;

                            for (int message_id = 0;
                                 message_id < MESSAGES_PER_THREAD;
                                 ++message_id) {

                                const std::string message =
                                    "thread=" +
                                    std::to_string(thread_id) +
                                    " message=" +
                                    std::to_string(message_id);

                                if (logger.log(
                                        LogLevel::Info,
                                        message,
                                        local_error)) {

                                    ++successful_writes;
                                } else {
                                    ++failed_writes;
                                }
                            }

                            ++completed_threads;
                        }
                        catch (...) {
                            ++worker_exceptions;
                        }
                    });
            }
        }
        catch (...) {
            start.store(true);

            join_threads(workers);

            throw;
        }

        // Release all workers and wait for completion.

        start.store(true);

        join_threads(workers);

        check(
            "All worker threads completed without exceptions",
            completed_threads.load() == THREAD_COUNT &&
            worker_exceptions.load() == 0);

        check(
            "All 2000 logging operations succeeded",
            successful_writes.load() == TOTAL_MESSAGES &&
            failed_writes.load() == 0);

        check(
            "Logger closes successfully after concurrent writes",
            logger.close(error) &&
            !logger.is_open());

        // Validate the resulting log file.

        std::ifstream input(path, std::ios::binary);

        if (!input) {
            throw std::runtime_error(
                "Failed to read concurrent log file");
        }

        const std::regex pattern(
            R"(\[[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\] \[INFO\] thread=([0-9]+) message=([0-9]+))");

        std::set<std::pair<int, int>> entries;

        std::array<int, THREAD_COUNT> next_expected{};

        int line_count = 0;

        bool valid_format = true;
        bool no_duplicates = true;
        bool correct_order = true;

        std::string line;

        while (std::getline(input, line)) {
            ++line_count;

            std::smatch match;

            if (!std::regex_match(
                    line, match, pattern)) {

                valid_format = false;

                continue;
            }

            const int thread_id =
                std::stoi(match[1].str());

            const int message_id =
                std::stoi(match[2].str());

            if (thread_id < 0 ||
                thread_id >= THREAD_COUNT ||
                message_id < 0 ||
                message_id >= MESSAGES_PER_THREAD) {

                valid_format = false;

                continue;
            }

            const auto result =
                entries.emplace(
                    thread_id,
                    message_id);

            if (!result.second) {
                no_duplicates = false;
            }

            if (message_id != next_expected[thread_id]) {
                correct_order = false;
            }

            ++next_expected[thread_id];
        }

        if (input.bad() || !input.eof()) {
            throw std::runtime_error(
                "Failed while reading concurrent log file");
        }

        check(
            "Log contains exactly 2000 lines",
            line_count == TOTAL_MESSAGES);

        check(
            "All log entries have valid format and IDs",
            valid_format);

        check(
            "No duplicate log entries",
            no_duplicates);

        bool all_entries_present = true;

        for (int thread_id = 0;
             thread_id < THREAD_COUNT;
             ++thread_id) {

            for (int message_id = 0;
                 message_id < MESSAGES_PER_THREAD;
                 ++message_id) {

                if (entries.count(
                        {thread_id, message_id}) != 1) {

                    all_entries_present = false;
                }
            }
        }

        check(
            "No missing log entries",
            all_entries_present &&
            entries.size() == TOTAL_MESSAGES);

        for (const int count : next_expected) {
            if (count != MESSAGES_PER_THREAD) {
                correct_order = false;
            }
        }

        check(
            "Per-thread message order preserved",
            correct_order);

        input.clear();

        input.seekg(-1, std::ios::end);

        char last_character = '\0';

        input.get(last_character);

        check(
            "Log file ends with a newline",
            input.good() &&
            last_character == '\n');
    }
    catch (const std::exception& exception) {
        ++failed;

        std::cerr << "[FATAL] "
                  << exception.what()
                  << '\n';
    }

    std::cout << "\n==============================\n";
    std::cout << "Logger Concurrency Tests\n";
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';
    std::cout << "Total:  " << passed + failed << '\n';
    std::cout << "==============================\n";

    return failed == 0 && passed == 10
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}
