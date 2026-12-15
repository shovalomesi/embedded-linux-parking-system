
/**
 * @file tcp_server.hpp
 * @brief TCP server socket management interface.
 */

#ifndef PARKING_TCP_SERVER_HPP
#define PARKING_TCP_SERVER_HPP

#include "server_config.hpp"
#include "socket_io.hpp"
#include "unique_fd.hpp"

#include <string>

namespace parking {

/**
 * @brief Result of a client acceptance operation.
 */
enum class AcceptStatus {
    Accepted,
    Cancelled,
    Timeout,
    Error
};

/**
 * @brief Owns and manages a TCP listening socket.
 *
 * @note This class is not thread-safe.
 *       Concurrent access requires external synchronization.
 */
class TcpServer {
public:

    TcpServer() noexcept = default;

    ~TcpServer() noexcept = default;

    TcpServer(const TcpServer&) = delete;

    TcpServer& operator=(const TcpServer&) = delete;

    TcpServer(TcpServer&&) = delete;

    TcpServer& operator=(TcpServer&&) = delete;

    /**
     * @brief Creates, binds and starts a TCP listening socket.
     *
     * @param config Server configuration.
     * @param error_message Description of an error on failure.
     * @return true on success, false otherwise.
     */
    bool start(
        const ServerConfig& config,
        std::string& error_message);

    /**
     * @brief Accepts a client using default I/O options.
     *
     * @param error_message Description of an error on failure.
     * @return Connected socket descriptor, or -1 on failure.
     *
     * @note The caller owns the returned socket descriptor.
     */
    int accept_client(
        std::string& error_message);

    /**
     * @brief Accepts a client with cancellation and timeout support.
     *
     * @param client_fd Receives ownership of the accepted socket.
     * @param error_message Description of an error on failure.
     * @param options Cancellation and timeout configuration.
     *
     * @return Status of the acceptance operation.
     *
     * @note client_fd remains unchanged unless a client
     *       is successfully accepted.
     *       On success, any previously owned descriptor
     *       in client_fd is closed.
     *       The cancellation descriptor is not consumed
     *       or closed by this function.
     */
    AcceptStatus accept_client(
        UniqueFd& client_fd,
        std::string& error_message,
        const IoOptions& options);

    /**
     * @brief Stops the server and closes its listening socket.
     *
     * @note Previously accepted client sockets are not closed.
     */
    void stop() noexcept;

    /**
     * @brief Checks whether the server owns a listening socket.
     *
     * @return true if the server is running.
     */
    bool is_running() const noexcept;

private:

    UniqueFd listen_fd_;
};

} // namespace parking

#endif // PARKING_TCP_SERVER_HPP
