#include "wifi_setup.hpp"
#include "forecast.hpp"
#include "pardubice_places.hpp"

#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <WiFiMulti.h>
#include <atomic>
#include <cstring>
#include <strings.h>
#include <esp_mac.h>
#include <esp_wifi.h>

namespace {

struct WifiProfile {
    char ssid[33];
    char password[65];
};

constexpr size_t networkCount = 5;
constexpr char storageNamespace[] = "weather-wifi";
constexpr char storageKey[] = "profiles";
constexpr char settingsKey[] = "station-config";
constexpr char locationKey[] = "forecast-place";
constexpr char cityKey[] = "forecast-id";
constexpr char historyField[] = "history_hours";
using Networks = WifiProfile[networkCount];

// Layout of station-config before the graph history setting was added.
struct SettingsWithoutHistory {
    LocationPicker::Location location;
    StationTiming::Intervals intervals;
};

struct IntervalField {
    const char* id;
    const char* label;
    uint32_t StationTiming::Intervals::* value;
    uint16_t minimum;
};

constexpr IntervalField intervalFields[] = {
    {"display_minutes", "Obnova displeje", &StationTiming::Intervals::displayMinutes, StationTiming::minimumDisplayMinutes},
    {"sensor_minutes", "Měření čidel", &StationTiming::Intervals::sensorMinutes, StationTiming::minimumSensorMinutes},
    {"forecast_minutes", "Stažení předpovědi", &StationTiming::Intervals::forecastMinutes, StationTiming::minimumForecastMinutes},
};

String renderNumber(const char* id, const char* label, uint32_t minimum, uint32_t maximum, uint32_t value)
{
    char input[235];
    snprintf(input, sizeof(input),
        "<p><label for='%s'>%s</label><input id='%s' name='%s' type='number' inputmode='numeric'"
        " min='%u' max='%u' step='1' value='%u' required></p>",
        id, label, id, id, static_cast<unsigned>(minimum), static_cast<unsigned>(maximum), static_cast<unsigned>(value));
    return input;
}

String renderIntervals(const StationTiming::Intervals& intervals)
{
    String html = "<fieldset><legend>Intervaly v minutách</legend>";
    for (const auto& field : intervalFields) {
        html += renderNumber(field.id, field.label, field.minimum, StationTiming::maximumMinutes, intervals.*(field.value));
    }
    html += "</fieldset>";
    return html;
}

bool readNumber(WiFiManager::WM_WebServer& server, const char* id, uint32_t minimum, uint32_t maximum, uint32_t& result)
{
    if (!server.hasArg(id)) {
        return true;
    }
    const String value = server.arg(id);
    if (value.isEmpty() || value.length() > 4 || std::strspn(value.c_str(), "0123456789") != value.length()) {
        return false;
    }
    const auto number = static_cast<uint32_t>(value.toInt());
    if (number < minimum || number > maximum) {
        return false;
    }
    result = number;
    return true;
}

bool readIntervals(WiFiManager::WM_WebServer& server, StationTiming::Intervals& intervals)
{
    for (const auto& field : intervalFields) {
        if (!readNumber(server, field.id, field.minimum, StationTiming::maximumMinutes, intervals.*(field.value))) {
            return false;
        }
    }
    return true;
}

class StationForm final : public WiFiManagerParameter {
public:
    explicit StationForm(const WifiSetup::Settings& settings)
        : WiFiManagerParameter(""), settings(settings)
    {}

