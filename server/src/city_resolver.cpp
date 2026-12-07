/**
 * @file city_resolver.cpp
 * @brief Implementation of geographic city identification.
 */

#include "city_resolver.hpp"
#include "protocol.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <fstream>
#include <locale>
#include <sstream>
#include <utility>

namespace parking
{

namespace
{

/** Expected CSV header. */
constexpr const char* CSV_HEADER =
    "city_id,city_name,min_lat,max_lat,min_lon,max_lon";

/** Number of fields in each CSV row. */
constexpr std::size_t CSV_FIELD_COUNT = 6U;

/**
 * @brief Split a CSV row into exactly six fields.
 * @param line Input CSV row.
 * @param fields Output fields.
 * @return true if the field count is correct.
 */
bool split_csv(
    const std::string& line,
    std::array<std::string, CSV_FIELD_COUNT>& fields)
{
    std::size_t start = 0U;

    for (std::size_t i = 0U; i < fields.size(); ++i)
    {
        const auto end = line.find(',', start);

        if (i == fields.size() - 1U)
        {
            if (end != std::string::npos)
            {
                return false;
            }

            fields[i] = line.substr(start);
            return true;
        }

        if (end == std::string::npos)
        {
            return false;
        }

        fields[i] = line.substr(start, end - start);
        start = end + 1U;
    }

    return false;
}

/**
 * @brief Parse a positive 32-bit city identifier.
 * @param text Input identifier string.
 * @param value Output identifier.
 * @return true on successful conversion.
 */
bool parse_city_id(
    const std::string& text,
    std::uint32_t& value)
{
    std::uint32_t parsed = 0U;

    const auto result = std::from_chars(
        text.data(),
        text.data() + text.size(),
        parsed);

    if (result.ec != std::errc{} ||
        result.ptr != text.data() + text.size() ||
        parsed == 0U)
    {
        return false;
    }

    value = parsed;
    return true;
}

/**
 * @brief Parse a finite floating-point value.
 * @param text Input numeric string.
 * @param value Output numeric value.
 * @return true on successful conversion.
 */
bool parse_number(
    const std::string& text,
    double& value)
{
    std::istringstream stream(text);
    stream.imbue(std::locale::classic());

    double parsed = 0.0;

    stream >> std::noskipws >> parsed;

    if (stream.fail() ||
        !stream.eof() ||
        !std::isfinite(parsed))
    {
        return false;
    }

    value = parsed;
    return true;
}

/**
 * @brief Remove a trailing carriage return from a CSV row.
 * @param line CSV row to normalize.
 */
void normalize_line(std::string& line)
{
    if (!line.empty() && line.back() == '\r')
    {
        line.pop_back();
    }
}

} // anonymous namespace

bool CityResolver::is_valid_zone(const CityZone& zone)
{
    return zone.city_id != 0U &&
           !zone.city_name.empty() &&
           zone.city_name.find_first_not_of(" \t") !=
               std::string::npos &&
           std::isfinite(zone.min_lat) &&
           std::isfinite(zone.max_lat) &&
           std::isfinite(zone.min_lon) &&
           std::isfinite(zone.max_lon) &&
           zone.min_lat >= PARKING_MIN_LATITUDE &&
           zone.max_lat <= PARKING_MAX_LATITUDE &&
           zone.min_lon >= PARKING_MIN_LONGITUDE &&
           zone.max_lon <= PARKING_MAX_LONGITUDE &&
           zone.min_lat < zone.max_lat &&
           zone.min_lon < zone.max_lon;
}

bool CityResolver::zones_overlap(
    const CityZone& first,
    const CityZone& second)
{
    return first.min_lat <= second.max_lat &&
           first.max_lat >= second.min_lat &&
           first.min_lon <= second.max_lon &&
           first.max_lon >= second.min_lon;
}

bool CityResolver::load(
    const std::string& file_path,
    std::string& error_message)
{
    error_message.clear();

    std::ifstream file(file_path);

    if (!file.is_open())
    {
        error_message =
            "Cannot open city configuration: " + file_path;

        return false;
    }

    std::string line;
    std::size_t line_number = 1U;

    if (!std::getline(file, line))
    {
        error_message = "City configuration is empty";
        return false;
    }

    normalize_line(line);

    if (line != CSV_HEADER)
    {
        error_message = "Invalid city CSV header";
        return false;
    }

    /* Keep existing configuration until validation succeeds. */
    std::vector<CityZone> loaded_zones;

    while (std::getline(file, line))
    {
        ++line_number;

        normalize_line(line);

        if (line.empty())
        {
            continue;
        }

        std::array<std::string, CSV_FIELD_COUNT> fields;

        if (!split_csv(line, fields))
        {
            error_message =
                "Invalid CSV format at line " +
                std::to_string(line_number);

            return false;
        }

        CityZone zone{};

        zone.city_name = fields[1];

        if (!parse_city_id(fields[0], zone.city_id) ||
            !parse_number(fields[2], zone.min_lat) ||
            !parse_number(fields[3], zone.max_lat) ||
            !parse_number(fields[4], zone.min_lon) ||
            !parse_number(fields[5], zone.max_lon))
        {
            error_message =
                "Invalid numeric value at line " +
                std::to_string(line_number);

            return false;
        }

        if (!is_valid_zone(zone))
        {
            error_message =
                "Invalid city zone at line " +
                std::to_string(line_number);

            return false;
        }

        for (const auto& existing : loaded_zones)
        {
            if (existing.city_id == zone.city_id)
            {
                error_message =
                    "Duplicate city ID at line " +
                    std::to_string(line_number);

                return false;
            }

            if (existing.city_name == zone.city_name)
            {
                error_message =
                    "Duplicate city name at line " +
                    std::to_string(line_number);

                return false;
            }

            if (zones_overlap(existing, zone))
            {
                error_message =
                    "Overlapping city zones: " +
                    existing.city_name + " and " +
                    zone.city_name;

                return false;
            }
        }

        loaded_zones.push_back(std::move(zone));
    }

    if (file.bad() || (file.fail() && !file.eof()))
    {
        error_message =
            "Error reading city configuration";

        return false;
    }

    if (loaded_zones.empty())
    {
        error_message = "No city zones configured";
        return false;
    }

    zones_.swap(loaded_zones);

    return true;
}

std::optional<CityZone> CityResolver::resolve(
    double latitude,
    double longitude) const
{
    if (!std::isfinite(latitude) ||
        !std::isfinite(longitude) ||
        latitude < PARKING_MIN_LATITUDE ||
        latitude > PARKING_MAX_LATITUDE ||
        longitude < PARKING_MIN_LONGITUDE ||
        longitude > PARKING_MAX_LONGITUDE)
    {
        return std::nullopt;
    }

    for (const auto& zone : zones_)
    {
        if (latitude >= zone.min_lat &&
            latitude <= zone.max_lat &&
            longitude >= zone.min_lon &&
            longitude <= zone.max_lon)
        {
            return zone;
        }
    }

    return std::nullopt;
}

std::size_t CityResolver::size() const noexcept
{
    return zones_.size();
}

} // namespace parking
