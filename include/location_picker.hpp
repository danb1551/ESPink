#pragma once

#include <Arduino.h>
#include "city_catalog.hpp"

namespace LocationPicker {

struct Location {
    uint32_t cityId = 0;
    int32_t latitude = 0;
    int32_t longitude = 0;

    explicit operator bool() const { return latitude != 0; }
    bool operator==(const Location& other) const
    {
        return cityId == other.cityId && latitude == other.latitude && longitude == other.longitude;
    }
};

inline constexpr float coordinateScale = 100000.0f;
Location fromCity(const CityCatalog::City* city);
Location fromId(uint32_t id);
const char* name(const Location& location);
Location nearest(int32_t latitude, int32_t longitude);
bool insideCzechia(int32_t latitude, int32_t longitude);
Location parse(const String& city, const String& point);
String render(const Location& location);

} // namespace LocationPicker
