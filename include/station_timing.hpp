#pragma once

#include <cstdint>

namespace StationTiming {

constexpr uint32_t secondsPerMinute = 60;
constexpr uint16_t minimumDisplayMinutes = 1;
constexpr uint16_t minimumSensorMinutes = 2;
constexpr uint16_t minimumForecastMinutes = 10;
constexpr uint16_t maximumMinutes = 24 * 60;

struct Intervals {
    uint32_t displayMinutes = 10;
    uint32_t sensorMinutes = 2;
    uint32_t forecastMinutes = 180;

    bool operator==(const Intervals& other) const
    {
        return displayMinutes == other.displayMinutes && sensorMinutes == other.sensorMinutes
            && forecastMinutes == other.forecastMinutes;
    }

    bool valid() const
    {
        return displayMinutes >= minimumDisplayMinutes && displayMinutes <= maximumMinutes
            && sensorMinutes >= minimumSensorMinutes && sensorMinutes <= maximumMinutes
            && forecastMinutes >= minimumForecastMinutes && forecastMinutes <= maximumMinutes;
    }
};

inline uint32_t secondsUntil(uint32_t now, uint32_t last, uint32_t period)
{
    const uint32_t elapsed = now - last;
    return elapsed < period ? period - elapsed : 0;
}

} // namespace StationTiming
