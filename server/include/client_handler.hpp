
/**
 * @file client_handler.hpp
 * @brief Connected client request handling interface.
 */

#ifndef PARKING_CLIENT_HANDLER_HPP
#define PARKING_CLIENT_HANDLER_HPP

#include "socket_io.hpp"

#include <string>

namespace parking {

/**
 * @brief Result of a client handling operation.
 */
enum class ClientStatus {
    PeerClosed,
    ReceiveError,
    SendError,
    Cancelled,
    Timeout
};

/**
 * @brief Handles requests from a connected client.
 *
 * @details Receives and frames incoming messages,
 *          validates parking protocol requests,
 *          and sends the corresponding responses.
 *
 *          Processing continues until the client
 *          disconnects, cancellation is requested,
 *          an I/O timeout expires, or an error occurs.
 *
 * @param client_fd Connected client socket descriptor.
 * @param error_message Description of an error on failure.
 * @param options Cancellation and timeout configuration.
 *
 * @return Final status of the client handling operation.
 *
 * @note Each client has independent message framing state.
 *       The timeout applies to each individual I/O operation,
 *       not to the entire client connection.
 *       Incomplete messages are discarded when handling ends.
 *       The caller retains ownership of the socket.
 *       This function does not close the socket.
 *       ACK responses are temporary protocol validation
 *       responses, not completed parking transactions.
 */
ClientStatus handle_client(
    int client_fd,
    std::string& error_message,
    const IoOptions& options = IoOptions{}
);

} // namespace parking

#endif // PARKING_CLIENT_HANDLER_HPP
