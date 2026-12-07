/**
 * @file parking_fee.cpp
 * @brief Integer-based parking fee calculation.
 */

#include "parking_fee.hpp"
#include "protocol.h"

#include <limits>

namespace parking
{

std::optional<std::uint64_t> calculate_parking_fee(
    std::uint64_t duration_seconds,
    std::uint32_t hourly_rate_agorot) noexcept
{
    constexpr std::uint64_t seconds_per_hour =
        PARKING_SECONDS_PER_HOUR;

    constexpr std::uint64_t rounding_offset =
        seconds_per_hour / 2U;

    constexpr std::uint64_t max_value =
        std::numeric_limits<std::uint64_t>::max();

    const std::uint64_t rate = hourly_rate_agorot;

    /* Free parking or zero duration. */
    if (duration_seconds == 0U || rate == 0U)
    {
        return std::uint64_t{0U};
    }

    /* Split duration into complete hours and remaining seconds. */
    const std::uint64_t hours =
        duration_seconds / seconds_per_hour;

    const std::uint64_t remaining_seconds =
        duration_seconds % seconds_per_hour;

    /* Prevent overflow when calculating the complete hours. */
    if (hours > max_value / rate)
    {
        return std::nullopt;
    }

    const std::uint64_t whole_fee = hours * rate;

    /* Calculate and round the remaining fraction of an hour. */
    const std::uint64_t partial_fee =
        (remaining_seconds * rate + rounding_offset) /
        seconds_per_hour;

    /* Prevent overflow when combining both fees. */
    if (whole_fee > max_value - partial_fee)
    {
        return std::nullopt;
    }

    return whole_fee + partial_fee;
}

} // namespace parking