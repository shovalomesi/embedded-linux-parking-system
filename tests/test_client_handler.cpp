
/**
 * @file test_client_handler.cpp
 * @brief Integration tests for client connection processing.
 */

#include "client_handler.hpp"
#include "socket_io.hpp"
#include "protocol.h"

#include <sys/socket.h>
#include <poll.h>
#include <unistd.h>

#include <array>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

namespace {

using parking::ClientStatus;
using parking::ReceiveStatus;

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
 * @brief Owns a local stream socket pair.
 */
class SocketPair {
public:

    SocketPair()
    {
        if (socketpair(
                AF_UNIX,
                SOCK_STREAM | SOCK_CLOEXEC,
                0,
                descriptors_) == -1) {

            throw std::runtime_error(
                "socketpair() failed");
        }
    }

    ~SocketPair()
    {
        (void)close(descriptors_[0]);
        (void)close(descriptors_[1]);
    }

    SocketPair(const SocketPair&) = delete;
    SocketPair& operator=(const SocketPair&) = delete;

    int client_fd() const noexcept
    {
        return descriptors_[0];
    }

    int server_fd() const noexcept
    {
        return descriptors_[1];
    }

private:

    int descriptors_[2] {-1, -1};
};

/**
 * @brief Runs a client handler in a worker thread.
 *
 * @details Owns the socket pair and ensures that the
 *          worker thread is joined before destruction.
 */
class TestConnection {
public:

    TestConnection()
        : worker_([this]() {
            status_ = parking::handle_client(
                sockets_.server_fd(),
                error_message_);

            (void)shutdown(
                sockets_.server_fd(),
                SHUT_RDWR);
        })
    {
    }

    ~TestConnection()
    {
        (void)shutdown(
            sockets_.client_fd(),
            SHUT_RDWR);

        if (worker_.joinable()) {
            worker_.join();
        }
    }

    TestConnection(const TestConnection&) = delete;

    TestConnection& operator=(
        const TestConnection&) = delete;

    /**
     * @brief Sends raw request bytes.
     */
    void send(std::string_view data)
    {
        std::string error;

        if (!parking::send_all(
                sockets_.client_fd(),
                data.data(),
                data.size(),
                error)) {

            throw std::runtime_error(error);
        }
    }

