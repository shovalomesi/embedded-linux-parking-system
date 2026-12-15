
/**
 * @file test_tcp_server_control.cpp
 * @brief Tests TCP acceptance cancellation, timeout and ownership.
 */

#include "tcp_server.hpp"
#include "unique_fd.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

namespace {

using parking::TcpServer;
using parking::ServerConfig;
using parking::UniqueFd;
using parking::IoOptions;
using parking::AcceptStatus;

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

constexpr unsigned short TEST_PORT = 5000;

int passed = 0;
int failed = 0;

/**
 * @brief Records an individual test result.
 */
void check(
    const std::string& name,
    bool condition)
{
    if (condition) {
        ++passed;

        std::cout << "[PASS] "
                  << name << '\n';
    }
    else {
        ++failed;

        std::cerr << "[FAIL] "
                  << name << '\n';
    }
}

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

            if (result == -1 &&
                errno == EINTR) {
                continue;
            }

            return false;
        }
    }
};

/**
 * @brief Starts a TCP server on the loopback interface.
 */
void start_server(TcpServer& server)
{
    ServerConfig config {};

    config.bind_address = "127.0.0.1";
    config.port = TEST_PORT;
    config.backlog = 10;

    std::string error;

    if (!server.start(config, error)) {
        throw std::runtime_error(
            "Server start failed: " + error);
    }
}

/**
 * @brief Creates a connected TCP test client.
 */
UniqueFd connect_client()
{
    UniqueFd client(
        socket(
            AF_INET,
            SOCK_STREAM | SOCK_CLOEXEC,
            IPPROTO_TCP));

    if (!client.valid()) {
        throw std::runtime_error(
            "Client socket creation failed");
    }

    sockaddr_in address {};

    address.sin_family = AF_INET;
    address.sin_port = htons(TEST_PORT);

    if (inet_pton(
            AF_INET,
            "127.0.0.1",
            &address.sin_addr) != 1) {

        throw std::runtime_error(
            "Invalid test address");
    }

    if (connect(
            client.get(),
            reinterpret_cast<const sockaddr*>(&address),
            sizeof(address)) == -1) {

        throw std::runtime_error(
            "Client connect failed");
    }

    return client;
}

/**
 * @brief Checks whether a descriptor is open.
 */
bool descriptor_is_open(int fd)
{
    return fcntl(fd, F_GETFD) != -1;
}

} // anonymous namespace

