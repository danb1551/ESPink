#include "location_picker.hpp"
#include "czech_boundary.hpp"

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace LocationPicker {

Location fromCity(const CityCatalog::City* city)
{
    if (!city) {
        return {};
    }
    return {city->id, static_cast<int32_t>(std::lround(city->latitude * coordinateScale)),
        static_cast<int32_t>(std::lround(city->longitude * coordinateScale))};
}

namespace {

struct RegionalPlace {
    Location location;
    const char* name;
};

constexpr RegionalPlace regionalPlaces[] = {
#define PLACE(id, lon, lat, name, population) {{id, lat, lon}, name},
#include "pardubice_places.inc"
#undef PLACE
};

const RegionalPlace* findRegional(uint32_t id)
{
    for (const auto& place : regionalPlaces) {
        if (place.location.cityId == id) {
            return &place;
        }
    }
    return nullptr;
}

} // namespace

Location fromId(uint32_t id)
{
    if (const auto city = fromCity(CityCatalog::find(id))) {
        return city;
    }
    if (const auto* place = findRegional(id)) {
        return place->location;
    }
    return {};
}

const char* name(const Location& location)
{
    if (const auto* city = CityCatalog::find(location.cityId)) {
        return city->name;
    }
    if (const auto* place = findRegional(location.cityId)) {
        return place->name;
    }
    return nullptr;
}

Location nearest(int32_t latitude, int32_t longitude)
{
    if (!insideCzechia(latitude, longitude)) {
        return {};
    }
    constexpr double rad = 3.14159265358979323846 / (180 * coordinateScale);
    const double cosLatitude = std::cos(latitude * rad);
    Location best{};
    double bestDistance = 1;
    const auto consider = [&](Location candidate) {
        const double dy = std::sin((candidate.latitude - latitude) * rad / 2);
        const double dx = std::sin((candidate.longitude - longitude) * rad / 2);
        const double distance = dy * dy + dx * dx * cosLatitude * std::cos(candidate.latitude * rad);
        if (distance < bestDistance) {
            best = candidate;
            bestDistance = distance;
        }
    };
    for (const auto& city : CityCatalog::cities) {
        consider(fromCity(&city));
    }
    for (const auto& place : regionalPlaces) {
        if (!CityCatalog::find(place.location.cityId)) {
            consider(place.location);
        }
    }
    return best;
}

bool insideCzechia(int32_t latitude, int32_t longitude)
{
    if (latitude < 4800000 || latitude > 5200000 || longitude < 1200000 || longitude > 1900000) {
        return false;
    }
    bool inside = false;
    constexpr size_t count = sizeof(czechBoundary) / sizeof(czechBoundary[0]);
    for (size_t i = 0, j = count - 1; i < count; j = i++) {
        const auto& a = czechBoundary[i];
        const auto& b = czechBoundary[j];
        if ((a.latitude > latitude) != (b.latitude > latitude)) {
            const double crossing = a.longitude + static_cast<double>(b.longitude - a.longitude)
                * (latitude - a.latitude) / (b.latitude - a.latitude);
            if (longitude < crossing) {
                inside = !inside;
            }
        }
    }
    return inside;
}

Location parse(const String& city, const String& point)
{
    if (!city.isEmpty()) {
        if (city.length() > 9 || std::strspn(city.c_str(), "0123456789") != city.length()) {
            return {};
        }
        return fromId(static_cast<uint32_t>(city.toInt()));
    }
    if (point.length() != 15 || point[7] != ',' || std::strspn(point.c_str(), "0123456789") != 7
        || std::strspn(point.c_str() + 8, "0123456789") != 7) {
        return {};
    }
    const auto latitude = static_cast<int32_t>(std::strtol(point.c_str(), nullptr, 10));
    const auto longitude = static_cast<int32_t>(std::strtol(point.c_str() + 8, nullptr, 10));
    return nearest(latitude, longitude);
}

String render(const Location& location)
{
    String html;
    html.reserve(18000);
    html = "<p><label for='city'>Město pro předpověď</label>"
        "<select id='city' name='city'><option value=''>Vyber město</option>";
    if (location && !CityCatalog::find(location.cityId)) {
        if (const char* selectedName = name(location)) {
            html += "<option id='map-choice' selected value='";
            html += String(location.cityId);
            html += "'>";
            html += selectedName;
            html += "</option>";
        }
    }
    const char* region = nullptr;
    for (const auto& entry : CityCatalog::cities) {
        if (!region || std::strcmp(region, entry.region) != 0) {
            if (region) {
                html += "</optgroup>";
            }
            region = entry.region;
            html += "<optgroup label='";
            html += region;
            html += "'>";
        }
        html += "<option value='";
        html += String(entry.id);
        html += location.cityId == entry.id ? "' selected>" : "'>";
        html += entry.name;
        html += "</option>";
    }
    html += R"html(</optgroup></select></p>
<details open>
<summary>Vybrat město na mapě</summary>
<p>Klepni na mapu. Vybere se nejbližší město nebo obec z mapy.</p>
<div style="display:flex;flex-wrap:wrap;gap:.35rem">
  <button type="button" id="map-in" style="width:auto" aria-label="Přiblížit mapu">+</button>
  <button type="button" id="map-out" style="width:auto" aria-label="Oddálit mapu">−</button>
  <button type="button" id="map-region" style="width:auto">Pardubice a okolí</button>
  <button type="button" id="map-reset" style="width:auto">Celé Česko</button>
</div>
<canvas id="location-map" width="560" height="300" aria-label="Mapa Česka"
  style="display:block;width:100%;height:auto;border:1px solid #819087;touch-action:none;cursor:crosshair"></canvas>
<p id="map-status" aria-live="polite"></p>
</details>
<script src="/pardubicko.js"></script>
<script>
(() => {
  const border = [)html";
    for (const auto& point : czechBoundary) {
        html += '[';
        html += String(point.longitude);
        html += ',';
        html += String(point.latitude);
        html += "],";
    }
    html += R"html(];
  const markers = {)html";
    for (const auto& city : CityCatalog::cities) {
        const auto point = fromCity(&city);
        html += String(city.id);
        html += ":[";
        html += String(point.longitude);
        html += ',';
        html += String(point.latitude);
        html += "],";
    }
    html += R"html(};
  const select = document.getElementById('city');
  const canvas = document.getElementById('location-map');
  const ctx = canvas.getContext('2d');
  const status = document.getElementById('map-status');
  const original = [1545000, 4980000];
  const pardubice = markers[3068582];
  const regionalZoom = 2.2;
  const regionalPlaces = window.pardubicePlaces || [];
  const places = new Map(Object.entries(markers).map(([id, [lon, lat]]) =>
    [id, [lon, lat, select.querySelector('option[value="' + id + '"]').textContent]]));
  for (const [lon, lat, name, , id] of regionalPlaces) {
    if (!places.has(String(id))) places.set(String(id), [lon, lat, name]);
  }
  let center = [...pardubice], zoom = regionalZoom, start = null;
  const scale = () => [zoom * canvas.width / 710000, zoom * canvas.height / 275000];
  const screenPoint = ([x, y]) => {
    const [sx, sy] = scale();
    return [canvas.width / 2 + (x - center[0]) * sx, canvas.height / 2 - (y - center[1]) * sy];
  };
  const visible = (x, y) => x >= 0 && x <= canvas.width && y >= 0 && y <= canvas.height;
  function drawPlaces() {
    const fontSize = Math.round(12 * canvas.width / (canvas.clientWidth || canvas.width));
    ctx.font = fontSize + 'px system-ui, sans-serif';
    const labels = [];
    function label(name, x, y) {
      const box = [x + 3, y - fontSize - 5, x + 7 + ctx.measureText(name).width, y];
      if (box[2] > canvas.width || box[1] < 0
        || labels.some(other => box[0] < other[2] && box[2] > other[0] && box[1] < other[3] && box[3] > other[1])) return;
      labels.push(box);
      ctx.fillStyle = '#283b30';
      ctx.fillText(name, x + 5, y - 5);
    }
    const populationForLabel = zoom >= 7 ? 0 : zoom >= 4 ? 700 : 2500;
    if (zoom >= 1.8) {
      for (const [lon, lat, name, population] of regionalPlaces) {
        const [x, y] = screenPoint([lon, lat]);
        if (!visible(x, y)) continue;
        const size = population >= 2500 ? 3 : 1;
        ctx.fillStyle = population >= 2500 ? '#3e5b4b' : '#829885';
        ctx.fillRect(x - size / 2, y - size / 2, size, size);
        if (population >= populationForLabel) label(name, x, y);
      }
    }
    for (const [id, point] of Object.entries(markers)) {
      const [x, y] = screenPoint(point);
      if (!visible(x, y)) continue;
      ctx.fillStyle = '#35453a';
      ctx.beginPath();
      ctx.arc(x, y, 2, 0, 2 * Math.PI);
      ctx.fill();
      if (zoom >= 3 || id === select.value || id === '3067696' || id === '3068582') {
        const option = select.querySelector('option[value="' + id + '"]');
        if (option) label(option.textContent, x, y);
      }
    }
  }
  function draw() {
    ctx.fillStyle = '#f1f3ef';
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    ctx.beginPath();
    border.forEach((point, index) => {
      const [x, y] = screenPoint(point);
      if (index === 0) ctx.moveTo(x, y);
      else ctx.lineTo(x, y);
    });
    ctx.closePath();
    ctx.fillStyle = '#e0eddf';
    ctx.fill();
    ctx.strokeStyle = '#3e5b4b';
    ctx.lineWidth = 1.5;
    ctx.stroke();
    drawPlaces();
    const point = places.get(select.value);
    if (point) {
      const [x, y] = screenPoint(point);
      ctx.beginPath();
      ctx.arc(x, y, 7, 0, 2 * Math.PI);
      ctx.fillStyle = '#ad302b';
      ctx.fill();
      ctx.lineWidth = 2;
      ctx.strokeStyle = 'white';
      ctx.stroke();
    }
    status.textContent = select.value ? 'Vybráno pro předpověď: ' + select.selectedOptions[0].textContent : '';
  }
  function pixels(event) {
    const rect = canvas.getBoundingClientRect();
    return [(event.clientX - rect.left) * canvas.width / rect.width,
            (event.clientY - rect.top) * canvas.height / rect.height];
  }
  function inside(lon, lat) {
    let contained = false;
    for (let i = 0, j = border.length - 1; i < border.length; j = i++) {
      const [ax, ay] = border[i], [bx, by] = border[j];
      if ((ay > lat) !== (by > lat) && lon < ax + (bx - ax) * (lat - ay) / (by - ay)) contained = !contained;
    }
    return contained;
  }
  function changeZoom(factor) {
    zoom = Math.max(1, Math.min(16, zoom * factor));
    if (zoom === 1) center = [...original];
    draw();
  }
  function chooseNearest(lon, lat) {
    const rad = Math.PI / (180 * 100000);
    const cosLat = Math.cos(lat * rad);
    let best = 1, selectedId = '';
    for (const [id, [x, y]] of places) {
      const dy = Math.sin((y - lat) * rad / 2);
      const dx = Math.sin((x - lon) * rad / 2);
      const distance = dy * dy + dx * dx * cosLat * Math.cos(y * rad);
      if (distance < best) {
        best = distance;
        selectedId = id;
      }
    }
    const mapChoice = document.getElementById('map-choice');
    if (mapChoice) mapChoice.remove();
    if (!markers[selectedId]) {
      const option = new Option(places.get(selectedId)[2], selectedId);
      option.id = 'map-choice';
      select.add(option, 1);
    }
    select.value = selectedId;
  }
  canvas.addEventListener('pointerdown', event => {
    if (!event.isPrimary || event.button !== 0) return;
    start = { pixels: pixels(event), center: [...center], moved: false };
    canvas.setPointerCapture(event.pointerId);
  });
  canvas.addEventListener('pointermove', event => {
    if (!start || !event.isPrimary) return;
    const [x, y] = pixels(event);
    const dx = x - start.pixels[0], dy = y - start.pixels[1];
    if (Math.hypot(dx, dy) > 5) start.moved = true;
    if (!start.moved) return;
    const [sx, sy] = scale();
    center = [start.center[0] - dx / sx, start.center[1] + dy / sy];
    draw();
  });
  canvas.addEventListener('pointerup', event => {
    if (!start || !event.isPrimary) return;
    const moved = start.moved;
    start = null;
    if (moved) return;
    const [x, y] = pixels(event), [sx, sy] = scale();
    const lon = Math.round(center[0] + (x - canvas.width / 2) / sx);
    const lat = Math.round(center[1] - (y - canvas.height / 2) / sy);
    if (!inside(lon, lat)) {
      status.textContent = 'Zvol bod uvnitř obrysu Česka.';
      return;
    }
    chooseNearest(lon, lat);
    draw();
  });
  canvas.addEventListener('pointercancel', () => { start = null; });
  select.addEventListener('change', draw);
  document.getElementById('map-in').addEventListener('click', () => changeZoom(2));
  document.getElementById('map-out').addEventListener('click', () => changeZoom(0.5));
  document.getElementById('map-region').addEventListener('click', () => {
    center = [...pardubice];
    zoom = regionalZoom;
    draw();
  });
  document.getElementById('map-reset').addEventListener('click', () => {
    center = [...original];
    zoom = 1;
    draw();
  });
  window.addEventListener('resize', draw);
  draw();
})();
</script>)html";
    return html;
}

} // namespace LocationPicker
