
/**
 * @file test_client_handler_control.cpp
 * @brief Tests client handler cancellation and timeout behavior.
 */

#include "client_handler.hpp"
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
using parking::ClientStatus;
using parking::ReceiveStatus;
using parking::SendStatus;
using parking::handle_client;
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
    UniqueFd server;
    UniqueFd client;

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

        server.reset(descriptors[0]);
        client.reset(descriptors[1]);
    }
};

/**
 * @brief Owns a cancellation pipe.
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
 * @brief Sends test data with a bounded timeout.
 */
void send_test_data(
    int fd,
    const std::string& message)
{
    std::string error;

    if (send_all(
            fd,
            message.data(),
            message.size(),
            error,
            IoOptions{-1, 1000})
            != SendStatus::Success) {

        throw std::runtime_error(
            "Test send failed: " + error);
    }
}

/**
 * @brief Receives a single newline-terminated response.
 */
std::string receive_line(int fd)
{
    std::string response;
    std::string error;

    while (response.size() < 128) {
        char byte = '\0';

        std::size_t received = 0;

        const ReceiveStatus status =
            receive_data(
                fd,
                &byte,
                1,
                received,
                error,
                IoOptions{-1, 1000});

        if (status != ReceiveStatus::DataReceived ||
            received != 1) {

            throw std::runtime_error(
                "Failed to receive response: " +
                error);
        }

        response.push_back(byte);

        if (byte == '\n') {
            return response;
        }
    }

    throw std::runtime_error(
        "Response exceeded maximum length");
}

/**
 * @brief Checks that no response is currently available.
 */
bool no_response_available(int fd)
{
    char byte = '\0';

    std::size_t received = 0;

    std::string error;

    return receive_data(
               fd,
               &byte,
               1,
               received,
               error,
               IoOptions{-1, 0})
           == ReceiveStatus::Timeout;
}

} // anonymous namespace

int main()
{
    try {
        std::string error;

        // 1. Pending cancellation: 3 tests.

        {
            SocketPair sockets;
            CancelPipe cancellation;

            if (!cancellation.request()) {
                throw std::runtime_error(
                    "Cancellation request failed");
            }

            const ClientStatus status =
                handle_client(
                    sockets.server.get(),
                    error,
                    IoOptions{
                        cancellation.reader.get(),
                        -1});

            check("Pending cancellation stops handler",
                  status == ClientStatus::Cancelled);

            check("Cancellation is not an error",
                  error.empty());

            check("Cancelled handler sends no response",
                  no_response_available(
                      sockets.client.get()));
        }

        // 2. Delayed cancellation: 4 tests.

        {
            SocketPair sockets;
            CancelPipe cancellation;

            bool requested = false;

            std::thread canceller([&]() {
                std::this_thread::sleep_for(100ms);

                requested =
                    cancellation.request();
            });

            const auto start = Clock::now();

            ClientStatus status =
                ClientStatus::ReceiveError;

            try {
                status = handle_client(
                    sockets.server.get(),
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

            check("Waiting handler is cancelled",
                  status == ClientStatus::Cancelled);

            check("Handler exits before timeout",
                  elapsed < 2s);

            check("Delayed cancellation leaves no error",
                  error.empty());
        }

        // 3. Idle client timeout: 3 tests.

        {
            SocketPair sockets;

            const auto start = Clock::now();

            const ClientStatus status =
                handle_client(
                    sockets.server.get(),
                    error,
                    IoOptions{-1, 100});

            const auto elapsed =
                Clock::now() - start;

            check("Idle client causes timeout",
                  status == ClientStatus::Timeout);

            check("Idle timeout respects waiting period",
                  elapsed >= 90ms &&
                  elapsed < 2s);

            check("Idle timeout leaves no error",
                  error.empty());
        }

        // 4. Incomplete message timeout: 3 tests.

        {
            SocketPair sockets;

            send_test_data(
                sockets.client.get(),
                "START,1001,31.2520");

            const ClientStatus status =
                handle_client(
                    sockets.server.get(),
                    error,
                    IoOptions{-1, 100});

            check("Incomplete message causes timeout",
                  status == ClientStatus::Timeout);

            check("Incomplete message produces no response",
                  no_response_available(
                      sockets.client.get()));

            check("Incomplete message timeout leaves no error",
                  error.empty());
        }

        // 5. Successful communication: 4 tests.

        {
            SocketPair sockets;
            CancelPipe cancellation;

            send_test_data(
                sockets.client.get(),
                "START,1001,31.2520,34.7915\n");

            send_test_data(
                sockets.client.get(),
                "END,1001,31.2520,34.7915\n");

            if (shutdown(
                    sockets.client.get(),
                    SHUT_WR) == -1) {

                throw std::runtime_error(
                    "shutdown() failed");
            }

            const ClientStatus status =
                handle_client(
                    sockets.server.get(),
                    error,
                    IoOptions{
                        cancellation.reader.get(),
                        1000});

            check("Configured handler processes client",
                  status == ClientStatus::PeerClosed);

            check("Configured handler returns START ACK",
                  receive_line(
                      sockets.client.get())
                      == "ACK,START,1001\n");

            check("Configured handler returns END ACK",
                  receive_line(
                      sockets.client.get())
                      == "ACK,END,1001\n");

            check("Successful handling leaves no error",
                  error.empty());
        }

        // 6. Cancellation priority: 3 tests.

        {
            SocketPair sockets;
            CancelPipe cancellation;

            const std::string message =
                "START,1001,31.2520,34.7915\n";

            send_test_data(
                sockets.client.get(),
                message);

            if (!cancellation.request()) {
                throw std::runtime_error(
                    "Cancellation request failed");
            }

            const ClientStatus status =
                handle_client(
                    sockets.server.get(),
                    error,
                    IoOptions{
                        cancellation.reader.get(),
                        1000});

            check("Cancellation takes priority over request",
                  status == ClientStatus::Cancelled);

            check("Cancelled request produces no ACK",
                  no_response_available(
                      sockets.client.get()));

            std::array<char, 128> buffer {};

            std::string remaining;

            while (remaining.size() < message.size()) {
                std::size_t received = 0;

                const ReceiveStatus receive_status =
                    receive_data(
                        sockets.server.get(),
                        buffer.data(),
                        buffer.size(),
                        received,
                        error,
                        IoOptions{-1, 0});

                if (receive_status !=
                    ReceiveStatus::DataReceived) {
                    break;
                }

                remaining.append(
                    buffer.data(),
                    received);
            }

            check("Cancelled request remains unread",
                  remaining == message);
        }

        // 7. Socket ownership: 2 tests.

        {
            SocketPair sockets;
            CancelPipe cancellation;

            if (!cancellation.request()) {
                throw std::runtime_error(
                    "Cancellation request failed");
            }

            const ClientStatus status =
                handle_client(
                    sockets.server.get(),
                    error,
                    IoOptions{
                        cancellation.reader.get(),
                        1000});

            check("Handler does not close client socket",
                  status == ClientStatus::Cancelled &&
                  fcntl(
                      sockets.server.get(),
                      F_GETFD) != -1);

            check("Handler does not close cancellation FD",
                  fcntl(
                      cancellation.reader.get(),
                      F_GETFD) != -1);
        }
    }
    catch (const std::exception& exception) {
        ++failed;

        std::cerr << "[FATAL] "
                  << exception.what()
                  << '\n';
    }

    std::cout << "\n==============================\n";
    std::cout << "Client Handler Control Tests\n";
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';
    std::cout << "Total:  " << passed + failed << '\n';
    std::cout << "==============================\n";

    return failed == 0 && passed == 22
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}
