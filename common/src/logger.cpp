
/**
 * @file logger.cpp
 * @brief Thread-safe logging implementation.
 */

#include "logger.hpp"

#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace parking {

namespace {

/**
 * @brief Converts a logging severity to its textual name.
 */
const char* level_to_string(LogLevel level) noexcept
{
    switch (level) {
        case LogLevel::Debug:
            return "DEBUG";

        case LogLevel::Info:
            return "INFO";

        case LogLevel::Warning:
            return "WARNING";

        case LogLevel::Error:
            return "ERROR";
    }

    return "UNKNOWN";
}

/**
 * @brief Generates a timestamp using local system time.
 *
 * @param timestamp Output timestamp.
 * @return true on success, false otherwise.
 */
bool generate_timestamp(std::string& timestamp)
{
    const std::time_t now = std::time(nullptr);

    if (now == static_cast<std::time_t>(-1)) {
        return false;
    }

    std::tm local_time{};

    if (::localtime_r(&now, &local_time) == nullptr) {
        return false;
    }

    std::ostringstream stream;

    stream << std::put_time(
        &local_time,
        "%Y-%m-%d %H:%M:%S");

    if (!stream) {
        return false;
    }

    timestamp = stream.str();

    return true;
}

/**
 * @brief Escapes control characters in a log message.
 *
 * @details Prevents embedded line breaks and control
 *          characters from corrupting log entries.
 */
std::string escape_message(std::string_view message)
{
    constexpr char HEX_DIGITS[] = "0123456789ABCDEF";

    std::string escaped;
    escaped.reserve(message.size());

    for (const unsigned char character : message) {
        switch (character) {
            case '\n':
                escaped += "\\n";
                break;

            case '\r':
                escaped += "\\r";
                break;

            case '\t':
                escaped += "\\t";
                break;

            case '\\':
                escaped += "\\\\";
                break;

            default:
                if (character < 0x20 || character == 0x7F) {
                    escaped += "\\x";
                    escaped += HEX_DIGITS[character >> 4];
                    escaped += HEX_DIGITS[character & 0x0F];
                } else {
                    escaped += static_cast<char>(character);
                }

                break;
        }
    }

    return escaped;
}

} // namespace

bool Logger::open(
    const std::string& file_path,
    std::string& error_message)
{
    const std::lock_guard<std::mutex> lock(mutex_);

    error_message.clear();

    if (file_.is_open()) {
        error_message = "Logger is already open";
        return false;
    }

    if (file_path.empty() ||
        file_path.find('\0') != std::string::npos) {

        error_message = "Invalid log file path";
        return false;
    }

    file_.clear();

    file_.open(
        file_path,
        std::ios::out | std::ios::app);

    if (!file_.is_open() || !file_) {
        error_message =
            "Failed to open log file: " + file_path;

        return false;
    }

    return true;
}

bool Logger::close(std::string& error_message)
{
    const std::lock_guard<std::mutex> lock(mutex_);

    error_message.clear();

    if (!file_.is_open()) {
        return true;
    }

    file_.flush();

    const bool flush_failed = !file_;

    file_.close();

    const bool close_failed = file_.fail();

    file_.clear();

    if (flush_failed || close_failed) {
        error_message = "Failed to flush or close log file";
        return false;
    }

    return true;
}

bool Logger::is_open() const
{
    const std::lock_guard<std::mutex> lock(mutex_);

    return file_.is_open();
}

void Logger::set_min_level(LogLevel level)
{
    const std::lock_guard<std::mutex> lock(mutex_);

    min_level_ = level;
}

void Logger::set_console_enabled(bool enabled)
{
    const std::lock_guard<std::mutex> lock(mutex_);

    console_enabled_ = enabled;
}

bool Logger::log(
    LogLevel level,
    std::string_view message,
    std::string& error_message)
{
    const std::lock_guard<std::mutex> lock(mutex_);

    error_message.clear();

    if (level < min_level_) {
        return true;
    }

    if (!file_.is_open()) {
        error_message = "Logger is not open";
        return false;
    }

    if (!file_) {
        error_message = "Log file is in a failed state";
        return false;
    }

    std::string timestamp;

    if (!generate_timestamp(timestamp)) {
        error_message = "Failed to generate log timestamp";
        return false;
    }

    std::string entry;

    entry += '[';
    entry += timestamp;
    entry += "] [";
    entry += level_to_string(level);
    entry += "] ";
    entry += escape_message(message);
    entry += '\n';

    file_ << entry;
    file_.flush();

    if (!file_) {
        error_message = "Failed to write log entry to file";
        return false;
    }

    if (console_enabled_) {
        std::clog << entry;
        std::clog.flush();

        if (!std::clog) {
            error_message =
                "Log entry written to file, "
                "but console output failed";

            return false;
        }
    }

    return true;
}

} // namespace parking
