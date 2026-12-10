#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Fonts/FreeMonoBold9pt7b.h>
#include <WiFi.h>
#include <Wire.h>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <esp_sleep.h>

#include "boards.hpp"
#include "forecast.hpp"
#include "laskakit_GDEM075F52.hpp"
#include "local_news.hpp"
#include "qrcode.h"
#include "sensor.hpp"
#include "weather_history.hpp"
#include "wifi_setup.hpp"

namespace {

using namespace LaskaKit::Epaper;
using namespace LaskaKit::ZivyObraz;
using StationTiming::secondsPerMinute;
using StationTiming::secondsUntil;

constexpr uint32_t networkRetrySeconds = 10 * 60;
constexpr uint32_t forecastMaxAgeSeconds = 24 * 60 * 60;
constexpr const char* sensorLabels[] = {"BME280", "SCD41", "STCC4", "SGP41"};
constexpr size_t sensorCount = sizeof(sensorLabels) / sizeof(sensorLabels[0]);
using DisplayValues = char[sensorCount][56];
constexpr uint8_t black = 0;
constexpr uint8_t white = 1;
constexpr uint8_t red = 2;
constexpr uint8_t yellow = 3;

const EPDBusSettings epdBusSettings = {
    PIN_EPD_SCL, PIN_EPD_SDA, PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_BUSY, PIN_EPD_RST,
};
GDEM075F52 display(epdBusSettings);

class DisplayGraphics : public Adafruit_GFX {
public:
    explicit DisplayGraphics(GDEM075F52& panel)
        : Adafruit_GFX(GDEM075F52::WIDTH, GDEM075F52::HEIGHT), panel(panel)
    {}

    void drawPixel(int16_t x, int16_t y, uint16_t color) override
    {
        if (x >= 0 && x < width() && y >= 0 && y < height()) {
            panel.drawPixel(x, y, color);
        }
    }

