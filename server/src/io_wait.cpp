
/**
 * @file io_wait.cpp
 * @brief Interruptible I/O waiting implementation.
 */

#include "io_wait.hpp"

#include <array>
#include <cerrno>
#include <chrono>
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

} // anonymous namespace

WaitStatus wait_for_io(
    int io_fd,
    short events,
    int cancel_fd,
    int timeout_ms,
    std::string& error_message)
{
    error_message.clear();

    // Validate input parameters.

    if (io_fd < 0) {
        error_message = "Invalid I/O descriptor";

        return WaitStatus::Error;
    }

    if (events != POLLIN && events != POLLOUT) {
        error_message = "Invalid poll events";

        return WaitStatus::Error;
    }

    if (cancel_fd < -1 || cancel_fd == io_fd) {
        error_message = "Invalid cancellation descriptor";

        return WaitStatus::Error;
    }

    if (timeout_ms < -1) {
        error_message = "Invalid poll timeout";

        return WaitStatus::Error;
    }

    // poll() ignores entries with negative descriptors.

    std::array<struct pollfd, 2> descriptors {};

    descriptors[0].fd = io_fd;

    descriptors[0].events = events;

    descriptors[1].fd = cancel_fd;

    descriptors[1].events = POLLIN;

    const bool finite_timeout = timeout_ms >= 0;

    const auto deadline =
        Clock::now() +
        std::chrono::milliseconds(
            finite_timeout ? timeout_ms : 0);

    int remaining_timeout = timeout_ms;

    while (true) {
        descriptors[0].revents = 0;

        descriptors[1].revents = 0;

        const int result = poll(
            descriptors.data(),
            descriptors.size(),
            remaining_timeout);

        if (result == -1) {
            const int saved_errno = errno;

            if (saved_errno != EINTR) {
                error_message =
                    system_error_message(
                        "poll()",
                        saved_errno);

                return WaitStatus::Error;
            }

            // Preserve the original timeout after EINTR.

            if (finite_timeout) {
                const auto now = Clock::now();

                if (now >= deadline) {
                    return WaitStatus::Timeout;
                }

                remaining_timeout =
                    static_cast<int>(
                        std::chrono::ceil<
                            std::chrono::milliseconds>(
                                deadline - now).count());
            }

            continue;
        }

        if (result == 0) {
            return WaitStatus::Timeout;
        }

        // Reject an invalid cancellation descriptor.

        if ((descriptors[1].revents & POLLNVAL) != 0) {
            error_message =
                "Cancellation descriptor is invalid";

            return WaitStatus::Error;
        }

        // Cancellation takes priority over I/O readiness.

        if ((descriptors[1].revents & POLLIN) != 0) {
            return WaitStatus::Cancelled;
        }

        if ((descriptors[1].revents &
                (POLLERR | POLLHUP)) != 0) {

            error_message =
                "Cancellation descriptor failure";

            return WaitStatus::Error;
        }

        // Reject an invalid I/O descriptor.

        if ((descriptors[0].revents & POLLNVAL) != 0) {
            error_message =
                "I/O descriptor is invalid";

            return WaitStatus::Error;
        }

        // Allow the caller to inspect socket errors
        // and peer closure through the actual I/O operation.

        if ((descriptors[0].revents &
                (events | POLLERR | POLLHUP)) != 0) {

            return WaitStatus::Ready;
        }

        error_message = "Unexpected poll events";

        return WaitStatus::Error;
    }
}

} // namespace parking
