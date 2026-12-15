
/**
 * @file tcp_server.cpp
 * @brief TCP server implementation with cancellation support.
 */

#include "tcp_server.hpp"
#include "io_wait.hpp"

#include <arpa/inet.h>
#include <sys/socket.h>

#include <cerrno>
#include <chrono>
#include <string>
#include <system_error>
#include <utility>

namespace parking {

namespace {

using Clock = std::chrono::steady_clock;

/**
 * @brief Builds a descriptive system error message.
 */
std::string system_error_message(
    const std::string& operation,
    int error_number)
{
    return operation + ": " +
           std::error_code(
               error_number,
               std::generic_category()).message();
}

} // anonymous namespace

bool TcpServer::start(
    const ServerConfig& config,
    std::string& error_message)
{
    error_message.clear();

    if (is_running()) {
        error_message = "Server is already running";
        return false;
    }

    if (config.port == 0) {
        error_message = "Invalid server port";
        return false;
    }

    if (config.backlog <= 0) {
        error_message = "Invalid server backlog";
        return false;
    }

    sockaddr_in address {};

    address.sin_family = AF_INET;
    address.sin_port = htons(config.port);

    if (config.bind_address.find('\0') !=
            std::string::npos ||
        inet_pton(
            AF_INET,
            config.bind_address.c_str(),
            &address.sin_addr) != 1) {

        error_message = "Invalid IPv4 bind address";
        return false;
    }

    UniqueFd candidate(
        socket(
            AF_INET,
            SOCK_STREAM |
            SOCK_CLOEXEC |
            SOCK_NONBLOCK,
            IPPROTO_TCP));

    if (!candidate.valid()) {
        const int saved_errno = errno;

        error_message =
            system_error_message(
                "socket() failed",
                saved_errno);

        return false;
    }

    const int reuse_address = 1;

    if (setsockopt(
            candidate.get(),
            SOL_SOCKET,
            SO_REUSEADDR,
            &reuse_address,
            sizeof(reuse_address)) == -1) {

        const int saved_errno = errno;

        error_message =
            system_error_message(
                "setsockopt() failed",
                saved_errno);

        return false;
    }

    if (bind(
            candidate.get(),
            reinterpret_cast<const sockaddr*>(&address),
            sizeof(address)) == -1) {

        const int saved_errno = errno;

        error_message =
            system_error_message(
                "bind() failed",
                saved_errno);

        return false;
    }

    if (listen(
            candidate.get(),
            config.backlog) == -1) {

        const int saved_errno = errno;

        error_message =
            system_error_message(
                "listen() failed",
                saved_errno);

        return false;
    }

    listen_fd_ = std::move(candidate);

    return true;
}

int TcpServer::accept_client(
    std::string& error_message)
{
    UniqueFd client;

    const AcceptStatus status =
        accept_client(
            client,
            error_message,
            IoOptions{});

    if (status != AcceptStatus::Accepted) {
        return -1;
    }

    return client.release();
}

AcceptStatus TcpServer::accept_client(
    UniqueFd& client_fd,
    std::string& error_message,
    const IoOptions& options)
{
    error_message.clear();

    if (!is_running()) {
        error_message = "Server is not running";
        return AcceptStatus::Error;
    }

    if (options.cancel_fd < -1 ||
        options.cancel_fd == listen_fd_.get()) {

        error_message =
            "Invalid cancellation descriptor";

        return AcceptStatus::Error;
    }

    if (options.timeout_ms < -1) {
        error_message = "Invalid timeout";
        return AcceptStatus::Error;
    }

    const auto deadline =
        Clock::now() +
        std::chrono::milliseconds(
            options.timeout_ms > 0
                ? options.timeout_ms
                : 0);

    while (true) {
        int remaining_timeout =
            options.timeout_ms;

        if (options.timeout_ms > 0) {
            const auto now = Clock::now();

            if (now >= deadline) {
                return AcceptStatus::Timeout;
            }

            remaining_timeout =
                static_cast<int>(
                    std::chrono::ceil<
                        std::chrono::milliseconds>(
                            deadline - now).count());
        }

        const WaitStatus wait_status =
            wait_for_io(
                listen_fd_.get(),
                POLLIN,
                options.cancel_fd,
                remaining_timeout,
                error_message);

        switch (wait_status) {
            case WaitStatus::Cancelled:
                return AcceptStatus::Cancelled;

            case WaitStatus::Timeout:
                return AcceptStatus::Timeout;

            case WaitStatus::Error:
                return AcceptStatus::Error;

            case WaitStatus::Ready:
                break;
        }

        if (options.timeout_ms > 0 &&
            Clock::now() >= deadline) {

            return AcceptStatus::Timeout;
        }

        UniqueFd candidate(
            accept4(
                listen_fd_.get(),
                nullptr,
                nullptr,
                SOCK_CLOEXEC));

        if (candidate.valid()) {
            client_fd = std::move(candidate);

            return AcceptStatus::Accepted;
        }

        const int saved_errno = errno;

        if (saved_errno == EINTR ||
            saved_errno == EAGAIN ||
            saved_errno == EWOULDBLOCK ||
            saved_errno == ECONNABORTED) {

            if (options.timeout_ms == 0) {
                return AcceptStatus::Timeout;
            }

            continue;
        }

        error_message =
            system_error_message(
                "accept4() failed",
                saved_errno);

        return AcceptStatus::Error;
    }
}

void TcpServer::stop() noexcept
{
    listen_fd_.reset();
}

bool TcpServer::is_running() const noexcept
{
    return listen_fd_.valid();
}

} // namespace parking
