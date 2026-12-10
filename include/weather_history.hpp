#pragma once

#include <cstddef>
#include <cstdint>
#include "station_timing.hpp"

namespace WeatherHistory {

constexpr uint32_t minimumHours = 1;
constexpr uint32_t maximumHours = 24;
constexpr uint32_t secondsPerHour = 60 * 60;
constexpr uint32_t maxAgeSeconds = maximumHours * secondsPerHour;
constexpr size_t capacity = maxAgeSeconds
    / (StationTiming::minimumSensorMinutes * StationTiming::secondsPerMinute) + 1;
constexpr int16_t missing = INT16_MIN;

struct Sample {
    uint32_t seconds;
    int16_t temperature;
    int16_t humidity;
};

struct History {
    Sample samples[capacity];
    uint32_t lastValidSeconds;
    uint16_t next;
    uint16_t count;
    uint8_t source;

    const Sample& at(size_t index) const
    {
        return samples[(next + capacity - count + index) % capacity];
    }

    void clear()
    {
        next = 0;
        count = 0;
        source = 0;
        lastValidSeconds = 0;
    }

    void record(Sample sample, uint8_t sensor)
    {
        if (count && (sample.seconds < at(count - 1).seconds || (sensor && sensor != source))) {
            clear();
        }
        if (sensor) {
            source = sensor;
            lastValidSeconds = sample.seconds;
        } else if (count && sample.seconds - lastValidSeconds > maxAgeSeconds) {
            clear();
        }
        if (!source) {
            return;
        }

        samples[next] = sample;
        next = (next + 1) % capacity;
        if (count < capacity) {
            ++count;
        }
    }
};

} // namespace WeatherHistory
