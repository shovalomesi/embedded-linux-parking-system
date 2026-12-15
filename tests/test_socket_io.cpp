
/**
 * @file test_socket_io.cpp
 * @brief Automated tests for socket transmission and reception.
 */

#include "socket_io.hpp"

#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <thread>

namespace {

int passed = 0;
int failed = 0;

/**
 * @brief Records and displays a test result.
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
 * @brief Owns two connected stream sockets.
 */
class SocketPair {
public:
    SocketPair()
    {
        if (socketpair(
                AF_UNIX,
                SOCK_STREAM | SOCK_CLOEXEC,
                0,
                sockets_) == -1) {

            throw std::runtime_error(
                "Unable to create socket pair");
        }
    }

    ~SocketPair() noexcept
    {
        close_first();
        close_second();
    }

    SocketPair(const SocketPair&) = delete;
    SocketPair& operator=(const SocketPair&) = delete;

    int first() const noexcept
    {
        return sockets_[0];
    }

    int second() const noexcept
    {
        return sockets_[1];
    }

    void close_first() noexcept
    {
        if (sockets_[0] >= 0) {
            (void)close(sockets_[0]);
            sockets_[0] = -1;
        }
    }

    void close_second() noexcept
    {
        if (sockets_[1] >= 0) {
            (void)close(sockets_[1]);
            sockets_[1] = -1;
        }
    }

private:
    int sockets_[2] = {-1, -1};
};

/**
 * @brief Receives exactly the requested number of bytes.
 */
bool receive_exact(
    int fd,
    std::size_t length,
    std::string& output,
    std::string& error)
{
    output.clear();
    std::array<char, 4096> buffer {};

    while (output.size() < length) {
        std::size_t received = 0;

        const auto capacity = std::min(
            buffer.size(),
            length - output.size());

        const auto status = parking::receive_data(
            fd,
            buffer.data(),
            capacity,
            received,
            error);

        if (status != parking::ReceiveStatus::DataReceived) {
            return false;
        }

        output.append(buffer.data(), received);
    }

    return true;
}

} // anonymous namespace

