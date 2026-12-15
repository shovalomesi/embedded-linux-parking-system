
/**
 * @file message_framer.hpp
 * @brief Extracts complete messages from a TCP byte stream.
 */

#ifndef PARKING_MESSAGE_FRAMER_HPP
#define PARKING_MESSAGE_FRAMER_HPP

#include "protocol.h"

#include <array>
#include <cstddef>
#include <string_view>

namespace parking {

/**
 * @brief Result of processing a single stream byte.
 */
enum class FrameStatus {
    Incomplete,
    MessageReady,
    MessageTooLong
};

/**
 * @brief Reconstructs newline-terminated protocol messages.
 *
 * @details Maintains a bounded internal buffer and discards
 *          oversized messages until the next newline.
 *
 * @note Each client connection must have its own instance.
 */
class MessageFramer {
public:

    /**
     * @brief Processes one byte from the incoming stream.
     *
     * @param byte Received byte.
     * @return Current framing result.
     *
     * @note A completed message includes its newline.
     */
    FrameStatus push_byte(char byte) noexcept;

    /**
     * @brief Returns the most recently completed message.
     *
     * @return View of the completed message, or an empty view
     *         if no completed message is available.
     *
     * @note The view is valid until the next push_byte()
     *       or reset() call, or destruction of this object.
     */
    std::string_view message() const noexcept;

    /**
     * @brief Returns the number of buffered bytes.
     *
     * @return Current number of stored bytes.
     */
    std::size_t buffered_size() const noexcept;

    /**
     * @brief Checks whether an oversized message is being discarded.
     *
     * @return true while waiting for the next newline.
     */
    bool is_discarding() const noexcept;

    /**
     * @brief Clears all framing state.
     *
     * @details Discards incomplete or completed messages
     *          and resets oversized-message handling.
     */
    void reset() noexcept;

private:

    std::array<char, PARKING_MAX_MESSAGE_LENGTH> buffer_ {};

    std::size_t size_ = 0;

    bool message_ready_ = false;

    bool discarding_ = false;
};

} // namespace parking

#endif // PARKING_MESSAGE_FRAMER_HPP
