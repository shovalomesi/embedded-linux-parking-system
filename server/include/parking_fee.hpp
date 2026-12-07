/**
 * @file parking_fee.hpp
 * @brief Parking fee calculation interface.
 *
 * Calculates parking fees using integer arithmetic
 * to avoid floating-point monetary precision errors.
 */

#ifndef PARKING_FEE_HPP
#define PARKING_FEE_HPP

#include <cstdint>
#include <optional>

namespace parking
{

/**
 * @brief Calculate a parking fee in agorot.
 *
 * The fee is calculated proportionally to the
 * parking duration in seconds and rounded to
 * the nearest agora.
 *
 * @param duration_seconds Parking duration in seconds.
 * @param hourly_rate_agorot Hourly rate in agorot.
 *
 * @return Calculated fee in agorot, or std::nullopt
 *         if the calculation would overflow.
 *
 * @note A zero duration or zero hourly rate
 *       produces a zero fee.
 *
 * @note This function does not perform any I/O
 *       or modify external state.
 */
std::optional<std::uint64_t> calculate_parking_fee(
    std::uint64_t duration_seconds,
    std::uint32_t hourly_rate_agorot) noexcept;

} // namespace parking

#endif // PARKING_FEE_HPP