int main()
{
    try {
        std::string error;

        // 1. Invalid state and options: 4 tests.

        {
            TcpServer server;
            UniqueFd accepted;

            check(
                "Inactive server rejects acceptance",
                server.accept_client(
                    accepted,
                    error,
                    IoOptions{-1, 0})
                    == AcceptStatus::Error);

            check(
                "Inactive server reports error",
                !error.empty());

            start_server(server);

            check(
                "Invalid cancellation descriptor rejected",
                server.accept_client(
                    accepted,
                    error,
                    IoOptions{-2, 0})
                    == AcceptStatus::Error);

            check(
                "Invalid timeout rejected",
                server.accept_client(
                    accepted,
                    error,
                    IoOptions{-1, -2})
                    == AcceptStatus::Error);
        }

        // 2. Immediate timeout: 3 tests.

        {
            TcpServer server;
            UniqueFd accepted;

            start_server(server);

            const AcceptStatus status =
                server.accept_client(
                    accepted,
                    error,
                    IoOptions{-1, 0});

            check(
                "Immediate timeout without clients",
                status == AcceptStatus::Timeout);

            check(
                "Immediate timeout leaves output empty",
                !accepted.valid());

            check(
                "Immediate timeout leaves no error",
                error.empty());
        }

        // 3. Finite timeout: 4 tests.

        {
            TcpServer server;
            UniqueFd accepted;

            start_server(server);

            const auto start = Clock::now();

            const AcceptStatus status =
                server.accept_client(
                    accepted,
                    error,
                    IoOptions{-1, 100});

            const auto elapsed =
                Clock::now() - start;

            check(
                "Finite acceptance timeout",
                status == AcceptStatus::Timeout);

            check(
                "Acceptance respects timeout duration",
                elapsed >= 90ms &&
                elapsed < 2s);

            check(
                "Finite timeout leaves no error",
                error.empty());

            check(
                "Server remains running after timeout",
                server.is_running());
        }

        // 4. Pending cancellation: 4 tests.

        {
            TcpServer server;
            UniqueFd accepted;
            CancelPipe cancellation;

            start_server(server);

            if (!cancellation.request()) {
                throw std::runtime_error(
                    "Cancellation request failed");
            }

            const AcceptStatus status =
                server.accept_client(
                    accepted,
                    error,
                    IoOptions{
                        cancellation.reader.get(),
                        -1});

            check(
                "Pending cancellation stops acceptance",
                status == AcceptStatus::Cancelled);

            check(
                "Cancelled acceptance leaves output empty",
                !accepted.valid());

            check(
                "Cancellation leaves no error",
                error.empty());

            check(
                "Cancellation remains pending",
                server.accept_client(
                    accepted,
                    error,
                    IoOptions{
                        cancellation.reader.get(),
                        0})
                    == AcceptStatus::Cancelled);
        }

        // 5. Delayed cancellation: 4 tests.

        {
            TcpServer server;
            UniqueFd accepted;
            CancelPipe cancellation;

            start_server(server);

            bool requested = false;

            std::thread canceller([&]() {
                std::this_thread::sleep_for(100ms);

                requested =
                    cancellation.request();
            });

            const auto start = Clock::now();

            AcceptStatus status =
                AcceptStatus::Error;

            try {
                status = server.accept_client(
                    accepted,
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

            check(
                "Delayed cancellation request succeeds",
                requested);

            check(
                "Waiting acceptance is cancelled",
                status == AcceptStatus::Cancelled);

            check(
                "Cancellation exits before timeout",
                elapsed < 2s);

            check(
                "Delayed cancellation leaves no error",
                error.empty());
        }

        // 6. Successful acceptance: 5 tests.

        {
            TcpServer server;
            UniqueFd accepted;
            CancelPipe cancellation;

            start_server(server);

            UniqueFd client =
                connect_client();

            const AcceptStatus status =
                server.accept_client(
                    accepted,
                    error,
                    IoOptions{
                        cancellation.reader.get(),
                        1000});

            check(
                "Configured acceptance succeeds",
                status == AcceptStatus::Accepted);

            check(
                "Accepted descriptor is valid",
                accepted.valid() &&
                descriptor_is_open(accepted.get()));

            const int descriptor_flags =
                fcntl(accepted.get(), F_GETFD);

            check(
                "Accepted descriptor has CLOEXEC",
                descriptor_flags != -1 &&
                (descriptor_flags & FD_CLOEXEC) != 0);

            const int status_flags =
                fcntl(accepted.get(), F_GETFL);

            check(
                "Accepted socket remains blocking",
                status_flags != -1 &&
                (status_flags & O_NONBLOCK) == 0);

            check(
                "Successful acceptance leaves no error",
                error.empty());
        }

        // 7. Cancellation priority: 4 tests.

        {
            TcpServer server;
            UniqueFd accepted;
            CancelPipe cancellation;

            start_server(server);

            UniqueFd client =
                connect_client();

            if (!cancellation.request()) {
                throw std::runtime_error(
                    "Cancellation request failed");
            }

            const AcceptStatus status =
                server.accept_client(
                    accepted,
                    error,
                    IoOptions{
                        cancellation.reader.get(),
                        1000});

            check(
                "Cancellation takes priority over connection",
                status == AcceptStatus::Cancelled);

            check(
                "Cancelled connection is not accepted",
                !accepted.valid());

            char value = '\0';

            check(
                "Cancellation descriptor remains readable",
                read(
                    cancellation.reader.get(),
                    &value,
                    1) == 1 &&
                value == 'X');

            check(
                "Pending connection accepted after cancellation",
                server.accept_client(
                    accepted,
                    error,
                    IoOptions{
                        cancellation.reader.get(),
                        1000})
                    == AcceptStatus::Accepted);
        }

        // 8. Resource ownership: 4 tests.

        {
            TcpServer server;

            start_server(server);

            UniqueFd accepted(
                open(
                    "/dev/null",
                    O_RDONLY | O_CLOEXEC));

            if (!accepted.valid()) {
                throw std::runtime_error(
                    "Failed to open /dev/null");
            }

            const int original_fd =
                accepted.get();

            const AcceptStatus timeout_status =
                server.accept_client(
                    accepted,
                    error,
                    IoOptions{-1, 0});

            check(
                "Timeout preserves existing descriptor",
                timeout_status == AcceptStatus::Timeout &&
                accepted.get() == original_fd &&
                descriptor_is_open(original_fd));

            UniqueFd client =
                connect_client();

            const AcceptStatus accept_status =
                server.accept_client(
                    accepted,
                    error,
                    IoOptions{-1, 1000});

            check(
                "Successful acceptance replaces descriptor",
                accept_status == AcceptStatus::Accepted &&
                accepted.valid() &&
                accepted.get() != original_fd);

            const int old_result =
                fcntl(original_fd, F_GETFD);

            const int saved_errno = errno;

            check(
                "Previous descriptor is closed",
                old_result == -1 &&
                saved_errno == EBADF);

            server.stop();

            check(
                "Accepted socket survives server stop",
                !server.is_running() &&
                descriptor_is_open(accepted.get()));
        }
    }
    catch (const std::exception& exception) {
        ++failed;

        std::cerr << "[FATAL] "
                  << exception.what()
                  << '\n';
    }

    std::cout << "\n==============================\n";
    std::cout << "TCP Server Control Tests\n";
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';
    std::cout << "Total:  " << passed + failed << '\n';
    std::cout << "==============================\n";

    return failed == 0 && passed == 32
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}
