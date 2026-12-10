#pragma once

#include <cstddef>
#include <cstdint>

class Stream;

namespace LocalNews {

constexpr size_t headlineCount = 2;

struct Headline {
    char title[192];
    uint8_t day;
    uint8_t month;
};

struct Edition {
    Headline headlines[headlineCount];
    uint8_t count;
};

bool read(Stream& stream, Edition& edition);
bool fetch(Edition& edition, bool& reachable);

} // namespace LocalNews