    const char* getCustomHTML() const override
    {
        html = renderIntervals(settings.intervals);
        html += renderNumber(historyField, "Maximální délka historie grafů (hodiny)",
            WeatherHistory::minimumHours, WeatherHistory::maximumHours, settings.historyHours);
        html += "<p>Při změně jen polohy, intervalů nebo historie nech název a heslo Wi-Fi prázdné.</p>";
        html += LocationPicker::render(settings.location);
        return html.c_str();
    }

private:
    const WifiSetup::Settings& settings;
    mutable String html;
};

WifiProfile stationConfig()
{
    WifiProfile network{};
    wifi_config_t config{};
    if (esp_wifi_get_config(WIFI_IF_STA, &config) == ESP_OK) {
        std::memcpy(network.ssid, config.sta.ssid, sizeof(config.sta.ssid));
        std::memcpy(network.password, config.sta.password, sizeof(config.sta.password));
    }
    return network;
}

void readNetworks(Networks& networks)
{
    Preferences storage;
    if (storage.begin(storageNamespace, true) && storage.getBytesLength(storageKey) == sizeof(networks)) {
        storage.getBytes(storageKey, networks, sizeof(networks));
    }
    for (auto& network : networks) {
        network.ssid[sizeof(network.ssid) - 1] = '\0';
        network.password[sizeof(network.password) - 1] = '\0';
    }
}

void rememberNetwork(Networks& networks, const WifiProfile& network)
{
    if (!network.ssid[0]) {
        return;
    }
    size_t index = 0;
    while (index < networkCount - 1 && networks[index].ssid[0] && std::strcmp(network.ssid, networks[index].ssid) != 0) {
        ++index;
    }
    if (index == 0 && std::strcmp(network.ssid, networks[0].ssid) == 0
        && std::strcmp(network.password, networks[0].password) == 0) {
        return;
    }
    std::memmove(networks + 1, networks, index * sizeof(WifiProfile));
    networks[0] = network;
    Preferences storage;
    if (!storage.begin(storageNamespace, false) || storage.putBytes(storageKey, networks, sizeof(networks)) != sizeof(networks)) {
        log_w("Could not store the list of Wi-Fi networks.");
    }
}

bool connectKnown(Networks& networks, const WifiProfile& previous)
{
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    // Keep using the network most recently chosen in the portal when it is available.
    if (networks[0].ssid[0]) {
        WiFi.begin(networks[0].ssid, networks[0].password);
        if (WiFi.waitForConnectResult(6000) == WL_CONNECTED) return true;
        WiFi.disconnect();
    }
    WiFiMulti known;
    for (const auto& network : networks) {
        if (network.ssid[0]) {
            known.addAP(network.ssid, network.password);
        }
    }
    if (previous.ssid[0]) {
        known.addAP(previous.ssid, previous.password);
    }
    if ((!networks[0].ssid[0] && !previous.ssid[0]) || known.run(6000) != WL_CONNECTED) {
        return false;
    }
    rememberNetwork(networks, previous);
    return true;
}

bool runPortal(WiFiManager& manager, const WifiSetup::PortalSsid& ssid, WifiSetup::ShowPortal show)
{
    constexpr uint32_t idleTimeoutMs = 2 * 60 * 1000;
    constexpr uint32_t clientTimeoutMs = 10 * 60 * 1000;
    constexpr uint32_t noClient = UINT32_MAX;
    static std::atomic<uint32_t> firstClient{noClient};
    firstClient.store(noClient);
    const auto event = WiFi.onEvent([](arduino_event_id_t) {
        uint32_t expected = noClient;
        firstClient.compare_exchange_strong(expected, millis());
    }, ARDUINO_EVENT_WIFI_AP_STACONNECTED);

    manager.setConfigPortalBlocking(false);
    manager.setConfigPortalTimeout(0);
    const uint32_t started = millis();
    manager.startConfigPortal(ssid, WifiSetup::portalPassword);
    if (manager.getConfigPortalActive()) {
        show(ssid, WifiSetup::portalPassword, WiFi.softAPIP().toString().c_str());
    }

    bool connected = false;
    while (manager.getConfigPortalActive()) {
        const uint32_t joined = firstClient.load();
        const uint32_t elapsed = millis() - (joined == noClient ? started : joined);
        if (elapsed >= (joined == noClient ? idleTimeoutMs : clientTimeoutMs)) break;
        if (manager.process()) {
            connected = true;
            break;
        }
        delay(10);
    }
    if (manager.getConfigPortalActive()) manager.stopConfigPortal();
    WiFi.removeEvent(event);
    return connected;
}

LocationPicker::Location readLegacyLocation(Preferences& storage)
{
    if (storage.isKey(locationKey)) {
        LocationPicker::Location location{};
        if (storage.getBytes(locationKey, &location, sizeof(location)) != sizeof(location)) {
            return {};
        }
        if (location.cityId) {
            return LocationPicker::fromId(location.cityId);
        }
        return LocationPicker::nearest(location.latitude, location.longitude);
    }
    if (storage.isKey(cityKey)) {
        return LocationPicker::fromId(storage.getUInt(cityKey));
    }

    String legacy = storage.getString("forecast-city");
    const int qualifierPosition = legacy.indexOf(',');
    if (qualifierPosition >= 0) {
        String qualifier = legacy.substring(qualifierPosition + 1);
        qualifier.trim();
        if (!qualifier.equalsIgnoreCase("CZ")) {
            return {};
        }
        legacy.remove(qualifierPosition);
    }
    legacy.trim();
    char name[81]{};
    Forecast::displayName(legacy.c_str(), name, sizeof(name));
    for (const auto& entry : CityCatalog::cities) {
        char candidate[81]{};
        Forecast::displayName(entry.name, candidate, sizeof(candidate));
        if (strcasecmp(name, candidate) == 0) {
            return LocationPicker::fromCity(&entry);
        }
    }
    return {};
}

} // namespace

WifiSetup::Settings WifiSetup::readSettings()
{
    Preferences storage;
    if (!storage.begin(storageNamespace, true)) {
        return {};
    }
    Settings settings{};
    const size_t size = storage.isKey(settingsKey) ? storage.getBytesLength(settingsKey) : 0;
    bool loaded = false;
    if (size == sizeof(settings)) {
        loaded = storage.getBytes(settingsKey, &settings, sizeof(settings)) == sizeof(settings);
    } else if (size == sizeof(SettingsWithoutHistory)) {
        SettingsWithoutHistory previous{};
        loaded = storage.getBytes(settingsKey, &previous, sizeof(previous)) == sizeof(previous);
        settings = {previous.location, previous.intervals};
    }
    if (!loaded || !settings.intervals.valid()) {
        return {readLegacyLocation(storage), {}};
    }
    if (settings.location.cityId) {
        settings.location = LocationPicker::fromId(settings.location.cityId);
    }
    if (settings.historyHours < WeatherHistory::minimumHours || settings.historyHours > WeatherHistory::maximumHours) {
        settings.historyHours = WeatherHistory::maximumHours;
    }
    return settings;
}

