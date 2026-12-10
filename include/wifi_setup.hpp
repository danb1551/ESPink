#pragma once

#include "location_picker.hpp"
#include "station_timing.hpp"
#include "weather_history.hpp"

namespace WifiSetup {

using ShowPortal = void (*)(const char* ssid, const char* password, const char* address);
inline constexpr char portalPassword[] = "epaper-setup";
inline constexpr char portalAddress[] = "192.168.4.1";
using PortalSsid = char[sizeof("ESPink-FFFFFF")];
void portalSsid(PortalSsid& ssid);

struct Settings {
    LocationPicker::Location location{};
    StationTiming::Intervals intervals{};
    uint32_t historyHours = WeatherHistory::maximumHours;
};

Settings readSettings();
bool connect(bool forcePortal, bool& portalOffered, Settings& settings, ShowPortal show);

} // namespace WifiSetup
