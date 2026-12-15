
/**
 * @file test_io_wait.cpp
 * @brief Tests for interruptible I/O waiting.
 */

#include "io_wait.hpp"
#include "unique_fd.hpp"

#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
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

using parking::UniqueFd;
using parking::WaitStatus;
using parking::wait_for_io;

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

int passed = 0;
int failed = 0;

volatile sig_atomic_t signal_received = 0;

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
 * @brief Owns both ends of a non-blocking socket pair.
 */
struct SocketPair {
    UniqueFd first;
    UniqueFd second;

    SocketPair()
    {
        int descriptors[2] {-1, -1};

        if (socketpair(
                AF_UNIX,
                SOCK_STREAM | SOCK_CLOEXEC |
                    SOCK_NONBLOCK,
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
 * @brief Owns both ends of a cancellation pipe.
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
};

/**
 * @brief Writes one byte to a descriptor.
 */
void write_byte(int fd)
{
    const char value = 'X';

    if (write(fd, &value, 1) != 1) {
        throw std::runtime_error(
            "Test write failed");
    }
}

/**
 * @brief Reads one byte from a descriptor.
 */
bool read_byte(int fd)
{
    char value = '\0';

    return read(fd, &value, 1) == 1 &&
           value == 'X';
}

/**
 * @brief Minimal signal handler for EINTR testing.
 */
void test_signal_handler(int)
{
    signal_received = 1;
}

/**
 * @brief Installs and restores a temporary signal handler.
 */
class SignalGuard {
public:

    SignalGuard()
    {
        struct sigaction action {};

        action.sa_handler = test_signal_handler;
        action.sa_flags = 0;

        if (sigemptyset(&action.sa_mask) == -1) {
            throw std::runtime_error(
                "sigemptyset() failed");
        }

        if (sigaction(
                SIGUSR1,
                &action,
                &previous_) == -1) {

            throw std::runtime_error(
                "sigaction() failed");
        }
    }

    ~SignalGuard()
    {
        (void)sigaction(
            SIGUSR1,
            &previous_,
            nullptr);
    }

    SignalGuard(const SignalGuard&) = delete;

    SignalGuard& operator=(
        const SignalGuard&) = delete;

private:

    struct sigaction previous_ {};
};

} // anonymous namespace

int main()
{
    try {
        std::string error;

        // 1. Invalid parameters: 6 tests.

        {
            SocketPair sockets;

            check("Negative I/O descriptor rejected",
                  wait_for_io(
                      -1, POLLIN, -1, 0, error)
                      == WaitStatus::Error);

            check("Invalid descriptor error provided",
                  !error.empty());

            check("Invalid poll events rejected",
                  wait_for_io(
                      sockets.first.get(),
                      0, -1, 0, error)
                      == WaitStatus::Error);

            check("Invalid cancellation descriptor rejected",
                  wait_for_io(
                      sockets.first.get(),
                      POLLIN, -2, 0, error)
                      == WaitStatus::Error);

            check("Identical descriptors rejected",
                  wait_for_io(
                      sockets.first.get(),
                      POLLIN,
                      sockets.first.get(),
                      0, error)
                      == WaitStatus::Error);

            check("Invalid timeout rejected",
                  wait_for_io(
                      sockets.first.get(),
                      POLLIN, -1, -2, error)
                      == WaitStatus::Error);
        }

        // 2. Read and write readiness: 5 tests.

        {
            SocketPair sockets;

            error = "Previous error";

            check("Socket initially ready for writing",
                  wait_for_io(
                      sockets.first.get(),
                      POLLOUT, -1, 0, error)
                      == WaitStatus::Ready);

            check("Successful wait clears previous error",
                  error.empty());

            write_byte(sockets.second.get());

            check("Incoming data makes socket readable",
                  wait_for_io(
                      sockets.first.get(),
                      POLLIN, -1, 1000, error)
                      == WaitStatus::Ready);

            check("Wait does not consume incoming data",
                  read_byte(sockets.first.get()));

            check("Socket no longer readable after read",
                  wait_for_io(
                      sockets.first.get(),
                      POLLIN, -1, 0, error)
                      == WaitStatus::Timeout);
        }

        // 3. Timeout behavior: 4 tests.

        {
            SocketPair sockets;

            check("Zero timeout returns immediately",
                  wait_for_io(
                      sockets.first.get(),
                      POLLIN, -1, 0, error)
                      == WaitStatus::Timeout);

            const auto start = Clock::now();

            const WaitStatus status =
                wait_for_io(
                    sockets.first.get(),
                    POLLIN, -1, 100, error);

            const auto elapsed =
                Clock::now() - start;

            check("Finite wait returns Timeout",
                  status == WaitStatus::Timeout);

            check("Finite timeout respects waiting period",
                  elapsed >= 90ms &&
                  elapsed < 2s);

            check("Timeout does not produce an error",
                  error.empty());
        }

        // 4. Cancellation: 5 tests.

        {
            SocketPair sockets;
            CancelPipe cancellation;

            write_byte(cancellation.writer.get());

            check("Readable cancellation descriptor cancels wait",
                  wait_for_io(
                      sockets.first.get(),
                      POLLIN,
                      cancellation.reader.get(),
                      -1, error)
                      == WaitStatus::Cancelled);

            check("Cancellation does not produce an error",
                  error.empty());

            check("Cancellation remains pending",
                  wait_for_io(
                      sockets.first.get(),
                      POLLIN,
                      cancellation.reader.get(),
                      0, error)
                      == WaitStatus::Cancelled);

            check("Cancellation byte was not consumed",
                  read_byte(cancellation.reader.get()));

            check("Drained cancellation pipe allows normal wait",
                  wait_for_io(
                      sockets.first.get(),
                      POLLIN,
                      cancellation.reader.get(),
                      0, error)
                      == WaitStatus::Timeout);
        }

        // 5. Cancellation priority: 2 tests.

        {
            SocketPair sockets;
            CancelPipe cancellation;

            write_byte(sockets.second.get());

            write_byte(cancellation.writer.get());

            check("Cancellation takes priority over readable socket",
                  wait_for_io(
                      sockets.first.get(),
                      POLLIN,
                      cancellation.reader.get(),
                      0, error)
                      == WaitStatus::Cancelled);

            check("Cancellation takes priority over writable socket",
                  wait_for_io(
                      sockets.first.get(),
                      POLLOUT,
                      cancellation.reader.get(),
                      0, error)
                      == WaitStatus::Cancelled);
        }

        // 6. Peer disconnection: 3 tests.

        {
            SocketPair sockets;

            write_byte(sockets.second.get());

            sockets.second.reset();

            check("Peer closure is reported as Ready",
                  wait_for_io(
                      sockets.first.get(),
                      POLLIN, -1, 1000, error)
                      == WaitStatus::Ready);

            check("Buffered data survives peer closure",
                  read_byte(sockets.first.get()));

            char buffer = '\0';

            check("Peer closure detected after buffered data",
                  read(
                      sockets.first.get(),
                      &buffer, 1) == 0);
        }

        // 7. Closed descriptors: 4 tests.

        {
            SocketPair sockets;
            CancelPipe cancellation;

            const int closed_socket =
                sockets.first.get();

            sockets.first.reset();

            check("Closed I/O descriptor returns Error",
                  wait_for_io(
                      closed_socket,
                      POLLIN, -1, 0, error)
                      == WaitStatus::Error);

            check("Closed I/O descriptor error provided",
                  !error.empty());

            const int closed_cancel =
                cancellation.reader.get();

            cancellation.reader.reset();

            check("Closed cancellation descriptor returns Error",
                  wait_for_io(
                      sockets.second.get(),
                      POLLIN,
                      closed_cancel,
                      0, error)
                      == WaitStatus::Error);

            check("Closed cancellation descriptor error provided",
                  !error.empty());
        }

        // 8. Cancellation descriptor failure: 2 tests.

        {
            SocketPair sockets;
            CancelPipe cancellation;

            cancellation.writer.reset();

            check("Cancellation pipe hangup returns Error",
                  wait_for_io(
                      sockets.first.get(),
                      POLLIN,
                      cancellation.reader.get(),
                      1000, error)
                      == WaitStatus::Error);

            check("Cancellation pipe failure error provided",
                  !error.empty());
        }

        // 9. EINTR handling: 5 tests.

        {
            SocketPair sockets;
            SignalGuard guard;

            signal_received = 0;

            const pthread_t waiting_thread =
                pthread_self();

            int signal_result = -1;

            std::thread interrupter([&]() {
                std::this_thread::sleep_for(100ms);

                signal_result = pthread_kill(
                    waiting_thread,
                    SIGUSR1);
            });

            const auto start = Clock::now();

            WaitStatus status = WaitStatus::Error;

            try {
                status = wait_for_io(
                    sockets.first.get(),
                    POLLIN, -1, 300, error);
            }
            catch (...) {
                interrupter.join();
                throw;
            }

            const auto elapsed =
                Clock::now() - start;

            interrupter.join();

            check("Test signal sent successfully",
                  signal_result == 0);

            check("Signal handler executed",
                  signal_received == 1);

            check("Interrupted wait eventually times out",
                  status == WaitStatus::Timeout);

            check("Interrupted wait preserves timeout budget",
                  elapsed >= 280ms &&
                  elapsed < 390ms);

            check("EINTR retry does not produce an error",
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
    std::cout << "I/O Wait Tests\n";
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';
    std::cout << "Total:  " << passed + failed << '\n';
    std::cout << "==============================\n";

    return failed == 0 && passed == 36
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}