    /**
     * @brief Receives one newline-terminated response.
     */
    std::string receive_line()
    {
        std::string response;

        while (response.size() <
               PARKING_MAX_MESSAGE_LENGTH) {

            char byte = '\0';

            std::size_t received = 0;

            std::string error;

            const auto status =
                parking::receive_data(
                    sockets_.client_fd(),
                    &byte,
                    1,
                    received,
                    error);

            if (status != ReceiveStatus::DataReceived ||
                received != 1) {

                throw std::runtime_error(
                    "Failed to receive response: " +
                    error);
            }

            response += byte;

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
    bool no_response_available(int timeout_ms)
    {
        struct pollfd descriptor {};

        descriptor.fd = sockets_.client_fd();
        descriptor.events = POLLIN;

        const int result =
            poll(&descriptor, 1, timeout_ms);

        return result == 0;
    }

    /**
     * @brief Signals that the client has finished sending.
     */
    void finish_sending()
    {
        if (shutdown(
                sockets_.client_fd(),
                SHUT_WR) == -1) {

            throw std::runtime_error(
                "shutdown(SHUT_WR) failed");
        }
    }

    /**
     * @brief Waits for the server handler to terminate.
     */
    ClientStatus join()
    {
        if (worker_.joinable()) {
            worker_.join();
        }

        return status_;
    }

    /**
     * @brief Checks whether the server has closed its stream.
     */
    bool peer_closed()
    {
        char byte = '\0';

        std::size_t received = 0;

        std::string error;

        return parking::receive_data(
                   sockets_.client_fd(),
                   &byte,
                   1,
                   received,
                   error) == ReceiveStatus::PeerClosed;
    }

    /**
     * @brief Returns the handler's final error description.
     *
     * @note Must only be called after join().
     */
    const std::string& error_message() const noexcept
    {
        return error_message_;
    }

private:

    SocketPair sockets_;

    ClientStatus status_ = ClientStatus::ReceiveError;

    std::string error_message_;

    std::thread worker_;
};

/**
 * @brief Sends a request and verifies its response.
 */
void test_request(
    TestConnection& connection,
    const std::string& name,
    std::string_view request,
    std::string_view expected)
{
    connection.send(request);

    check(name,
          connection.receive_line() == expected);
}

} // anonymous namespace

int main()
{
    try {
        const std::string start =
            "START,1001,31.2520,34.7915\n";

        const std::string end =
            "END,1001,31.2520,34.7915\n";

        constexpr std::size_t max_length =
            PARKING_MAX_MESSAGE_LENGTH;

        // 1. Valid requests: 2 tests.

        {
            TestConnection connection;

            test_request(
                connection,
                "Valid START request",
                start,
                "ACK,START,1001\n");

            test_request(
                connection,
                "Valid END request",
                end,
                "ACK,END,1001\n");
        }

        // 2. Fragmented requests: 3 tests.

        {
            TestConnection connection;

            connection.send("START,1001,");

            check(
                "No response after first fragment",
                connection.no_response_available(100));

            connection.send("31.2520,34.7915");

            check(
                "No response before newline",
                connection.no_response_available(100));

            connection.send("\n");

            check(
                "Fragmented request reconstructed",
                connection.receive_line() ==
                    "ACK,START,1001\n");
        }

        // 3. Consecutive requests: 2 tests.

        {
            TestConnection connection;

            connection.send(start + end);

            check(
                "First consecutive response",
                connection.receive_line() ==
                    "ACK,START,1001\n");

            check(
                "Second consecutive response",
                connection.receive_line() ==
                    "ACK,END,1001\n");
        }

        // 4. Invalid requests: 6 tests.

        {
            TestConnection connection;

            test_request(
                connection,
                "Invalid event",
                "STOP,1001,31.2520,34.7915\n",
                "ERROR,INVALID_EVENT\n");

            test_request(
                connection,
                "Invalid customer ID",
                "START,0,31.2520,34.7915\n",
                "ERROR,INVALID_CUSTOMER_ID\n");

            test_request(
                connection,
                "Invalid latitude",
                "START,1001,91,34.7915\n",
                "ERROR,INVALID_COORDINATES\n");

            test_request(
                connection,
                "Invalid longitude",
                "START,1001,31.2520,181\n",
                "ERROR,INVALID_COORDINATES\n");

            test_request(
                connection,
                "Missing request field",
                "START,1001,31.2520\n",
                "ERROR,INVALID_FORMAT\n");

            test_request(
                connection,
                "Empty request",
                "\n",
                "ERROR,INVALID_FORMAT\n");
        }

        // 5. Binary data and CRLF: 2 tests.

        {
            TestConnection connection;

            std::string binary = "START,1001,";
            binary.push_back('\0');
            binary += "31.2520,34.7915\n";

            test_request(
                connection,
                "Embedded null byte rejected",
                binary,
                "ERROR,INVALID_FORMAT\n");

            test_request(
                connection,
                "CRLF request rejected",
                "START,1001,31.2520,34.7915\r\n",
                "ERROR,INVALID_FORMAT\n");
        }

        // 6. Message length boundaries: 2 tests.

        {
            TestConnection connection;

            const std::string prefix = "START,";
            const std::string suffix = "1,0,0\n";

            const std::string exact =
                prefix +
                std::string(
                    max_length -
                    prefix.size() -
                    suffix.size(),
                    '0') +
                suffix;

            test_request(
                connection,
                "Valid request of exactly 128 bytes",
                exact,
                "ACK,START,1\n");

            test_request(
                connection,
                "Request of 129 bytes rejected",
                exact.substr(0, prefix.size()) +
                    "0" +
                    exact.substr(prefix.size()),
                "ERROR,MESSAGE_TOO_LONG\n");
        }

        // 7. Oversized requests and recovery: 3 tests.

        {
            TestConnection connection;

            connection.send(
                std::string(max_length, 'X'));

            check(
                "Overflow detected before newline",
                connection.receive_line() ==
                    "ERROR,MESSAGE_TOO_LONG\n");

            connection.send(
                std::string(1024, 'X'));

            check(
                "No duplicate overflow response",
                connection.no_response_available(100));

            test_request(
                connection,
                "Valid request after oversized message",
                "\n" + start,
                "ACK,START,1001\n");
        }

        // 8. Protocol value boundaries: 2 tests.

        {
            TestConnection connection;

            test_request(
                connection,
                "Maximum customer ID",
                "START,4294967295,0,0\n",
                "ACK,START,4294967295\n");

            test_request(
                connection,
                "Coordinate boundary values",
                "END,1,-90,180\n",
                "ACK,END,1\n");
        }

        // 9. Disconnect with incomplete request: 3 tests.

        {
            TestConnection connection;

            connection.send("START,1001,");

            connection.finish_sending();

            check(
                "Incomplete request ends with PeerClosed",
                connection.join() ==
                    ClientStatus::PeerClosed);

            check(
                "Incomplete request produces no response",
                connection.peer_closed());

            check(
                "Incomplete disconnect has no I/O error",
                connection.error_message().empty());
        }

        // 10. Independent connection state: 2 tests.

        {
            TestConnection first;
            TestConnection second;

            first.send("START,1001,");

            test_request(
                second,
                "Second connection has independent state",
                end,
                "ACK,END,1001\n");

            test_request(
                first,
                "First connection retains its fragment",
                "31.2520,34.7915\n",
                "ACK,START,1001\n");
        }

        // 11. Communication errors: 4 tests.

        {
            std::string error;

            const auto status =
                parking::handle_client(-1, error);

            check(
                "Invalid descriptor returns ReceiveError",
                status == ClientStatus::ReceiveError);

            check(
                "ReceiveError includes error description",
                !error.empty());
        }

        {
            SocketPair sockets;

            std::string error;

            if (!parking::send_all(
                    sockets.client_fd(),
                    start.data(),
                    start.size(),
                    error)) {

                throw std::runtime_error(error);
            }

            if (shutdown(
                    sockets.client_fd(),
                    SHUT_RD) == -1) {

                throw std::runtime_error(
                    "shutdown(SHUT_RD) failed");
            }

            const auto status =
                parking::handle_client(
                    sockets.server_fd(),
                    error);

            check(
                "Closed peer receive side returns SendError",
                status == ClientStatus::SendError);

            check(
                "SendError includes error description",
                !error.empty());
        }

        // 12. Graceful stream termination: 3 tests.

        {
            TestConnection connection;

            connection.send(start);

            connection.finish_sending();

            check(
                "Complete request processed before EOF",
                connection.receive_line() ==
                    "ACK,START,1001\n");

            check(
                "Graceful termination returns PeerClosed",
                connection.join() ==
                    ClientStatus::PeerClosed);

            check(
                "Graceful termination has no error",
                connection.error_message().empty());
        }
    }
    catch (const std::exception& exception) {
        ++failed;

        std::cerr << "[FATAL] "
                  << exception.what()
                  << '\n';
    }

    std::cout << "\n==============================\n";
    std::cout << "Client Handler Tests\n";
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';
    std::cout << "Total:  " << passed + failed << '\n';
    std::cout << "==============================\n";

    return failed == 0 && passed == 34
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}
