
/**
 * @file socket_io.cpp
 * @brief Interruptible socket transmission and reception.
 */

#include "socket_io.hpp"
#include "io_wait.hpp"

#include <sys/socket.h>
#include <sys/types.h>

#include <cerrno>
#include <chrono>
#include <limits>
#include <string>
#include <system_error>

namespace parking {

namespace {

using Clock = std::chrono::steady_clock;

/**
 * @brief Builds a descriptive system error message.
 *
 * @param operation Failed system operation.
 * @param error_code Saved errno value.
 * @return Formatted error description.
 */
std::string system_error_message(
    const std::string& operation,
    int error_code)
{
    return operation + ": " +
           std::error_code(
               error_code,
               std::generic_category()).message();
}

/**
 * @brief Validates cancellation and timeout configuration.
 *
 * @param socket_fd Communication socket.
 * @param options Requested I/O configuration.
 * @param error_message Description of invalid options.
 * @return true if the configuration is valid.
 */
bool validate_options(
    int socket_fd,
    const IoOptions& options,
    std::string& error_message)
{
    if (options.cancel_fd < -1 ||
        options.cancel_fd == socket_fd) {

        error_message =
            "Invalid cancellation descriptor";

        return false;
    }

    if (options.timeout_ms < -1) {
        error_message = "Invalid I/O timeout";

        return false;
    }

    return true;
}

/**
 * @brief Tracks a single operation timeout budget.
 *
 * @details Uses a monotonic clock so repeated waits
 *          do not restart the original timeout.
 */
class OperationDeadline {
public:

    explicit OperationDeadline(int timeout_ms)
        : timeout_ms_(timeout_ms),
          deadline_(
              Clock::now() +
              std::chrono::milliseconds(
                  timeout_ms >= 0 ? timeout_ms : 0))
    {
    }

    /**
     * @brief Returns the remaining waiting time.
     *
     * @return Milliseconds remaining, or -1 if unlimited.
     */
    int remaining_ms() const noexcept
    {
        if (timeout_ms_ < 0) {
            return -1;
        }

        const auto now = Clock::now();

        if (now >= deadline_) {
            return 0;
        }

        return static_cast<int>(
            std::chrono::ceil<
                std::chrono::milliseconds>(
                    deadline_ - now).count());
    }

    /**
     * @brief Checks whether a positive timeout expired.
     *
     * @note Zero timeout permits immediate I/O attempts.
     */
    bool expired() const noexcept
    {
        return timeout_ms_ > 0 &&
               Clock::now() >= deadline_;
    }

    bool immediate() const noexcept
    {
        return timeout_ms_ == 0;
    }

private:

    int timeout_ms_;

    Clock::time_point deadline_;
};

} // anonymous namespace

ReceiveStatus receive_data(
    int socket_fd,
    char* buffer,
    std::size_t capacity,
    std::size_t& bytes_received,
    std::string& error_message,
    const IoOptions& options)
{
    error_message.clear();

    bytes_received = 0;

    if (socket_fd < 0 ||
        buffer == nullptr ||
        capacity == 0 ||
        capacity > static_cast<std::size_t>(
            std::numeric_limits<ssize_t>::max())) {

        error_message =
            "Invalid receive arguments";

        return ReceiveStatus::Error;
    }

    if (!validate_options(
            socket_fd,
            options,
            error_message)) {

        return ReceiveStatus::Error;
    }

    const OperationDeadline deadline(
        options.timeout_ms);

    while (true) {
        if (deadline.expired()) {
            return ReceiveStatus::Timeout;
        }

        const WaitStatus wait_status =
            wait_for_io(
                socket_fd,
                POLLIN,
                options.cancel_fd,
                deadline.remaining_ms(),
                error_message);

        switch (wait_status) {
            case WaitStatus::Cancelled:
                return ReceiveStatus::Cancelled;

            case WaitStatus::Timeout:
                return ReceiveStatus::Timeout;

            case WaitStatus::Error:
                return ReceiveStatus::Error;

            case WaitStatus::Ready:
                break;
        }

        if (deadline.expired()) {
            return ReceiveStatus::Timeout;
        }

        const ssize_t result = recv(
            socket_fd,
            buffer,
            capacity,
            MSG_DONTWAIT);

        if (result > 0) {
            bytes_received =
                static_cast<std::size_t>(result);

            return ReceiveStatus::DataReceived;
        }

        if (result == 0) {
            return ReceiveStatus::PeerClosed;
        }

        const int saved_errno = errno;

        if (saved_errno == EINTR ||
            saved_errno == EAGAIN ||
            saved_errno == EWOULDBLOCK) {

            if (deadline.immediate()) {
                return ReceiveStatus::Timeout;
            }

            continue;
        }

        error_message =
            system_error_message(
                "recv()",
                saved_errno);

        return ReceiveStatus::Error;
    }
}

SendStatus send_all(
    int socket_fd,
    const char* data,
    std::size_t length,
    std::string& error_message,
    const IoOptions& options)
{
    error_message.clear();

    if (socket_fd < 0 ||
        (data == nullptr && length != 0) ||
        length > static_cast<std::size_t>(
            std::numeric_limits<ssize_t>::max())) {

        error_message =
            "Invalid send arguments";

        return SendStatus::Error;
    }

    if (!validate_options(
            socket_fd,
            options,
            error_message)) {

        return SendStatus::Error;
    }

    if (length == 0) {
        return SendStatus::Success;
    }

    const OperationDeadline deadline(
        options.timeout_ms);

    std::size_t total_sent = 0;

    while (total_sent < length) {
        if (deadline.expired()) {
            return SendStatus::Timeout;
        }

        const WaitStatus wait_status =
            wait_for_io(
                socket_fd,
                POLLOUT,
                options.cancel_fd,
                deadline.remaining_ms(),
                error_message);

        switch (wait_status) {
            case WaitStatus::Cancelled:
                return SendStatus::Cancelled;

            case WaitStatus::Timeout:
                return SendStatus::Timeout;

            case WaitStatus::Error:
                return SendStatus::Error;

            case WaitStatus::Ready:
                break;
        }

        if (deadline.expired()) {
            return SendStatus::Timeout;
        }

        const ssize_t result = send(
            socket_fd,
            data + total_sent,
            length - total_sent,
            MSG_DONTWAIT | MSG_NOSIGNAL);

        if (result > 0) {
            total_sent +=
                static_cast<std::size_t>(result);

            continue;
        }

        if (result == 0) {
            error_message =
                "send() returned zero before completion";

            return SendStatus::Error;
        }

        const int saved_errno = errno;

        if (saved_errno == EINTR ||
            saved_errno == EAGAIN ||
            saved_errno == EWOULDBLOCK) {

            if (deadline.immediate()) {
                return SendStatus::Timeout;
            }

            continue;
        }

        error_message =
            system_error_message(
                "send()",
                saved_errno);

        return SendStatus::Error;
    }

    return SendStatus::Success;
}

bool send_all(
    int socket_fd,
    const char* data,
    std::size_t length,
    std::string& error_message)
{
    return send_all(
               socket_fd,
               data,
               length,
               error_message,
               IoOptions{})
           == SendStatus::Success;
}

} // namespace parking
