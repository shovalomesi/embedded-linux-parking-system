
/**
 * @file test_tcp_server.cpp
 * @brief Automated tests for TCP server socket management.
 */

#include "tcp_server.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdlib>
#include <iostream>
#include <string>
#include <type_traits>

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
 * @brief Owns and automatically closes a test socket.
 */
class TestSocket {
public:
    explicit TestSocket(int fd) noexcept : fd_(fd)
    {
    }

    ~TestSocket() noexcept
    {
        if (fd_ >= 0) {
            (void)close(fd_);
        }
    }

    TestSocket(const TestSocket&) = delete;
    TestSocket& operator=(const TestSocket&) = delete;

    int get() const noexcept
    {
        return fd_;
    }

private:
    int fd_;
};

/**
 * @brief Connects a test client to the configured server.
 *
 * @return Connected socket descriptor or -1 on failure.
 */
int connect_client(const parking::ServerConfig& config)
{
    const int fd = socket(
        AF_INET,
        SOCK_STREAM | SOCK_CLOEXEC,
        IPPROTO_TCP);

    if (fd == -1) {
        return -1;
    }

    struct sockaddr_in address {};

    address.sin_family = AF_INET;
    address.sin_port = htons(config.port);

    if (inet_pton(
            AF_INET,
            config.bind_address.c_str(),
            &address.sin_addr) != 1) {

        (void)close(fd);
        return -1;
    }

    if (connect(
            fd,
            reinterpret_cast<const struct sockaddr*>(
                &address),
            sizeof(address)) == -1) {

        (void)close(fd);
        return -1;
    }

    return fd;
}

} // anonymous namespace

int main()
{
    const parking::ServerConfig config {
        "127.0.0.1",
        5000,
        10,
        "config/cities.csv",
        "config/prices.csv"
    };

    parking::TcpServer server;
    std::string error;

    // 1. Initial state and ownership.

    check("Server initially inactive",
          !server.is_running());

    check("Server is not copy constructible",
          !std::is_copy_constructible_v<parking::TcpServer>);

    check("Server is not copy assignable",
          !std::is_copy_assignable_v<parking::TcpServer>);

    check("Server is not move constructible",
          !std::is_move_constructible_v<parking::TcpServer>);

    check("Server is not move assignable",
          !std::is_move_assignable_v<parking::TcpServer>);

    check("Accept before start is rejected",
          server.accept_client(error) == -1 &&
          !error.empty());

    server.stop();

    check("Stop inactive server",
          !server.is_running());

    // 2. Invalid configuration.

    auto invalid = config;
    invalid.port = 0;

    check("Reject invalid port",
          !server.start(invalid, error) &&
          !error.empty() &&
          !server.is_running());

    invalid = config;
    invalid.backlog = 0;

    check("Reject zero backlog",
          !server.start(invalid, error) &&
          !error.empty() &&
          !server.is_running());

    invalid = config;
    invalid.backlog = -1;

    check("Reject negative backlog",
          !server.start(invalid, error) &&
          !error.empty() &&
          !server.is_running());

    invalid = config;
    invalid.bind_address = "256.0.0.1";

    check("Reject invalid IPv4 address",
          !server.start(invalid, error) &&
          !error.empty() &&
          !server.is_running());

    // 3. Start the server.

    const bool started = server.start(config, error);

    check("Start TCP server", started);

    if (!started) {
        std::cerr << "Startup error: " << error << '\n';
        return EXIT_FAILURE;
    }

    check("Server is running",
          server.is_running());

    check("Successful start clears previous error",
          error.empty());

    check("Reject duplicate start",
          !server.start(config, error) &&
          !error.empty() &&
          server.is_running());

    // 4. Port conflict.

    parking::TcpServer second_server;

    check("Reject occupied port",
          !second_server.start(config, error) &&
          !error.empty());

    check("Second server remains inactive",
          !second_server.is_running());

    check("Original server remains active",
          server.is_running());

    // 5. Real TCP client connection.

    {
        TestSocket client(connect_client(config));

        check("Client connects successfully",
              client.get() >= 0);

        if (client.get() < 0) {
            return EXIT_FAILURE;
        }

        TestSocket accepted(
            server.accept_client(error));

        check("Server accepts client",
              accepted.get() >= 0);

        if (accepted.get() < 0) {
            std::cerr << error << '\n';
            return EXIT_FAILURE;
        }

        check("Successful accept clears error",
              error.empty());

        const int flags =
            fcntl(accepted.get(), F_GETFD);

        check("Accepted socket has close-on-exec",
              flags != -1 &&
              (flags & FD_CLOEXEC) != 0);

        check("Server remains active after accept",
              server.is_running());
    }

    // 6. Accept another client.

    {
        TestSocket client(connect_client(config));

        check("Second client connects",
              client.get() >= 0);

        if (client.get() < 0) {
            return EXIT_FAILURE;
        }

        TestSocket accepted(
            server.accept_client(error));

        check("Second client accepted",
              accepted.get() >= 0);

        if (accepted.get() < 0) {
            return EXIT_FAILURE;
        }
    }

    // 7. Stop and restart.

    server.stop();

    check("Server stops successfully",
          !server.is_running());

    server.stop();

    check("Repeated stop is safe",
          !server.is_running());

    check("Accept after stop is rejected",
          server.accept_client(error) == -1 &&
          !error.empty());

    const bool restarted = server.start(config, error);

    check("Restart on the same port",
          restarted && server.is_running());

    if (!restarted) {
        std::cerr << error << '\n';
        return EXIT_FAILURE;
    }

    server.stop();

    // 8. Destructor releases listening socket.

    {
        parking::TcpServer temporary_server;

        const bool temporary_started =
            temporary_server.start(config, error);

        check("Temporary server starts",
              temporary_started);

        if (!temporary_started) {
            return EXIT_FAILURE;
        }
    }

    check("Destructor releases listening socket",
          server.start(config, error) &&
          server.is_running());

    server.stop();

    check("Final server state is inactive",
          !server.is_running());

    std::cout << "\n==============================\n";
    std::cout << "TCP Server Socket Tests\n";
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';
    std::cout << "Total:  " << passed + failed << '\n';
    std::cout << "==============================\n";

    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

