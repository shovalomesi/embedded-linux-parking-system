
/**
 * @file server_config.hpp
 * @brief TCP server configuration structures and loading interface.
 */

#ifndef PARKING_SERVER_CONFIG_HPP
#define PARKING_SERVER_CONFIG_HPP

#include "logger.hpp"

#include <cstdint>
#include <string>

namespace parking {

/**
 * @brief Runtime configuration of the parking TCP server.
 */
struct ServerConfig {
    std::string bind_address;
    std::uint16_t port = 0;
    int backlog = 0;
    std::string cities_file;
    std::string prices_file;

    std::string log_file = "logs/server.log";
    LogLevel log_level = LogLevel::Info;
    bool log_console = true;
    int client_timeout_ms = 30000;
};

/**
 * @brief Loads and validates the server configuration file.
 *
 * @param file_path Path to the configuration file.
 * @param config Output configuration populated on success.
 * @param error_message Description of the error on failure.
 *
 * @return true if the configuration was loaded successfully,
 *         false otherwise.
 *
 * @note The output configuration remains unchanged on failure.
 */
bool load_server_config(
    const std::string& file_path,
    ServerConfig& config,
    std::string& error_message
);

} // namespace parking

#endif // PARKING_SERVER_CONFIG_HPP
