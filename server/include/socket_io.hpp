
/**
 * @file socket_io.hpp
 * @brief TCP socket transmission and reception interface.
 */

#ifndef PARKING_SOCKET_IO_HPP
#define PARKING_SOCKET_IO_HPP

#include <cstddef>
#include <string>

namespace parking {

/**
 * @brief Configuration for interruptible socket operations.
 */
struct IoOptions {

    /** Cancellation descriptor, or -1 to disable. */
    int cancel_fd = -1;

    /** Operation timeout in milliseconds, or -1 for unlimited. */
    int timeout_ms = -1;
};

/**
 * @brief Result of a socket receive operation.
 */
enum class ReceiveStatus {
    DataReceived,
    PeerClosed,
    Error,
    Cancelled,
    Timeout
};

/**
 * @brief Result of a socket send operation.
 */
enum class SendStatus {
    Success,
    Error,
    Cancelled,
    Timeout
};

/**
 * @brief Receives available data from a connected socket.
 *
 * @param socket_fd Connected socket descriptor.
 * @param buffer Destination buffer.
 * @param capacity Maximum number of bytes to receive.
 * @param bytes_received Number of bytes received on success.
 * @param error_message Description of an error on failure.
 * @param options Cancellation and timeout configuration.
 *
 * @return Status of the receive operation.
 *
 * @note Received data is not automatically null-terminated.
 *       bytes_received is zero unless data was received.
 *       This function does not close the socket.
 */
ReceiveStatus receive_data(
    int socket_fd,
    char* buffer,
    std::size_t capacity,
    std::size_t& bytes_received,
    std::string& error_message,
    const IoOptions& options = IoOptions{}
);

/**
 * @brief Sends all requested bytes with cancellation support.
 *
 * @param socket_fd Connected socket descriptor.
 * @param data Source data buffer.
 * @param length Number of bytes to send.
 * @param error_message Description of an error on failure.
 * @param options Cancellation and timeout configuration.
 *
 * @return Status of the send operation.
 *
 * @note Handles partial writes.
 *       The timeout applies to the entire send operation.
 *       An unsuccessful operation may have sent some bytes.
 *       This function does not close the socket.
 */
SendStatus send_all(
    int socket_fd,
    const char* data,
    std::size_t length,
    std::string& error_message,
    const IoOptions& options
);

/**
 * @brief Sends all requested bytes using default I/O options.
 *
 * @param socket_fd Connected socket descriptor.
 * @param data Source data buffer.
 * @param length Number of bytes to send.
 * @param error_message Description of an error on failure.
 *
 * @return true if all bytes were sent, false otherwise.
 *
 * @note Provides compatibility with existing callers.
 *       This function does not close the socket.
 */
bool send_all(
    int socket_fd,
    const char* data,
    std::size_t length,
    std::string& error_message
);

} // namespace parking

#endif // PARKING_SOCKET_IO_HPP
