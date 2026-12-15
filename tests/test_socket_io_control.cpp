
/**
 * @file test_socket_io_control.cpp
 * @brief Tests socket cancellation and timeout behavior.
 */

#include "socket_io.hpp"
#include "unique_fd.hpp"

#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

namespace {

using parking::UniqueFd;
using parking::IoOptions;
using parking::ReceiveStatus;
using parking::SendStatus;
using parking::receive_data;
using parking::send_all;

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

int passed = 0;
int failed = 0;

/**
 * @brief Records an individual test result.
 */
void check(const std::string& name, bool condition)
{
    if (condition) {
        ++passed;
        std::cout << "[PASS] " << name << '\n';
    }
    else {
        ++failed;
        std::cerr << "[FAIL] " << name << '\n';
    }
}

/**
 * @brief Owns a connected socket pair.
 */
struct SocketPair {
    UniqueFd first;
    UniqueFd second;

    SocketPair()
    {
        int descriptors[2] {-1, -1};

        if (socketpair(
                AF_UNIX,
                SOCK_STREAM | SOCK_CLOEXEC,
                0,
                descriptors) == -1) {

            throw std::runtime_error(
                "socketpair() failed");
        }

        first.reset(descriptors[0]);
        second.reset(descriptors[1]);
    }
};

/**
 * @brief Owns a pipe used to request cancellation.
 */
struct CancelPipe {
    UniqueFd reader;
    UniqueFd writer;

    CancelPipe()
    {
        int descriptors[2] {-1, -1};

        if (pipe2(
                descriptors,
                O_CLOEXEC | O_NONBLOCK) == -1) {

            throw std::runtime_error(
                "pipe2() failed");
        }

        reader.reset(descriptors[0]);
        writer.reset(descriptors[1]);
    }

    /**
     * @brief Makes the cancellation descriptor readable.
     */
    bool request() const noexcept
    {
        const char value = 'X';

        while (true) {
            const ssize_t result =
                write(writer.get(), &value, 1);

            if (result == 1) {
                return true;
            }

            if (result == -1 && errno == EINTR) {
                continue;
            }

            return false;
        }
    }
};

/**
 * @brief Fills a socket send buffer without blocking.
 *
 * @param fd Connected socket descriptor.
 * @return Number of bytes successfully queued.
 */
std::size_t fill_send_buffer(int fd)
{
    const int buffer_size = 4096;

    if (setsockopt(
            fd,
            SOL_SOCKET,
            SO_SNDBUF,
            &buffer_size,
            sizeof(buffer_size)) == -1) {

        throw std::runtime_error(
            "setsockopt() failed");
    }

    std::array<char, 4096> buffer {};

    std::size_t total = 0;

    while (true) {
        const ssize_t result = send(
            fd,
            buffer.data(),
            buffer.size(),
            MSG_DONTWAIT | MSG_NOSIGNAL);

        if (result > 0) {
            total +=
                static_cast<std::size_t>(result);

            continue;
        }

        if (result == -1) {
            const int saved_errno = errno;

            if (saved_errno == EINTR) {
                continue;
            }

            if (saved_errno == EAGAIN ||
                saved_errno == EWOULDBLOCK) {

                return total;
            }
        }

        throw std::runtime_error(
            "Failed to fill socket send buffer");
    }
}

} // anonymous namespace

