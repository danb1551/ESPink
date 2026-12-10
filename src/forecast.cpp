#include "forecast.hpp"

#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace {

bool downloadJson(const char* url, JsonDocument& json, bool& reachable)
{
    NetworkClientSecure tls;
    tls.useBuiltinCACertBundle();
    tls.setHandshakeTimeout(5);
    HTTPClient http;
    if (!http.begin(tls, url)) {
        return false;
    }
    http.useHTTP10(true);
    http.setConnectTimeout(3000);
    http.setTimeout(5000);
    http.addHeader("Accept-Encoding", "identity");
    const int status = http.GET();
    reachable |= status > 0;
    bool success = false;
    if (status == HTTP_CODE_OK && http.getSize() <= 4096) {
        const String body = http.getString();
        success = body.length() <= 4096
            && !deserializeJson(json, body, DeserializationOption::NestingLimit(8));
    }
    http.end();
    return success;
}

} // namespace

void Forecast::displayName(const char* name, char* result, size_t capacity)
{
    constexpr char accents[] = "áčďéěíňóřšťúůýžÁČĎÉĚÍŇÓŘŠŤÚŮÝŽäöüÄÖÜ";
    constexpr char ascii[] = "acdeeinorstuuyzACDEEINORSTUUYZaouAOU";
    static_assert(sizeof(accents) - 1 == 2 * (sizeof(ascii) - 1));
    size_t written = 0;
    for (const auto* byte = reinterpret_cast<const unsigned char*>(name); *byte && written + 1 < capacity; ++byte) {
        if (*byte >= 32 && *byte <= 126) {
            result[written++] = static_cast<char>(*byte);
        } else if (*byte >= 0xC2 && *byte <= 0xDF && byte[1]) {
            for (size_t i = 0; i + 1 < sizeof(accents) - 1; i += 2) {
                if (*byte == static_cast<unsigned char>(accents[i]) && byte[1] == static_cast<unsigned char>(accents[i + 1])) {
                    result[written++] = ascii[i / 2];
                    break;
                }
            }
            ++byte;
        }
    }
    if (capacity) {
        result[written] = '\0';
    }
}

bool Forecast::parseDays(JsonVariantConst json, Day (&days)[dayCount])
{
    const auto daily = json["daily"];
    Day result[dayCount]{};
    for (size_t i = 0; i < dayCount; ++i) {
        const size_t tomorrow = i + 1;
        const char* date = daily["time"][tomorrow] | "";
        const auto min = daily["temperature_2m_min"][tomorrow];
        const auto max = daily["temperature_2m_max"][tomorrow];
        const auto code = daily["weather_code"][tomorrow];
        const auto rain = daily["precipitation_probability_max"][tomorrow];
        unsigned month, day;
        if (std::strlen(date) != 10 || sscanf(date, "%*4u-%2u-%2u", &month, &day) != 2
            || month < 1 || month > 12 || day < 1 || day > 31
            || !min.is<float>() || !max.is<float>() || !code.is<uint8_t>()) {
            return false;
        }
        const float minimum = min.as<float>();
        const float maximum = max.as<float>();
        if (!std::isfinite(minimum) || !std::isfinite(maximum) || minimum < -100 || maximum > 100
            || minimum > maximum) {
            return false;
        }
        const uint8_t chance = rain.is<uint8_t>() && rain.as<uint8_t>() <= 100 ? rain.as<uint8_t>() : unknownRainChance;
        result[i] = {static_cast<uint8_t>(day), static_cast<uint8_t>(month), static_cast<int8_t>(std::lround(minimum)),
            static_cast<int8_t>(std::lround(maximum)), code.as<uint8_t>(), chance};
    }
    std::memcpy(days, result, sizeof(result));
    return true;
}

bool Forecast::syncClock()
{
    constexpr std::time_t earliestTlsTime = 1704067200;
    if (std::time(nullptr) < earliestTlsTime) {
        configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
        const unsigned long started = millis();
        while (std::time(nullptr) < earliestTlsTime && millis() - started < 6500) {
            delay(100);
        }
        if (std::time(nullptr) < earliestTlsTime) {
            return false;
        }
    }

    return true;
}

bool Forecast::fetch(float latitude, float longitude, Day (&days)[dayCount], bool& reachable)
{
    JsonDocument json;
    char url[250];
    snprintf(url, sizeof(url), "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
        "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max&timezone=auto&forecast_days=4",
        latitude, longitude);
    return downloadJson(url, json, reachable) && parseDays(json, days);
}
