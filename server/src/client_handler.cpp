
/**
 * @file client_handler.cpp
 * @brief Interruptible client request processing.
 */

#include "client_handler.hpp"
#include "message_framer.hpp"
#include "socket_io.hpp"
#include "protocol_parser.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace parking {

namespace {

constexpr std::size_t RECEIVE_BUFFER_SIZE = 4096;

/**
 * @brief Builds a protocol error response.
 *
 * @param status Protocol error status.
 * @return Formatted error response.
 */
std::string build_error_response(
    parking_status_t status)
{
    return std::string("ERROR,") +
           parking_status_to_string(status) +
           "\n";
}

/**
 * @brief Builds a temporary acknowledgment response.
 *
 * @param request Validated parking request.
 * @return Formatted acknowledgment response.
 */
std::string build_ack_response(
    const parking_request_t& request)
{
    const char* event_name = nullptr;

    switch (request.event) {
        case PARKING_EVENT_START:
            event_name = "START";
            break;

        case PARKING_EVENT_END:
            event_name = "END";
            break;

        default:
            return build_error_response(
                PARKING_ERROR_INTERNAL);
    }

    return std::string("ACK,") +
           event_name + "," +
           std::to_string(request.customer_id) +
           "\n";
}

/**
 * @brief Parses a complete protocol message.
 *
 * @param message Complete framed request.
 * @return Acknowledgment or protocol error response.
 */
std::string process_message(
    std::string_view message)
{
    parking_request_t request {};

    const parking_status_t status =
        parking_parse_request(
            message.data(),
            message.size(),
            &request);

    if (status != PARKING_STATUS_OK) {
        return build_error_response(status);
    }

    return build_ack_response(request);
}

} // anonymous namespace

ClientStatus handle_client(
    int client_fd,
    std::string& error_message,
    const IoOptions& options)
{
    error_message.clear();

    MessageFramer framer;

    std::array<char, RECEIVE_BUFFER_SIZE> buffer {};

    while (true) {
        std::size_t bytes_received = 0;

        const ReceiveStatus receive_status =
            receive_data(
                client_fd,
                buffer.data(),
                buffer.size(),
                bytes_received,
                error_message,
                options);

        switch (receive_status) {
            case ReceiveStatus::PeerClosed:
                return ClientStatus::PeerClosed;

            case ReceiveStatus::Error:
                return ClientStatus::ReceiveError;

            case ReceiveStatus::Cancelled:
                return ClientStatus::Cancelled;

            case ReceiveStatus::Timeout:
                return ClientStatus::Timeout;

            case ReceiveStatus::DataReceived:
                break;
        }

        for (std::size_t i = 0;
             i < bytes_received;
             ++i) {

            const FrameStatus frame_status =
                framer.push_byte(buffer[i]);

            if (frame_status ==
                FrameStatus::Incomplete) {

                continue;
            }

            std::string response;

            if (frame_status ==
                FrameStatus::MessageTooLong) {

                response = build_error_response(
                    PARKING_ERROR_MESSAGE_TOO_LONG);
            }
            else {
                response = process_message(
                    framer.message());
            }

            const SendStatus send_status =
                send_all(
                    client_fd,
                    response.data(),
                    response.size(),
                    error_message,
                    options);

            switch (send_status) {
                case SendStatus::Success:
                    break;

                case SendStatus::Error:
                    return ClientStatus::SendError;

                case SendStatus::Cancelled:
                    return ClientStatus::Cancelled;

                case SendStatus::Timeout:
                    return ClientStatus::Timeout;
            }
        }
    }
}

} // namespace parking
