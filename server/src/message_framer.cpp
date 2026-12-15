
/**
 * @file message_framer.cpp
 * @brief Implementation of bounded TCP message framing.
 */

#include "message_framer.hpp"

namespace parking {

FrameStatus MessageFramer::push_byte(char byte) noexcept
{
    // Invalidate the previously completed message.
    if (message_ready_) {
        size_ = 0;
        message_ready_ = false;
    }

    // Discard oversized messages until the next newline.
    if (discarding_) {
        if (byte == PARKING_MESSAGE_TERMINATOR) {
            discarding_ = false;
        }

        return FrameStatus::Incomplete;
    }

    // Reserve one byte for the message terminator.
    if (size_ == buffer_.size() - 1U &&
        byte != PARKING_MESSAGE_TERMINATOR) {

        size_ = 0;
        discarding_ = true;

        return FrameStatus::MessageTooLong;
    }

    // Store the received byte.
    buffer_[size_] = byte;
    ++size_;

    // A newline marks the end of a complete message.
    if (byte == PARKING_MESSAGE_TERMINATOR) {
        message_ready_ = true;

        return FrameStatus::MessageReady;
    }

    return FrameStatus::Incomplete;
}

std::string_view MessageFramer::message() const noexcept
{
    if (!message_ready_) {
        return {};
    }

    return std::string_view(buffer_.data(), size_);
}

std::size_t MessageFramer::buffered_size() const noexcept
{
    return size_;
}

bool MessageFramer::is_discarding() const noexcept
{
    return discarding_;
}

void MessageFramer::reset() noexcept
{
    size_ = 0;
    message_ready_ = false;
    discarding_ = false;
}

} // namespace parking
