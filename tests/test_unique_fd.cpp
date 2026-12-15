
/**
 * @file test_unique_fd.cpp
 * @brief Automated tests for RAII file descriptor ownership.
 */

#include "unique_fd.hpp"

#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

namespace {

using parking::UniqueFd;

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
 * @brief Opens a Linux test device.
 *
 * @return Valid file descriptor.
 * @throws std::runtime_error if opening fails.
 */
int open_test_fd()
{
    const int fd = open(
        "/dev/null",
        O_RDWR | O_CLOEXEC);

    if (fd == -1) {
        throw std::runtime_error(
            "Failed to open /dev/null");
    }

    return fd;
}

/**
 * @brief Checks whether a descriptor is open.
 */
bool is_fd_open(int fd)
{
    return fcntl(fd, F_GETFD) != -1;
}

/**
 * @brief Checks whether a descriptor has been closed.
 */
bool is_fd_closed(int fd)
{
    errno = 0;

    return fcntl(fd, F_GETFD) == -1 &&
           errno == EBADF;
}

} // anonymous namespace

int main()
{
    try {
        // 1. Initial and invalid states: 5 tests.

        {
            UniqueFd empty;

            check("Default descriptor is -1",
                  empty.get() == -1);

            check("Default owner is invalid",
                  !empty.valid());

            check("Release from empty owner returns -1",
                  empty.release() == -1);

            UniqueFd invalid(-1);

            check("Explicit invalid descriptor",
                  !invalid.valid());

            UniqueFd negative(-10);

            check("Negative descriptor normalized to -1",
                  negative.get() == -1 &&
                  !negative.valid());
        }

        // 2. Ownership type properties: 4 tests.

        {
            check("Copy construction is disabled",
                  !std::is_copy_constructible_v<UniqueFd>);

            check("Copy assignment is disabled",
                  !std::is_copy_assignable_v<UniqueFd>);

            check("Move construction is noexcept",
                  std::is_nothrow_move_constructible_v<
                      UniqueFd>);

            check("Move assignment is noexcept",
                  std::is_nothrow_move_assignable_v<
                      UniqueFd>);
        }

        // 3. Ownership and automatic close: 4 tests.

        {
            const int fd = open_test_fd();

            {
                UniqueFd owner(fd);

                check("Owner contains original descriptor",
                      owner.get() == fd);

                check("Owner reports valid descriptor",
                      owner.valid());

                check("Owned descriptor remains open",
                      is_fd_open(fd));
            }

            check("Destructor closes owned descriptor",
                  is_fd_closed(fd));
        }

        // 4. Move constructor: 4 tests.

        {
            const int fd = open_test_fd();

            {
                UniqueFd source(fd);

                UniqueFd destination(
                    std::move(source));

                check("Move constructor transfers descriptor",
                      destination.get() == fd);

                check("Moved-from owner becomes empty",
                      !source.valid() &&
                      source.get() == -1);

                check("Moved descriptor remains open",
                      is_fd_open(fd));
            }

            check("Moved descriptor closes on destruction",
                  is_fd_closed(fd));
        }

        // 5. Move assignment: 5 tests.

        {
            UniqueFd source(open_test_fd());

            UniqueFd destination(open_test_fd());

            const int source_fd = source.get();

            const int previous_fd = destination.get();

            destination = std::move(source);

            check("Move assignment transfers ownership",
                  destination.get() == source_fd);

            check("Move assignment clears source",
                  !source.valid());

            check("Move assignment closes previous resource",
                  is_fd_closed(previous_fd));

            check("Transferred resource remains open",
                  is_fd_open(source_fd));

            destination.reset();

            check("Transferred resource closes on reset",
                  is_fd_closed(source_fd));
        }

        // 6. Release behavior: 4 tests.

        {
            const int fd = open_test_fd();

            {
                UniqueFd owner(fd);

                const int released = owner.release();

                check("Release returns original descriptor",
                      released == fd);

                check("Release clears ownership",
                      !owner.valid() &&
                      owner.get() == -1);

                check("Release does not close descriptor",
                      is_fd_open(fd));
            }

            UniqueFd cleanup(fd);

            check("Released descriptor survives destructor",
                  is_fd_open(fd));
        }

        // 7. Reset behavior: 5 tests.

        {
            UniqueFd owner(open_test_fd());

            const int previous_fd = owner.get();

            const int replacement_fd = open_test_fd();

            owner.reset(replacement_fd);

            check("Reset closes previous descriptor",
                  is_fd_closed(previous_fd));

            check("Reset adopts replacement descriptor",
                  owner.get() == replacement_fd &&
                  owner.valid());

            check("Replacement descriptor remains open",
                  is_fd_open(replacement_fd));

            owner.reset();

            check("Reset without argument closes descriptor",
                  is_fd_closed(replacement_fd));

            owner.reset();

            check("Repeated reset remains safe",
                  !owner.valid() &&
                  owner.get() == -1);
        }

        // 8. Self move and same descriptor: 3 tests.

        {
            UniqueFd owner(open_test_fd());

            const int fd = owner.get();

            UniqueFd& alias = owner;

            owner = std::move(alias);

            check("Self move preserves ownership",
                  owner.get() == fd &&
                  owner.valid());

            check("Self move preserves open descriptor",
                  is_fd_open(fd));

            owner.reset(fd);

            check("Reset with same descriptor is safe",
                  owner.get() == fd &&
                  is_fd_open(fd));
        }

        // 9. Exception safety: 2 tests.

        {
            const int fd = open_test_fd();

            bool exception_caught = false;

            try {
                UniqueFd owner(fd);

                throw std::runtime_error(
                    "Simulated processing failure");
            }
            catch (const std::runtime_error&) {
                exception_caught = true;
            }

            check("Simulated exception was caught",
                  exception_caught);

            check("Exception unwinding closes descriptor",
                  is_fd_closed(fd));
        }

        // 10. Socket ownership: 3 tests.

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

            {
                UniqueFd first(descriptors[0]);

                UniqueFd second(descriptors[1]);

                check("RAII owners manage both sockets",
                      first.valid() &&
                      second.valid() &&
                      is_fd_open(first.get()) &&
                      is_fd_open(second.get()));
            }

            check("First socket automatically closed",
                  is_fd_closed(descriptors[0]));

            check("Second socket automatically closed",
                  is_fd_closed(descriptors[1]));
        }

        // 11. Repeated resource management: 1 test.

        {
            bool all_closed = true;

            for (int i = 0; i < 1000; ++i) {
                const int fd = open_test_fd();

                {
                    UniqueFd owner(fd);
                }

                if (!is_fd_closed(fd)) {
                    all_closed = false;

                    (void)close(fd);

                    break;
                }
            }

            check("1000 ownership cycles close descriptors",
                  all_closed);
        }
    }
    catch (const std::exception& exception) {
        ++failed;

        std::cerr << "[FATAL] "
                  << exception.what()
                  << '\n';
    }

    std::cout << "\n==============================\n";
    std::cout << "UniqueFd Tests\n";
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';
    std::cout << "Total:  " << passed + failed << '\n';
    std::cout << "==============================\n";

    return failed == 0 && passed == 40
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}