void WifiSetup::portalSsid(PortalSsid& ssid)
{
    uint8_t mac[6]{};
    esp_efuse_mac_get_default(mac);
    snprintf(ssid, sizeof(ssid), "ESPink-%02X%02X%02X", mac[3], mac[4], mac[5]);
}

bool WifiSetup::connect(bool forcePortal, bool& portalOffered, Settings& settings, ShowPortal show)
{
    WiFi.mode(WIFI_STA);
    WiFiManager manager;
    manager.setDebugOutput(false);

    Networks networks{};
    readNetworks(networks);
    const WifiProfile previous = networks[0].ssid[0] ? WifiProfile{} : stationConfig();
    if (!forcePortal) {
        const bool knownConnected = connectKnown(networks, previous);
        if (knownConnected && settings.location) {
            return true;
        }
        if (portalOffered) {
            return knownConnected;
        }
    }

    PortalSsid ssid;
    portalSsid(ssid);
    portalOffered = true;
    esp_wifi_set_storage(WIFI_STORAGE_FLASH);
    manager.setConnectTimeout(8);
    manager.setSaveConnectTimeout(15);
    manager.setWebServerCallback([&] {
        manager.server->on("/pardubicko.js", HTTP_GET, [&] {
            manager.server->send_P(200, PSTR("application/javascript; charset=utf-8"),
                pardubicePlacesJs, sizeof(pardubicePlacesJs) - 1);
        });
    });
    StationForm stationForm(settings);
    manager.addParameter(&stationForm);
    String confirmationHead;
    const auto showMessage = [&](String message, bool failed = false) {
        message.replace("&", "&amp;");
        message.replace("\"", "&quot;");
        message.replace("<", "&lt;");
        message.replace(">", "&gt;");
        confirmationHead = "<meta name='settings-message' content=\"";
        confirmationHead += message;
        confirmationHead += R"html("><script>
document.addEventListener('DOMContentLoaded', () => {
  const notice = document.querySelector('meta[name="settings-message"]');
  const message = document.createElement('p');
  message.setAttribute('role', 'status');
  message.textContent = notice.content;
  document.body.prepend(message);
  if (document.querySelector('meta[name="settings-error"]')) {
    document.querySelector('.msg.S')?.remove();
    const back = document.createElement('a');
    back.href = '/wifi';
    back.textContent = 'Zpět do nastavení';
    message.after(back);
  }
});
</script>)html";
        if (failed) {
            confirmationHead += "<meta name='settings-error'>";
        }
        manager.setCustomHeadElement(confirmationHead.c_str());
    };
    manager.setPreSaveConfigCallback([&] {
        manager.setCustomHeadElement("");
        manager.setBreakAfterConfig(false);
    });
    manager.setSaveParamsCallback([&] {
        Settings entered = settings;
        if (!readIntervals(*manager.server, entered.intervals)) {
            showMessage("Intervaly nebyly uloženy. Zadej celé minuty v rozsahu uvedeném u každého pole.", true);
            return;
        }
        if (!readNumber(*manager.server, historyField, WeatherHistory::minimumHours, WeatherHistory::maximumHours, entered.historyHours)) {
            showMessage("Nastavení nebylo uloženo. Délku historie vyber v povoleném rozsahu celých hodin.", true);
            return;
        }
        const String city = manager.server->arg("city");
        const String point = manager.server->arg("map_point");
        if (!city.isEmpty() || !point.isEmpty()) {
            entered.location = LocationPicker::parse(city, point);
            if (!entered.location) {
                showMessage("Nastavení nebylo uloženo. Vyber místo ze seznamu nebo z mapy.", true);
                return;
            }
        }
        if (!(entered.location == settings.location) || !(entered.intervals == settings.intervals)
            || entered.historyHours != settings.historyHours) {
            Preferences storage;
            if (!storage.begin(storageNamespace, false)
                || storage.putBytes(settingsKey, &entered, sizeof(entered)) != sizeof(entered)) {
                log_w("Could not save the station settings.");
                showMessage("Nastavení stanice se nepodařilo uložit.", true);
                return;
            }
            settings = entered;
        }
        String confirmation = "Nastavení uloženo. Historie grafů až ";
        confirmation += String(settings.historyHours);
        confirmation += " h.";
        if (const char* name = LocationPicker::name(settings.location)) {
            confirmation += " Uloženo pro předpověď: ";
            confirmation += name;
        }
        showMessage(confirmation);
        const bool settingsOnly = manager.server->arg("s").isEmpty() && manager.server->arg("p").isEmpty();
        manager.setBreakAfterConfig(settingsOnly);
    });
    if (runPortal(manager, ssid, show) && WiFi.status() == WL_CONNECTED) {
        rememberNetwork(networks, stationConfig());
        return true;
    }
    return WiFi.status() == WL_CONNECTED || (WiFi.mode(WIFI_STA) && connectKnown(networks, previous));
}
