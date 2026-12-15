
/**
 * @file unique_fd.hpp
 * @brief RAII wrapper for POSIX file descriptors.
 */

#ifndef PARKING_UNIQUE_FD_HPP
#define PARKING_UNIQUE_FD_HPP

#include <unistd.h>

namespace parking {

/**
 * @brief Provides exclusive ownership of a file descriptor.
 *
 * @details Automatically closes the owned descriptor when
 *          destroyed. Ownership can be transferred using
 *          move operations or release().
 *
 * @note This class is intended for Linux/POSIX resources.
 */
class UniqueFd {
public:

    /**
     * @brief Constructs an empty descriptor owner.
     */
    UniqueFd() noexcept = default;

    /**
     * @brief Takes ownership of a file descriptor.
     *
     * @param fd Descriptor to own, or -1 if invalid.
     */
    explicit UniqueFd(int fd) noexcept
        : fd_(fd >= 0 ? fd : -1)
    {
    }

    /**
     * @brief Closes the owned descriptor.
     */
    ~UniqueFd() noexcept
    {
        reset();
    }

    // Exclusive ownership: copying is not allowed.

    UniqueFd(const UniqueFd&) = delete;

    UniqueFd& operator=(const UniqueFd&) = delete;

    /**
     * @brief Transfers ownership from another object.
     *
     * @param other Descriptor owner to move from.
     */
    UniqueFd(UniqueFd&& other) noexcept
        : fd_(other.release())
    {
    }

    /**
     * @brief Replaces ownership using a move operation.
     *
     * @param other Descriptor owner to move from.
     * @return Reference to this object.
     */
    UniqueFd& operator=(UniqueFd&& other) noexcept
    {
        if (this != &other) {
            reset(other.release());
        }

        return *this;
    }

    /**
     * @brief Returns the currently owned descriptor.
     *
     * @return File descriptor, or -1 if empty.
     *
     * @note Ownership is not transferred.
     */
    int get() const noexcept
    {
        return fd_;
    }

    /**
     * @brief Checks whether a descriptor is owned.
     *
     * @return true if the stored descriptor is non-negative.
     */
    bool valid() const noexcept
    {
        return fd_ >= 0;
    }

    /**
     * @brief Releases ownership without closing the descriptor.
     *
     * @return Previously owned descriptor, or -1 if empty.
     *
     * @note The caller becomes responsible for closing it.
     */
    int release() noexcept
    {
        const int old_fd = fd_;

        fd_ = -1;

        return old_fd;
    }

    /**
     * @brief Closes the current descriptor and adopts another.
     *
     * @param new_fd New descriptor, or -1 to clear ownership.
     */
    void reset(int new_fd = -1) noexcept
    {
        if (new_fd < 0) {
            new_fd = -1;
        }

        if (fd_ == new_fd) {
            return;
        }

        const int old_fd = fd_;

        fd_ = new_fd;

        if (old_fd >= 0) {
            // Do not retry close() on Linux.
            (void)close(old_fd);
        }
    }

private:

    int fd_ = -1;
};

} // namespace parking

#endif // PARKING_UNIQUE_FD_HPP
