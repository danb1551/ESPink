#include "local_news.hpp"

#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <algorithm>
#include <cstring>

namespace {

class Feed {
public:
    explicit Feed(Stream& input) : input(input) {}

    bool find(const char* token)
    {
        size_t matched = 0;
        for (int c; (c = next()) >= 0;) {
            if (c == token[matched]) {
                if (!token[++matched]) return true;
            } else {
                matched = c == token[0] ? 1 : 0;
            }
        }
        return false;
    }

    bool field(char* value, size_t capacity)
    {
        size_t length = 0;
        for (;;) {
            const int c = next();
            if (c < 0) return false;
            if (c == '<') break;
            if (length + 1 < capacity) value[length++] = static_cast<char>(c);
        }
        if (length + 1 == capacity) {
            // End a truncated UTF-8 field before the last encoded character.
            do { --length; } while (length && (static_cast<uint8_t>(value[length]) & 0xC0) == 0x80);
        }
        value[length] = '\0';
        return true;
    }

private:
    int next()
    {
        if (pos == size) {
            if (remaining == 0 || millis() - started >= 6000) return -1;
            size = input.readBytes(buffer, std::min(remaining, sizeof(buffer)));
            remaining -= size;
            pos = 0;
            if (size == 0) return -1;
        }
        return static_cast<unsigned char>(buffer[pos++]);
    }

    Stream& input;
    const uint32_t started = millis();
    size_t remaining = 64 * 1024;
    char buffer[512];
    size_t pos = 0, size = 0;
};

void decodeTitle(char* title)
{
    const struct { const char* escaped; char decoded; } entities[] = {
        {"&amp;", '&'}, {"&quot;", '"'}, {"&apos;", '\''}, {"&lt;", '<'}, {"&gt;", '>'},
    };
    const char* from = title;
    char* to = title;
    while (*from) {
        if (*from == '&') {
            bool decoded = false;
            for (const auto& entity : entities) {
                const size_t length = std::strlen(entity.escaped);
                if (std::strncmp(from, entity.escaped, length) == 0) {
                    *to++ = entity.decoded;
                    from += length;
                    decoded = true;
                    break;
                }
            }
            if (decoded) continue;
        }
        *to++ = *from++;
    }
    *to = '\0';
}

} // namespace

bool LocalNews::read(Stream& stream, Edition& edition)
{
    Feed feed(stream);
    Edition result{};
    if (!feed.find("<aktuality>")) return false;
    for (auto& headline : result.headlines) {
        char date[32];
        unsigned month, day;
        if (!feed.find("<item>") || !feed.find("<title>") || !feed.field(headline.title, sizeof(headline.title))
            || !feed.find("<rtime>") || !feed.field(date, sizeof(date))) break;
        if (!headline.title[0] || sscanf(date, "%*4u-%2u-%2u", &month, &day) != 2
            || month < 1 || month > 12 || day < 1 || day > 31) break;
        decodeTitle(headline.title);
        headline.day = day;
        headline.month = month;
        ++result.count;
    }
    if (!result.count) return false;
    edition = result;
    return true;
}

bool LocalNews::fetch(Edition& edition, bool& reachable)
{
    NetworkClientSecure tls;
    tls.useBuiltinCACertBundle();
    tls.setHandshakeTimeout(5);
    HTTPClient http;
    if (!http.begin(tls, "https://pardubice.eu/export/article")) return false;
    // The full export contains the archive. Read only the first two items.
    http.useHTTP10(true);
    http.setConnectTimeout(3000);
    http.setTimeout(1500);
    http.addHeader("Accept-Encoding", "identity");
    const int status = http.GET();
    reachable |= status > 0;
    const bool success = status == HTTP_CODE_OK && read(http.getStream(), edition);
    tls.stop();
    http.end();
    return success;
}
