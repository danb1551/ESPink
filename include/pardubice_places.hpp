#pragma once

#include <pgmspace.h>

#define PLACE(id, lon, lat, name, population) "[" #lon "," #lat ",\"" name "\"," #population "," #id "],\n"
inline constexpr char pardubicePlacesJs[] PROGMEM = "window.pardubicePlaces = [\n"
#include "pardubice_places.inc"
"];";
#undef PLACE
