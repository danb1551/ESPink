#pragma once

#include <ArduinoJson.h>
#include <cstddef>
#include <cstdint>

namespace Forecast {

constexpr size_t dayCount = 3;
constexpr uint8_t unknownRainChance = 255;

struct Day {
    uint8_t day;
    uint8_t month;
    int8_t minimum;
    int8_t maximum;
    uint8_t code;
    uint8_t rainChance;
};

bool parseDays(JsonVariantConst json, Day (&days)[dayCount]);
void displayName(const char* name, char* result, size_t capacity);
bool syncClock();
bool fetch(float latitude, float longitude, Day (&days)[dayCount], bool& reachable);

} // namespace Forecast
