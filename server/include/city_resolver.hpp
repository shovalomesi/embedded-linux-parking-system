/**
 * @file city_resolver.hpp
 * @brief Geographic city identification interface.
 *
 * Loads and validates city zones and resolves GPS
 * coordinates to configured parking areas.
 */

#ifndef PARKING_CITY_RESOLVER_HPP
#define PARKING_CITY_RESOLVER_HPP

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace parking
{

/**
 * @brief Geographic boundaries of a parking zone.
 */
struct CityZone
{
    std::uint32_t city_id;
    std::string city_name;

    double min_lat;
    double max_lat;
    double min_lon;
    double max_lon;
};

/**
 * @brief Loads geographic zones and identifies cities.
 */
class CityResolver
{
public:

    /**
     * @brief Load city zones from a CSV configuration file.
     *
     * @param file_path Path to the configuration file.
     * @param error_message Output description on failure.
     * @return true on success, false on failure.
     *
     * @note Existing zones remain unchanged on failure.
     */
    bool load(
        const std::string& file_path,
        std::string& error_message);

    /**
     * @brief Identify the city containing a GPS location.
     *
     * @param latitude GPS latitude.
     * @param longitude GPS longitude.
     * @return Matching city zone, or std::nullopt if not found.
     */
    std::optional<CityZone> resolve(
        double latitude,
        double longitude) const;

    /**
     * @brief Return the number of loaded city zones.
     * @return Number of configured zones.
     */
    std::size_t size() const noexcept;

private:

    /** Configured geographic parking zones. */
    std::vector<CityZone> zones_;

    /**
     * @brief Validate a geographic city zone.
     * @param zone City zone to validate.
     * @return true if the zone is valid.
     */
    static bool is_valid_zone(const CityZone& zone);

    /**
     * @brief Check whether two geographic zones overlap.
     * @param first First city zone.
     * @param second Second city zone.
     * @return true if the zones overlap.
     */
    static bool zones_overlap(
        const CityZone& first,
        const CityZone& second);
};

} // namespace parking

#endif // PARKING_CITY_RESOLVER_HPP
