
/**
 * @file io_wait.hpp
 * @brief Interruptible file descriptor waiting interface.
 */

#ifndef PARKING_IO_WAIT_HPP
#define PARKING_IO_WAIT_HPP

#include <poll.h>

#include <string>

namespace parking {

/**
 * @brief Result of waiting for a file descriptor event.
 */
enum class WaitStatus {
    Ready,
    Cancelled,
    Timeout,
    Error
};

/**
 * @brief Waits for an I/O event or a cancellation request.
 *
 * @param io_fd File descriptor to monitor.
 * @param events Requested poll events (POLLIN or POLLOUT).
 * @param cancel_fd Cancellation descriptor, or -1 to disable.
 * @param timeout_ms Maximum waiting time in milliseconds.
 *                   Use -1 for an unlimited wait.
 * @param error_message Description of an error on failure.
 *
 * @return Result of the waiting operation.
 *
 * @details Cancellation takes priority when both descriptors
 *          report events simultaneously.
 *
 *          Interrupted poll operations are retried without
 *          restarting the original timeout.
 *
 *          POLLHUP and POLLERR on the I/O descriptor are
 *          reported as Ready, allowing the caller to inspect
 *          the result of the actual I/O operation.
 *
 *          POLLNVAL is reported as Error.
 *
 * @note This function does not read from or close either
 *       file descriptor.
 *
 *       The cancellation descriptor must remain readable
 *       while cancellation is requested.
 */
WaitStatus wait_for_io(
    int io_fd,
    short events,
    int cancel_fd,
    int timeout_ms,
    std::string& error_message
);

} // namespace parking

#endif // PARKING_IO_WAIT_HPP
