
/**
 * @file logger.hpp
 * @brief Thread-safe logging interface for the parking system.
 */

#ifndef PARKING_LOGGER_HPP
#define PARKING_LOGGER_HPP

#include <fstream>
#include <mutex>
#include <string>
#include <string_view>

namespace parking {

/**
 * @brief Supported logging severity levels.
 */
enum class LogLevel {
    Debug,
    Info,
    Warning,
    Error
};

/**
 * @brief Thread-safe logger with file and console output.
 *
 * @details Log entries contain a timestamp, severity level
 *          and message. Existing log files are preserved
 *          by opening them in append mode.
 *
 * @note Thread safety applies to concurrent operations
 *       on the same Logger instance.
 *       The object must outlive all threads using it.
 */
class Logger {
public:

    Logger() = default;

    ~Logger() noexcept = default;

    Logger(const Logger&) = delete;

    Logger& operator=(const Logger&) = delete;

    Logger(Logger&&) = delete;

    Logger& operator=(Logger&&) = delete;

    /**
     * @brief Opens a log file in append mode.
     *
     * @param file_path Path to the log file.
     * @param error_message Description of an error on failure.
     * @return true on success, false otherwise.
     *
     * @note Opening an already open logger is rejected.
     *       Parent directories must already exist.
     */
    bool open(
        const std::string& file_path,
        std::string& error_message);

    /**
     * @brief Closes the current log file.
     *
     * @param error_message Description of an error on failure.
     * @return true on success, false otherwise.
     *
     * @note Closing an inactive logger is safe.
     */
    bool close(
        std::string& error_message);

    /**
     * @brief Checks whether the log file is open.
     *
     * @return true if a log file is open.
     */
    bool is_open() const;

    /**
     * @brief Sets the minimum severity level.
     *
     * @param level Minimum level required for logging.
     */
    void set_min_level(LogLevel level);

    /**
     * @brief Enables or disables console output.
     *
     * @param enabled true to enable console output.
     */
    void set_console_enabled(bool enabled);

    /**
     * @brief Writes a timestamped log entry.
     *
     * @param level Severity level of the message.
     * @param message Message to be logged.
     * @param error_message Description of an error on failure.
     *
     * @return true if the message was successfully logged
     *         or filtered out, false on output failure.
     *
     * @note Messages below the minimum severity are ignored.
     *       An unfiltered message requires an open log file.
     *       Each written entry is flushed.
     *       Embedded line breaks are escaped.
     *       This function is not async-signal-safe.
     */
    bool log(
        LogLevel level,
        std::string_view message,
        std::string& error_message);

private:

    mutable std::mutex mutex_;

    std::ofstream file_;

    LogLevel min_level_ = LogLevel::Info;

    bool console_enabled_ = true;
};

} // namespace parking

#endif // PARKING_LOGGER_HPP