    void printCzech(int x, int y, const char* text, uint8_t size, uint16_t color)
    {
        while (*text) {
            const auto first = static_cast<uint8_t>(*text++);
            char32_t letter = first;
            if ((first & 0xE0) == 0xC0 && *text) {
                letter = ((first & 0x1F) << 6) | (*text++ & 0x3F);
            } else if ((first & 0xF0) == 0xE0 && *text && text[1]) {
                letter = ((first & 0x0F) << 12) | ((text[0] & 0x3F) << 6) | (text[1] & 0x3F);
                text += 2;
            }

            enum Accent { none, acute, caron, ring, apostrophe };
            static constexpr char32_t accented[] = U"ÁÉÍÓÚÝáéíóúýČĎĚŇŘŠŤŽčěňřšťžŮůď";
            static constexpr char baseLetters[] = "AEIOUYaeiouyCDENRSTZcenrstzUud";
            static_assert(std::size(accented) == std::size(baseLetters));
            const auto* match = std::find(std::begin(accented), std::end(accented) - 1, letter);
            Accent accent = none;
            char base = letter < 128 ? static_cast<char>(letter) : '?';
            if (match != std::end(accented) - 1) {
                const auto index = match - accented;
                base = baseLetters[index];
                accent = index < 12 ? acute : caron;
                if (letter == U'Ů' || letter == U'ů') accent = ring;
                if (letter == U'ď' || letter == U'ť') accent = apostrophe;
            } else if (letter == U'’') {
                base = '\'';
            } else if (letter == U'—' || letter == U'–') {
                base = '-';
            } else if (letter == U'„' || letter == U'“' || letter == U'”') {
                base = '"';
            } else if (letter == U' ') {
                base = ' ';
            }
            if (letter == U'°') {
                drawCircle(x + 2 * size, y + size, size, color);
            } else if (letter == U'í') {
                fillRect(x + 2 * size, y + 2 * size, size, 5 * size, color);
                fillRect(x + size, y + 6 * size, 3 * size, size, color);
            } else {
                drawChar(x, y, base, color, color, size);
            }

            const auto mark = [&](int dx, int dy) {
                fillRect(x + dx * size, y + dy * size, size, size, color);
            };
            if (accent == acute) {
                mark(2, -1);
                mark(3, -2);
            } else if (accent == caron) {
                mark(1, -2);
                mark(2, -1);
                mark(3, -2);
            } else if (accent == ring) {
                mark(2, -1);
                mark(1, -2);
                mark(3, -2);
                mark(2, -3);
            } else if (accent == apostrophe) {
                mark(4, -2);
                mark(3, -1);
            }
            x += 6 * size;
        }
    }

private:
    GDEM075F52& panel;
};

DisplayGraphics screen(display);
WifiSetup::Settings settings;
bool displayReady = false;
uint32_t cycleStart = 0;

RTC_DATA_ATTR WeatherHistory::History history{};
RTC_DATA_ATTR uint64_t cycleMillis = 0;
RTC_DATA_ATTR SensorReading latestReading{};
RTC_DATA_ATTR uint32_t lastMeasurement = 0;
RTC_DATA_ATTR uint32_t lastDisplayRefresh = 0;
RTC_DATA_ATTR bool displayNeedsRefresh = true;
RTC_DATA_ATTR uint32_t lastNetworkCheck = 0;
RTC_DATA_ATTR bool portalOffered = false;
RTC_DATA_ATTR bool internetAvailable = false;
RTC_DATA_ATTR LocalNews::Edition news{};
RTC_DATA_ATTR bool forecastReady = false;
RTC_DATA_ATTR uint32_t forecastSeconds = 0;
RTC_DATA_ATTR Forecast::Day forecastDays[Forecast::dayCount]{};

uint32_t stationSeconds()
{
    return static_cast<uint32_t>((cycleMillis + (millis() - cycleStart)) / 1000);
}

uint32_t forecastWait(uint32_t now)
{
    return forecastReady ? secondsUntil(now, forecastSeconds, settings.intervals.forecastMinutes * secondsPerMinute) : 0;
}

uint32_t networkWait(uint32_t now)
{
    const uint32_t retry = secondsUntil(now, lastNetworkCheck, networkRetrySeconds);
    if (!internetAvailable) return retry;
    if (!settings.location) {
        return secondsUntil(now, lastNetworkCheck, settings.intervals.forecastMinutes * secondsPerMinute);
    }
    return std::max(forecastWait(now), retry);
}

bool initializeDisplay()
{
    if (!displayReady) {
        EPDBus::Begin(epdBusSettings);
        displayReady = display.init();
    }
    return displayReady;
}

void showWifiPortal(const char* ssid, const char* password, const char* address);

bool downloadOnlineData()
{
    if (!Forecast::syncClock()) return false;
    bool reachable = false;
    if (settings.location && forecastWait(stationSeconds()) == 0) {
        if (Forecast::fetch(settings.location.latitude / LocationPicker::coordinateScale,
                settings.location.longitude / LocationPicker::coordinateScale, forecastDays, reachable)) {
            forecastReady = true;
            forecastSeconds = stationSeconds();
            displayNeedsRefresh = true;
        }
    }
    LocalNews::fetch(news, reachable);
    return reachable;
}

void updateOnline(bool forcePortal)
{
    const auto connect = [&](bool force) {
        const auto previousPlace = settings.location;
        const bool connected = WifiSetup::connect(force, portalOffered, settings, showWifiPortal);
        if (!(settings.location == previousPlace)) {
            forecastReady = false;
            displayNeedsRefresh = true;
        }
        return connected && downloadOnlineData();
    };
    bool reachable = connect(forcePortal);
    if (!reachable && !portalOffered) {
        reachable = connect(true);
    }
    if (reachable && settings.location) portalOffered = false;
    if (reachable != internetAvailable) displayNeedsRefresh = true;
    internetAvailable = reachable;
    WiFi.mode(WIFI_OFF);
    lastNetworkCheck = stationSeconds();
}

void recordClimate(const SensorReading& reading, uint32_t now)
{
    const struct {
        SensorMask sensor;
        double temperature;
        double humidity;
    } candidates[] = {
        {MASK_BME280, reading.bme.temperature, reading.bme.humidity},
        {MASK_SHT4x, reading.sht.temperature, reading.sht.humidity},
        {MASK_SCD4x, reading.scd.temperature, reading.scd.humidity},
        {MASK_STCC4, reading.stcc4.temperature, reading.stcc4.humidity},
    };
    for (const auto& candidate : candidates) {
        if ((reading.mask & candidate.sensor) && std::isfinite(candidate.temperature)
            && candidate.temperature >= -100 && candidate.temperature <= 150
            && std::isfinite(candidate.humidity) && candidate.humidity >= 0 && candidate.humidity <= 100) {
            history.record({now, static_cast<int16_t>(std::lround(candidate.temperature * 10)),
                static_cast<int16_t>(std::lround(candidate.humidity * 10))}, candidate.sensor);
            return;
        }
    }
    history.record({now, WeatherHistory::missing, WeatherHistory::missing}, MASK_NONE);
}

void formatReadings(const SensorReading& reading, DisplayValues& values)
{
    if (reading.mask & MASK_BME280) {
        snprintf(values[0], sizeof(values[0]), "%.1f C   %.1f %%   %.1f hPa",
            reading.bme.temperature, reading.bme.humidity, reading.bme.pressure);
    }
    if (reading.mask & MASK_SCD4x) {
        snprintf(values[1], sizeof(values[1]), "%.1f C   %.1f %%   %.0f ppm CO2",
            reading.scd.temperature, reading.scd.humidity, reading.scd.co2);
    }
    if (reading.mask & MASK_STCC4) {
        snprintf(values[2], sizeof(values[2]), "%.1f C   %.1f %%   %.0f ppm CO2",
            reading.stcc4.temperature, reading.stcc4.humidity, reading.stcc4.co2);
    }
    if (reading.mask & MASK_SGP41) {
        snprintf(values[3], sizeof(values[3]), "VOC %u   NOx %u",
            static_cast<unsigned>(reading.sgp41.voc), static_cast<unsigned>(reading.sgp41.nox));
    }
}

constexpr int headerHeight = 54;
constexpr int graphCardTop = headerHeight + 16;
constexpr int forecastLeft = 600;
constexpr int newsTop = 352;
constexpr int graphCardWidth = 270;
constexpr int graphGap = 12;

void showGraph(const char* label, int cardLeft, int cardBottom, int16_t WeatherHistory::Sample::* field,
    uint32_t now, uint32_t windowHours)
{
    constexpr int top = graphCardTop + 61;
    const int bottom = cardBottom - 30;
    constexpr int width = graphCardWidth - 72;
    constexpr int axisCharacterWidth = 11;
    const int left = cardLeft + 60;
    const int right = left + width;
    const bool temperature = field == &WeatherHistory::Sample::temperature;
    const uint8_t accent = temperature ? red : black;
    const uint32_t window = windowHours * WeatherHistory::secondsPerHour;

    screen.drawRoundRect(cardLeft, graphCardTop, graphCardWidth, cardBottom - graphCardTop, 12, black);
    screen.fillRoundRect(cardLeft + 16, graphCardTop + 9, 60, 4, 2, temperature ? red : yellow);
    screen.printCzech(cardLeft + 16, graphCardTop + 25, label, 2, black);
    const auto* latest = history.count ? &history.at(history.count - 1) : nullptr;
    const int value = latest && now - latest->seconds <= window ? latest->*field : WeatherHistory::missing;
    const char* unit = temperature ? "°C" : "%";
    char valueText[24];
    if (value != WeatherHistory::missing) {
        snprintf(valueText, sizeof(valueText), "%.1f %s", value / 10.0, unit);
    } else {
        snprintf(valueText, sizeof(valueText), "— %s", unit);
    }
    screen.printCzech(cardLeft + 156, graphCardTop + 25, valueText, 2, black);

    screen.drawFastVLine(left, top, bottom - top + 1, black);
    screen.drawFastHLine(left, bottom, width + 1, black);
    const int timeBaseline = bottom + 22;
    screen.setFont(&FreeMonoBold9pt7b);
    screen.setTextSize(1);
    screen.setCursor(left, timeBaseline);
    screen.printf("-%u h", static_cast<unsigned>(windowHours));
    screen.setCursor(right - 3 * axisCharacterWidth, timeBaseline);
    screen.print("ted");
    // The font contains ASCII glyphs, so add the caron to the last letter.
    screen.drawLine(right - 1, timeBaseline - 13, right - 3, timeBaseline - 11, black);
    screen.setFont();

    int low = INT16_MAX;
    int high = INT16_MIN;
    for (size_t i = 0; i < history.count; ++i) {
        const auto& sample = history.at(i);
        const int value = sample.*field;
        if (now - sample.seconds <= window && value != WeatherHistory::missing) {
            low = std::min(low, value);
            high = std::max(high, value);
        }
    }
    if (low > high) {
        screen.printCzech(left + 8, (top + bottom) / 2 - 8, "Čekám na měření", 2, black);
        return;
    }
    if (!temperature) {
        low = 0;
        high = 1000;
    } else {
        low = static_cast<int>(std::floor(low / 10.0)) * 10 - 10;
        high = static_cast<int>(std::ceil(high / 10.0)) * 10 + 10;
    }
    const auto drawScaleLabel = [&](int y, int value) {
        char text[8];
        const int chars = snprintf(text, sizeof(text), "%d", value / 10);
        screen.setCursor(left - 8 - chars * axisCharacterWidth, y);
        screen.print(text);
    };
    screen.setFont(&FreeMonoBold9pt7b);
    drawScaleLabel(top + 11, high);
    drawScaleLabel(bottom - 2, low);
    screen.setFont();

    int previousX = -1;
    int previousY = 0;
    for (size_t i = 0; i < history.count; ++i) {
        const auto& sample = history.at(i);
        const uint32_t ageSeconds = now - sample.seconds;
        const int value = sample.*field;
        if (ageSeconds > window || value == WeatherHistory::missing) {
            previousX = -1;
            continue;
        }
        const int x = right - 2 - static_cast<int>(ageSeconds * (width - 4) / window);
        const int y = bottom - 2 - (value - low) * (bottom - top - 4) / (high - low);
        if (previousX >= 0) {
            screen.drawLine(previousX, previousY, x, y, accent);
            for (const int offset : {-1, 1}) {
                screen.drawLine(previousX + offset, previousY, x + offset, y, accent);
                screen.drawLine(previousX, previousY + offset, x, y + offset, accent);
            }
        }
        screen.fillCircle(x, y, 2, accent);
        previousX = x;
        previousY = y;
    }
}

const char* weatherLabel(uint8_t code)
{
    if (code == 0) return "Jasno";
    if (code <= 2) return "Polojasno";
    if (code == 3) return "Zataženo";
    if (code == 45 || code == 48) return "Mlha";
    if (code >= 51 && code <= 57) return "Mrholení";
    if (code >= 61 && code <= 67) return "Déšť";
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return "Sníh";
    if (code >= 80 && code <= 82) return "Přeháňky";
    if (code >= 95) return "Bouřky";
    return "Počasí";
}

void showForecast()
{
    constexpr int x = forecastLeft + 12;
    screen.drawFastVLine(forecastLeft, graphCardTop, newsTop - graphCardTop - 8, black);
    screen.printCzech(x, graphCardTop + 4, "Předpověď", 2, black);
    if (!forecastReady) {
        screen.printCzech(x, graphCardTop + 48, settings.location ? "Data nedostupná" : "Vyber město", 1, black);
        return;
    }
    screen.printCzech(x, graphCardTop + 23, "open-meteo.com", 1, black);

    for (size_t i = 0; i < Forecast::dayCount; ++i) {
        const auto& day = forecastDays[i];
        const int y = graphCardTop + 42 + static_cast<int>(i) * 70;
        screen.drawRoundRect(x, y, 164, 64, 8, black);
        char line[48];
        snprintf(line, sizeof(line), "%02u.%02u.  %s", static_cast<unsigned>(day.day),
            static_cast<unsigned>(day.month), weatherLabel(day.code));
        screen.printCzech(x + 10, y + 9, line, 1, black);
        snprintf(line, sizeof(line), "%d/%d °C", day.minimum, day.maximum);
        screen.printCzech(x + 10, y + 23, line, 2, black);
        if (day.rainChance == Forecast::unknownRainChance) {
            screen.printCzech(x + 10, y + 47, "Srážky —", 1, black);
        } else {
            snprintf(line, sizeof(line), "Srážky %u %%", static_cast<unsigned>(day.rainChance));
            screen.printCzech(x + 10, y + 47, line, 1, black);
        }
        const int iconX = x + 143;
        const int iconY = y + 49;
        if (day.code <= 2) {
            screen.fillCircle(iconX, iconY, 8, yellow);
            screen.drawCircle(iconX, iconY, 8, black);
        }
        if (day.code != 0) {
            screen.fillRoundRect(iconX - 7, iconY + 1, 21, 8, 4, white);
            screen.drawRoundRect(iconX - 7, iconY + 1, 21, 8, 4, black);
        }
    }
}

int batteryPercentFromVoltage(int millivolts)
{
    // Approximate open-circuit discharge curve for a single 3.7 V LiPo cell.
    constexpr struct { int millivolts; int percent; } points[] = {
        {3300, 0}, {3700, 10}, {3740, 20}, {3800, 50}, {3910, 70}, {4080, 90}, {4200, 100},
    };
    if (millivolts < 2500 || millivolts > 4400) return -1;
    if (millivolts <= points[0].millivolts) return 0;
    for (size_t i = 1; i < std::size(points); ++i) {
        const auto& low = points[i - 1];
        const auto& high = points[i];
        if (millivolts <= high.millivolts) {
            const int span = high.millivolts - low.millivolts;
            return low.percent + ((millivolts - low.millivolts) * (high.percent - low.percent) + span / 2) / span;
        }
    }
    return 100;
}

int readBatteryPercent()
{
    pinMode(PIN_VBAT, INPUT);
    analogSetPinAttenuation(PIN_VBAT, ADC_11db);
    constexpr int samples = 8;
    uint32_t sum = 0;
    for (int i = 0; i < samples; ++i) {
        sum += analogReadMilliVolts(PIN_VBAT);
    }
    return batteryPercentFromVoltage(std::lround(sum * VBAT_DIVIDER_RATIO / samples));
}

void showHeader()
{
    constexpr int margin = 24;
    constexpr int textOffsetY = 5;
    constexpr int batteryTextSize = 3;
    constexpr int batteryIconWidth = 34;
    constexpr int batteryIconY = (headerHeight - 20) / 2 + textOffsetY;
    const int right = screen.width() - margin;
    const int iconX = right - 5 * 6 * batteryTextSize - batteryIconWidth - 14;
    screen.fillRect(0, 0, screen.width(), headerHeight, black);
    screen.fillRect(0, headerHeight, screen.width(), 4, red);

    const char* title = LocationPicker::name(settings.location);
    if (!title || !*title) title = "Vyber město";
    int titleCharacters = 0;
    bool titleHasAccents = false;
    for (const auto* byte = reinterpret_cast<const uint8_t*>(title); *byte; ++byte) {
        if ((*byte & 0xC0) != 0x80) ++titleCharacters;
        titleHasAccents |= *byte >= 0x80;
    }
    const int titleMaxWidth = 2 * (iconX - 16) - screen.width();
    const int titleSize = std::clamp(titleMaxWidth / (6 * titleCharacters), 1, 4);
    const int titleTop = (headerHeight - 8 * titleSize) / 2 + (titleHasAccents ? titleSize : 0) + textOffsetY;
    screen.printCzech(margin, titleTop, title, titleSize, white);

    const int battery = readBatteryPercent();
    char text[8];
    const int characters = battery < 0 ? snprintf(text, sizeof(text), "-- %%")
        : snprintf(text, sizeof(text), "%d %%", battery);
    screen.drawRect(iconX, batteryIconY, batteryIconWidth, 20, white);
    screen.fillRect(iconX + batteryIconWidth, batteryIconY + 6, 4, 8, white);
    if (battery > 0) {
        screen.fillRect(iconX + 3, batteryIconY + 3, (battery * (batteryIconWidth - 6) + 99) / 100, 14, white);
    }
    screen.printCzech(right - characters * 6 * batteryTextSize, (headerHeight - 8 * batteryTextSize) / 2 + textOffsetY,
        text, batteryTextSize, white);
}

void showReadings(const DisplayValues& values, uint32_t now)
{
    constexpr int margin = 24;
    constexpr int sensorRowHeight = 12;
    const int visibleSensors = std::count_if(std::begin(values), std::end(values),
        [](const auto& value) { return value[0] != '\0'; });
    const int sensorRows = (visibleSensors + 1) / 2;
    const int cardBottom = newsTop - 8 - sensorRows * sensorRowHeight;
    constexpr uint32_t hour = WeatherHistory::secondsPerHour;
    const uint32_t historyAge = history.count ? now - history.at(0).seconds : 0;
    const uint32_t visibleAge = std::min(historyAge, settings.historyHours * hour);
    const uint32_t windowHours = std::max(WeatherHistory::minimumHours, (visibleAge + hour - 1) / hour);

    screen.setTextColor(black);
    showGraph("Teplota", margin, cardBottom, &WeatherHistory::Sample::temperature, now, windowHours);
    showGraph("Vlhkost", margin + graphCardWidth + graphGap, cardBottom, &WeatherHistory::Sample::humidity, now, windowHours);
    screen.setTextSize(1);

    int displayedSensors = 0;
    for (size_t i = 0; i < sensorCount; ++i) {
        if (values[i][0] == '\0') {
            continue;
        }
        screen.setCursor(margin + (displayedSensors % 2) * (graphCardWidth + graphGap),
            cardBottom + 5 + (displayedSensors / 2) * sensorRowHeight);
        screen.printf("%s   %.35s", sensorLabels[i], values[i]);
        ++displayedSensors;
    }
}

void showHeadline(const char* title, int y)
{
    constexpr int columns = 54;
    for (int line = 0; line < 2 && *title; ++line) {
        const char* end = title;
        const char* lastSpace = nullptr;
        const int limit = line == 0 ? columns : columns - 3;
        for (int count = 0; *end && count < limit; ++count) {
            if (*end == ' ') lastSpace = end;
            ++end;
            while ((static_cast<uint8_t>(*end) & 0xC0) == 0x80) ++end;
        }
        if (*end && lastSpace && lastSpace != title) end = lastSpace;
        char text[columns * 4 + 4];
        snprintf(text, sizeof(text), "%.*s%s", static_cast<int>(end - title), title,
            line == 1 && *end ? "..." : "");
        screen.printCzech(106, y + line * 18, text, 2, black);
        title = end;
        while (*title == ' ') ++title;
    }
}

void showNews()
{
    screen.printCzech(24, newsTop + 12, "Zprávy z Pardubic", 2, black);
    screen.printCzech(704, newsTop + 15, "pardubice.eu", 1, black);
    if (news.count == 0) {
        screen.printCzech(24, newsTop + 44, "Aktuality teď nejsou dostupné.", 2, black);
        return;
    }
    for (size_t i = 0; i < news.count; ++i) {
        const auto& headline = news.headlines[i];
        const int y = newsTop + 42 + static_cast<int>(i) * 40;
        char date[12];
        snprintf(date, sizeof(date), "%02u.%02u.", static_cast<unsigned>(headline.day), static_cast<unsigned>(headline.month));
        screen.printCzech(24, y, date, 2, black);
        showHeadline(headline.title, y);
    }
}

void showWifiHelp(const char* ssid, const char* password, const char* address, bool portalActive)
{
    screen.printCzech(24, newsTop + 12, portalActive ? "Nastavení Wi-Fi" : "Bez internetu", 2, black);
    screen.printCzech(24, newsTop + 38, portalActive ? "Připoj se do 2 min. Pak máš 10 min na nastavení."
        : "Pro otevření nastavení stanici vypni a zapni.", 2, black);
    char line[64];
    snprintf(line, sizeof(line), "Síť %s   Heslo %s", ssid, password);
    screen.printCzech(24, newsTop + 60, line, 2, black);
    snprintf(line, sizeof(line), "Otevři http://%s a vyber Configure WiFi.", address);
    screen.printCzech(24, newsTop + 82, line, 2, black);
    screen.printCzech(24, newsTop + 106, "V portálu nastav Wi-Fi, město, intervaly a historii.", 2, black);

    if (portalActive) {
        constexpr int version = 4;
        constexpr int dimension = 4 * version + 17;
        uint8_t modules[(dimension * dimension + 7) / 8];
        QRCode qr;
        char wifiQr[80];
        snprintf(wifiQr, sizeof(wifiQr), "WIFI:T:WPA;S:%s;P:%s;;", ssid, password);
        if (qrcode_initText(&qr, modules, version, ECC_MEDIUM, wifiQr) == 0) {
            for (int y = 0; y < qr.size; ++y) {
                for (int x = 0; x < qr.size; ++x) {
                    if (qrcode_getModule(&qr, x, y)) screen.fillRect(706 + x * 2, newsTop + 51 + y * 2, 2, 2, black);
                }
            }
        }
    }
}

void drawDashboard(uint32_t now)
{
    DisplayValues values{};
    formatReadings(latestReading, values);
    screen.setTextWrap(false);
    screen.fillScreen(white);
    showHeader();
    showReadings(values, now);
    showForecast();
    screen.drawFastHLine(24, newsTop, 752, black);
}

void showWifiPortal(const char* ssid, const char* password, const char* address)
{
    displayNeedsRefresh = true;
    if (!initializeDisplay()) return;
    drawDashboard(stationSeconds());
    showWifiHelp(ssid, password, address, true);
    EPDBus::UseSleep(false);
    display.fullUpdate();
    EPDBus::UseSleep(true);
}

} // namespace