int main()
{
    try {
        std::string error;

        std::array<char, 128> buffer {};

        std::size_t bytes_received = 0;

        // 1. Invalid I/O options: 4 tests.

        {
            SocketPair sockets;

            check("Invalid receive timeout rejected",
                  receive_data(
                      sockets.first.get(),
                      buffer.data(),
                      buffer.size(),
                      bytes_received,
                      error,
                      IoOptions{-1, -2})
                      == ReceiveStatus::Error);

            check("Invalid receive cancellation FD rejected",
                  receive_data(
                      sockets.first.get(),
                      buffer.data(),
                      buffer.size(),
                      bytes_received,
                      error,
                      IoOptions{-2, 0})
                      == ReceiveStatus::Error);

            check("Invalid send timeout rejected",
                  send_all(
                      sockets.first.get(),
                      "X", 1, error,
                      IoOptions{-1, -2})
                      == SendStatus::Error);

            check("Identical cancellation and socket FD rejected",
                  send_all(
                      sockets.first.get(),
                      "X", 1, error,
                      IoOptions{
                          sockets.first.get(), 0})
                      == SendStatus::Error);
        }

        // 2. Receive timeout: 4 tests.

        {
            SocketPair sockets;

            check("Immediate receive timeout",
                  receive_data(
                      sockets.first.get(),
                      buffer.data(),
                      buffer.size(),
                      bytes_received,
                      error,
                      IoOptions{-1, 0})
                      == ReceiveStatus::Timeout);

            const auto start = Clock::now();

            const ReceiveStatus status =
                receive_data(
                    sockets.first.get(),
                    buffer.data(),
                    buffer.size(),
                    bytes_received,
                    error,
                    IoOptions{-1, 100});

            const auto elapsed =
                Clock::now() - start;

            check("Finite receive timeout",
                  status == ReceiveStatus::Timeout);

            check("Receive timeout respects waiting period",
                  elapsed >= 90ms &&
                  elapsed < 2s);

            check("Timeout leaves zero bytes and no error",
                  bytes_received == 0 &&
                  error.empty());
        }

        // 3. Receive cancellation: 4 tests.

        {
            SocketPair sockets;
            CancelPipe cancellation;

            if (!cancellation.request()) {
                throw std::runtime_error(
                    "Cancellation request failed");
            }

            const IoOptions options {
                cancellation.reader.get(), -1
            };

            check("Pending cancellation stops receive",
                  receive_data(
                      sockets.first.get(),
                      buffer.data(),
                      buffer.size(),
                      bytes_received,
                      error,
                      options)
                      == ReceiveStatus::Cancelled);

            check("Cancelled receive leaves zero bytes",
                  bytes_received == 0);

            check("Cancelled receive is not an error",
                  error.empty());

            if (!send_all(
                    sockets.second.get(),
                    "X", 1, error)) {

                throw std::runtime_error(
                    "Test send failed");
            }

            check("Cancellation takes priority over incoming data",
                  receive_data(
                      sockets.first.get(),
                      buffer.data(),
                      buffer.size(),
                      bytes_received,
                      error,
                      options)
                      == ReceiveStatus::Cancelled);
        }

        // 4. Cancellation during active wait: 3 tests.

        {
            SocketPair sockets;
            CancelPipe cancellation;

            bool requested = false;

            std::thread canceller([&]() {
                std::this_thread::sleep_for(100ms);

                requested = cancellation.request();
            });

            const auto start = Clock::now();

            ReceiveStatus status =
                ReceiveStatus::Error;

            try {
                status = receive_data(
                    sockets.first.get(),
                    buffer.data(),
                    buffer.size(),
                    bytes_received,
                    error,
                    IoOptions{
                        cancellation.reader.get(),
                        3000});
            }
            catch (...) {
                canceller.join();
                throw;
            }

            const auto elapsed =
                Clock::now() - start;

            canceller.join();

            check("Delayed cancellation request succeeds",
                  requested);

            check("Waiting receive operation is cancelled",
                  status == ReceiveStatus::Cancelled);

            check("Cancellation returns before timeout",
                  elapsed < 2s);
        }

        // 5. Send cancellation: 3 tests.

        {
            SocketPair sockets;
            CancelPipe cancellation;

            if (!cancellation.request()) {
                throw std::runtime_error(
                    "Cancellation request failed");
            }

            check("Pending cancellation stops send",
                  send_all(
                      sockets.first.get(),
                      "X", 1, error,
                      IoOptions{
                          cancellation.reader.get(),
                          -1})
                      == SendStatus::Cancelled);

            check("Cancelled send is not an error",
                  error.empty());

            check("Cancelled send transmits no data",
                  receive_data(
                      sockets.second.get(),
                      buffer.data(),
                      buffer.size(),
                      bytes_received,
                      error,
                      IoOptions{-1, 0})
                      == ReceiveStatus::Timeout);
        }

        // 6. Full send buffer: 3 tests.

        {
            SocketPair sockets;

            const std::size_t queued =
                fill_send_buffer(
                    sockets.first.get());

            check("Socket send buffer filled",
                  queued > 0);

            const auto start = Clock::now();

            const SendStatus status =
                send_all(
                    sockets.first.get(),
                    "X", 1, error,
                    IoOptions{-1, 100});

            const auto elapsed =
                Clock::now() - start;

            check("Full send buffer causes timeout",
                  status == SendStatus::Timeout);

            check("Send timeout respects waiting period",
                  elapsed >= 90ms &&
                  elapsed < 2s &&
                  error.empty());
        }

        // 7. Successful communication: 3 tests.

        {
            SocketPair sockets;
            CancelPipe cancellation;

            const IoOptions options {
                cancellation.reader.get(), 1000
            };

            const std::string message =
                "START,1001,31.2520,34.7915\n";

            check("Send succeeds with I/O options",
                  send_all(
                      sockets.first.get(),
                      message.data(),
                      message.size(),
                      error,
                      options)
                      == SendStatus::Success);

            std::string received;

            ReceiveStatus status =
                ReceiveStatus::DataReceived;

            while (received.size() < message.size()) {
                status = receive_data(
                    sockets.second.get(),
                    buffer.data(),
                    buffer.size(),
                    bytes_received,
                    error,
                    options);

                if (status !=
                    ReceiveStatus::DataReceived) {
                    break;
                }

                received.append(
                    buffer.data(),
                    bytes_received);
            }

            check("Receive succeeds with I/O options",
                  status == ReceiveStatus::DataReceived);

            check("Received message matches original",
                  received == message &&
                  error.empty());
        }
    }
    catch (const std::exception& exception) {
        ++failed;

        std::cerr << "[FATAL] "
                  << exception.what()
                  << '\n';
    }

    std::cout << "\n==============================\n";
    std::cout << "Socket I/O Control Tests\n";
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';
    std::cout << "Total:  " << passed + failed << '\n';
    std::cout << "==============================\n";

    return failed == 0 && passed == 24
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}