int main()
{
    try {
        std::string error;
        std::array<char, 256> buffer {};
        std::size_t received = 0;

        // 1. Invalid receive arguments: 4 tests.

        {
            SocketPair pair;

            received = 100;

            check(
                "Reject negative receive descriptor",
                parking::receive_data(
                    -1, buffer.data(), buffer.size(),
                    received, error)
                    == parking::ReceiveStatus::Error &&
                received == 0 &&
                !error.empty());

            check(
                "Reject null receive buffer",
                parking::receive_data(
                    pair.first(), nullptr, 10,
                    received, error)
                    == parking::ReceiveStatus::Error &&
                received == 0 &&
                !error.empty());

            check(
                "Reject zero receive capacity",
                parking::receive_data(
                    pair.first(), buffer.data(), 0,
                    received, error)
                    == parking::ReceiveStatus::Error &&
                received == 0 &&
                !error.empty());

            const auto oversized =
                static_cast<std::size_t>(
                    std::numeric_limits<ssize_t>::max()) + 1U;

            check(
                "Reject oversized receive capacity",
                parking::receive_data(
                    pair.first(), buffer.data(), oversized,
                    received, error)
                    == parking::ReceiveStatus::Error &&
                received == 0 &&
                !error.empty());
        }

        // 2. Invalid send arguments: 4 tests.

        {
            SocketPair pair;

            check(
                "Reject negative send descriptor",
                !parking::send_all(
                    -1, "A", 1, error) &&
                !error.empty());

            check(
                "Reject null send buffer",
                !parking::send_all(
                    pair.first(), nullptr, 1, error) &&
                !error.empty());

            const auto oversized =
                static_cast<std::size_t>(
                    std::numeric_limits<ssize_t>::max()) + 1U;

            check(
                "Reject oversized send length",
                !parking::send_all(
                    pair.first(), "A", oversized, error) &&
                !error.empty());

            check(
                "Allow zero-length send",
                parking::send_all(
                    pair.first(), nullptr, 0, error) &&
                error.empty());
        }

        // 3. Basic data transmission: 5 tests.

        {
            SocketPair pair;

            const std::string message =
                "START,1001,31.2520,34.7915\n";

            error = "Previous error";

            const bool sent = parking::send_all(
                pair.first(),
                message.data(),
                message.size(),
                error);

            check("Send parking request", sent);
            check("Successful send clears error", error.empty());

            if (!sent) {
                return EXIT_FAILURE;
            }

            std::string output;
            error = "Previous error";

            const bool loaded = receive_exact(
                pair.second(),
                message.size(),
                output,
                error);

            check("Receive parking request", loaded);

            check("Received request matches original",
                  output == message);

            check("Successful receive clears error",
                  error.empty());
        }

        // 4. Bidirectional communication: 2 tests.

        {
            SocketPair pair;

            const std::string response =
                "OK,START,1001\n";

            const bool sent = parking::send_all(
                pair.second(),
                response.data(),
                response.size(),
                error);

            check("Send response in reverse direction", sent);

            if (!sent) {
                return EXIT_FAILURE;
            }

            std::string output;

            check(
                "Receive response in reverse direction",
                receive_exact(
                    pair.first(),
                    response.size(),
                    output,
                    error) &&
                output == response);
        }

        // 5. Binary data: 2 tests.

        {
            SocketPair pair;

            const std::string binary("A\0B\0C", 5);

            const bool sent = parking::send_all(
                pair.first(),
                binary.data(),
                binary.size(),
                error);

            check("Send binary data with null bytes", sent);

            if (!sent) {
                return EXIT_FAILURE;
            }

            std::string output;

            check(
                "Receive binary data without truncation",
                receive_exact(
                    pair.second(),
                    binary.size(),
                    output,
                    error) &&
                output == binary);
        }

        // 6. Receive buffer boundaries: 3 tests.

        {
            SocketPair pair;

            const std::string message = "ABCDEFGHIJ";

            if (!parking::send_all(
                    pair.first(),
                    message.data(),
                    message.size(),
                    error)) {

                return EXIT_FAILURE;
            }

            buffer.fill('X');

            const auto status = parking::receive_data(
                pair.second(),
                buffer.data(),
                4,
                received,
                error);

            check(
                "Receive respects buffer capacity",
                status == parking::ReceiveStatus::DataReceived &&
                received > 0 &&
                received <= 4);

            check(
                "Receive does not append null terminator",
                received > 0 &&
                received <= 4 &&
                buffer[received] == 'X');

            if (status != parking::ReceiveStatus::DataReceived ||
                received == 0 || received > 4) {

                return EXIT_FAILURE;
            }

            const std::string first_part(
                buffer.data(), received);

            std::string remaining;

            check(
                "Remaining bytes are preserved",
                receive_exact(
                    pair.second(),
                    message.size() - received,
                    remaining,
                    error) &&
                first_part + remaining == message);
        }

        // 7. Peer closure and broken connection: 3 tests.

        {
            SocketPair pair;

            pair.close_second();

            received = 100;
            error = "Previous error";

            check(
                "Detect peer closure",
                parking::receive_data(
                    pair.first(),
                    buffer.data(),
                    buffer.size(),
                    received,
                    error)
                    == parking::ReceiveStatus::PeerClosed &&
                received == 0);

            check("Peer closure is not a receive error",
                  error.empty());

            check(
                "Send to closed peer fails without SIGPIPE",
                !parking::send_all(
                    pair.first(), "A", 1, error) &&
                !error.empty());
        }

        // 8. System-level descriptor errors: 2 tests.

        {
            SocketPair pair;

            const int closed_fd = pair.first();

            pair.close_first();

            check(
                "Receive on closed descriptor fails",
                parking::receive_data(
                    closed_fd,
                    buffer.data(),
                    buffer.size(),
                    received,
                    error)
                    == parking::ReceiveStatus::Error &&
                received == 0 &&
                !error.empty());

            check(
                "Send on closed descriptor fails",
                !parking::send_all(
                    closed_fd, "A", 1, error) &&
                !error.empty());
        }

        // 9. Large transfer with a small send buffer: 5 tests.

        {
            SocketPair pair;

            const int send_buffer_size = 4096;

            const bool configured = setsockopt(
                pair.first(),
                SOL_SOCKET,
                SO_SNDBUF,
                &send_buffer_size,
                sizeof(send_buffer_size)) == 0;

            check("Configure small socket send buffer",
                  configured);

            if (!configured) {
                return EXIT_FAILURE;
            }

            std::string payload(1024 * 1024, '\0');

            for (std::size_t i = 0; i < payload.size(); ++i) {
                payload[i] = static_cast<char>(i % 127);
            }

            std::string output;
            std::string sender_error;

            bool send_success = false;

            std::thread sender([&]() {
                send_success = parking::send_all(
                    pair.first(),
                    payload.data(),
                    payload.size(),
                    sender_error);

                (void)shutdown(pair.first(), SHUT_WR);
            });

            const bool receive_success = receive_exact(
                pair.second(),
                payload.size(),
                output,
                error);

            if (!receive_success) {
                (void)shutdown(pair.second(), SHUT_RDWR);
            }

            sender.join();

            check("Send large payload", send_success);

            check("Receive large payload", receive_success);

            check("Large payload size matches",
                  output.size() == payload.size());

            check("Large payload content matches",
                  output == payload);
        }

        std::cout << "\n==============================\n";
        std::cout << "Socket I/O Tests\n";
        std::cout << "Passed: " << passed << '\n';
        std::cout << "Failed: " << failed << '\n';
        std::cout << "Total:  " << passed + failed << '\n';
        std::cout << "==============================\n";

        return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    catch (const std::exception& exception) {
        std::cerr << "Test execution error: "
                  << exception.what() << '\n';

        return EXIT_FAILURE;
    }
}
