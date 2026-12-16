
/**
 * @file server_config.cpp
 * @brief Implementation of the TCP server configuration loader.
 */

#include "server_config.hpp"

#include <arpa/inet.h>

#include <charconv>
#include <fstream>
#include <limits>
#include <string>
#include <system_error>
#include <unordered_set>
#include <utility>

namespace parking {

namespace {

/**
 * @brief Removes leading and trailing whitespace.
 *
 * @param text Input string.
 * @return Trimmed string.
 */
std::string trim(const std::string& text)
{
    const auto first = text.find_first_not_of(" \t\r\n");

    if (first == std::string::npos) {
        return {};
    }

    const auto last = text.find_last_not_of(" \t\r\n");

    return text.substr(first, last - first + 1);
}

/**
 * @brief Parses a positive integer within a specified range.
 *
 * @param text Input numeric string.
 * @param maximum Maximum permitted value.
 * @param result Parsed integer on success.
 * @return true on success, false on invalid input.
 */
bool parse_positive_integer(
    const std::string& text,
    unsigned int maximum,
    unsigned int& result)
{
    unsigned int value = 0;

    const char* begin = text.data();
    const char* end = begin + text.size();

    const auto parsed = std::from_chars(begin, end, value);

    if (parsed.ec != std::errc{} ||
        parsed.ptr != end ||
        value == 0 ||
        value > maximum) {
        return false;
    }

    result = value;
    return true;
}

/**
 * @brief Validates an IPv4 address.
 *
 * @param address IPv4 address string.
 * @return true if the address is valid.
 */
bool is_valid_ipv4(const std::string& address)
{
    struct in_addr binary_address {};

    return address.find('\0') == std::string::npos &&
           inet_pton(
               AF_INET,
               address.c_str(),
               &binary_address
           ) == 1;
}



/**
 * @brief Parses a supported logging severity level.
 *
 * @param text Input severity string.
 * @param result Parsed severity on success.
 * @return true on success, false on invalid input.
 */
bool parse_log_level(
    const std::string& text,
    LogLevel& result)
{
    if (text == "DEBUG") {
        result = LogLevel::Debug;
    }
    else if (text == "INFO") {
        result = LogLevel::Info;
    }
    else if (text == "WARNING") {
        result = LogLevel::Warning;
    }
    else if (text == "ERROR") {
        result = LogLevel::Error;
    }
    else {
        return false;
    }

    return true;
}

/**
 * @brief Parses a boolean configuration value.
 *
 * @param text Input boolean string.
 * @param result Parsed boolean on success.
 * @return true on success, false on invalid input.
 */
bool parse_boolean(
    const std::string& text,
    bool& result)
{
    if (text == "true") {
        result = true;
    }
    else if (text == "false") {
        result = false;
    }
    else {
        return false;
    }

    return true;
}


} // anonymous namespace

bool load_server_config(
    const std::string& file_path,
    ServerConfig& config,
    std::string& error_message)
{
    error_message.clear();

    std::ifstream file(file_path);

    if (!file.is_open()) {
        error_message =
            "Unable to open server configuration: " + file_path;
        return false;
    }

    ServerConfig candidate;
    std::unordered_set<std::string> seen_keys;

    std::string line;
    std::size_t line_number = 0;

    while (std::getline(file, line)) {
        ++line_number;

        line = trim(line);

        if (line.empty() || line.front() == '#') {
            continue;
        }

        const std::string prefix =
            "Configuration line " +
            std::to_string(line_number) + ": ";

        if (line.find('\0') != std::string::npos) {
            error_message = prefix + "Invalid null character";
            return false;
        }

        const auto separator = line.find('=');

        if (separator == std::string::npos) {
            error_message = prefix + "Missing '=' separator";
            return false;
        }

        const std::string key =
            trim(line.substr(0, separator));

        const std::string value =
            trim(line.substr(separator + 1));

        if (key.empty() || value.empty()) {
            error_message = prefix + "Empty key or value";
            return false;
        }

        if (!seen_keys.insert(key).second) {
            error_message = prefix + "Duplicate key: " + key;
            return false;
        }

        if (key == "bind_address") {
            if (!is_valid_ipv4(value)) {
                error_message = prefix + "Invalid IPv4 address";
                return false;
            }

            candidate.bind_address = value;
        }
        else if (key == "port") {
            unsigned int port = 0;

            if (!parse_positive_integer(
                    value,
                    std::numeric_limits<std::uint16_t>::max(),
                    port)) {
                error_message = prefix + "Invalid TCP port";
                return false;
            }

            candidate.port = static_cast<std::uint16_t>(port);
        }
        else if (key == "backlog") {
            unsigned int backlog = 0;

            if (!parse_positive_integer(
                    value,
                    static_cast<unsigned int>(
                        std::numeric_limits<int>::max()),
                    backlog)) {
                error_message = prefix + "Invalid backlog";
                return false;
            }

            candidate.backlog = static_cast<int>(backlog);
        }
        else if (key == "cities_file") {
            candidate.cities_file = value;
        }

        else if (key == "prices_file") {
            candidate.prices_file = value;
        }
        else if (key == "log_file") {
            candidate.log_file = value;
        }
        else if (key == "log_level") {
            if (!parse_log_level(
                    value, candidate.log_level)) {
                error_message = prefix + "Invalid log level";
                return false;
            }
        }
        else if (key == "log_console") {
            if (!parse_boolean(
                    value, candidate.log_console)) {
                error_message = prefix + "Invalid log_console value";
                return false;
            }
        }
        else if (key == "client_timeout_ms") {
            unsigned int timeout = 0;

            if (!parse_positive_integer(
                    value,
                    static_cast<unsigned int>(
                        std::numeric_limits<int>::max()),
                    timeout)) {
                error_message = prefix + "Invalid client timeout";
                return false;
            }

            candidate.client_timeout_ms =
                static_cast<int>(timeout);
        }
        else {
            error_message = prefix + "Unknown key: " + key;
            return false;
        }

    }

    if (file.bad() || (file.fail() && !file.eof())) {
        error_message =
            "Error while reading configuration: " + file_path;
        return false;
    }

    const char* required_keys[] = {
        "bind_address",
        "port",
        "backlog",
        "cities_file",
        "prices_file",
        "log_file",
        "log_level",
        "log_console",
        "client_timeout_ms"
    };

    for (const char* key : required_keys) {
        if (seen_keys.find(key) == seen_keys.end()) {
            error_message =
                std::string("Missing required configuration key: ") +
                key;
            return false;
        }
    }

    config = std::move(candidate);

    return true;
}

} // namespace parking