void setup()
{
    cycleStart = millis();
    const bool timerWake = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER;
    if (!timerWake) {
        history.clear();
        cycleMillis = 0;
        lastDisplayRefresh = 0;
        displayNeedsRefresh = true;
        lastNetworkCheck = 0;
        portalOffered = false;
        internetAvailable = false;
        news = {};
        forecastReady = false;
    }
    Serial.begin(115200);
    pinMode(PIN_PWR, OUTPUT);
    digitalWrite(PIN_PWR, HIGH);
    pinMode(PIN_BUTTON, INPUT_PULLUP);
    const bool setupWifi = digitalRead(PIN_BUTTON) == LOW;
    settings = WifiSetup::readSettings();

    // Keep measurements on a relative clock, independent of the NTP time used for HTTPS.
    const uint32_t wakeTime = stationSeconds();
    if (!timerWake || secondsUntil(wakeTime, lastMeasurement, settings.intervals.sensorMinutes * secondsPerMinute) == 0) {
        lastMeasurement = wakeTime;
        latestReading = {};
        if (Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL)) {
            latestReading = readSensors();
            Wire.end();
        } else {
            log_e("Could not start I2C.");
        }
        recordClimate(latestReading, stationSeconds());
    }
    if (!timerWake || setupWifi || networkWait(stationSeconds()) == 0) {
        updateOnline(!timerWake || setupWifi);
    }
    const uint32_t now = stationSeconds();
    if (forecastReady && secondsUntil(now, forecastSeconds, forecastMaxAgeSeconds) == 0) {
        forecastReady = false;
        displayNeedsRefresh = true;
    }

    if (displayNeedsRefresh || secondsUntil(now, lastDisplayRefresh, settings.intervals.displayMinutes * secondsPerMinute) == 0) {
        lastDisplayRefresh = now;
        displayNeedsRefresh = false;
        if (initializeDisplay()) {
            drawDashboard(now);
            if (internetAvailable) {
                showNews();
            } else {
                WifiSetup::PortalSsid ssid;
                WifiSetup::portalSsid(ssid);
                showWifiHelp(ssid, WifiSetup::portalPassword, WifiSetup::portalAddress, false);
            }
            display.fullUpdate();
        } else {
            log_e("Could not initialize the display.");
        }
    }

    digitalWrite(PIN_PWR, LOW);
    const uint64_t awakeUntilMs = cycleMillis + (millis() - cycleStart);
    const auto sleepStart = static_cast<uint32_t>(awakeUntilMs / 1000);
    uint32_t wait = std::min({
        secondsUntil(sleepStart, lastMeasurement, settings.intervals.sensorMinutes * secondsPerMinute),
        secondsUntil(sleepStart, lastDisplayRefresh, settings.intervals.displayMinutes * secondsPerMinute),
        networkWait(sleepStart),
    });
    if (forecastReady) {
        wait = std::min(wait, secondsUntil(sleepStart, forecastSeconds, forecastMaxAgeSeconds));
    }
    const uint64_t sleepMs = std::max<uint32_t>(1, wait) * 1000ULL - awakeUntilMs % 1000;
    cycleMillis = awakeUntilMs + sleepMs;
    esp_sleep_enable_timer_wakeup(sleepMs * 1000ULL);
    esp_deep_sleep_start();
}

void loop() {}
