#include "flashreborn/core/Types.h"

#include <algorithm>
#include <cstdio>

namespace fbr {

Color Color::fromRGBA8(int r8, int g8, int b8, int a8) {
    auto norm = [](int v) { return static_cast<double>(std::clamp(v, 0, 255)) / 255.0; };
    return Color{norm(r8), norm(g8), norm(b8), norm(a8)};
}

Color Color::fromHex(const std::string& hex) {
    return fromHex(hex, Color{});
}

Color Color::fromHex(const std::string& hex, const Color& fallback) {
    std::string s = hex;
    if (!s.empty() && s[0] == '#') {
        s.erase(s.begin());
    }
    auto hexDigit = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (char c : s) {
        if (hexDigit(c) < 0) return fallback;
    }
    auto byteAt = [&](std::size_t i) {
        return hexDigit(s[i]) * 16 + hexDigit(s[i + 1]);
    };
    if (s.size() == 3 || s.size() == 4) {
        auto expand = [&](std::size_t i) {
            int d = hexDigit(s[i]);
            return d * 16 + d;
        };
        return fromRGBA8(expand(0), expand(1), expand(2), s.size() == 4 ? expand(3) : 255);
    }
    if (s.size() == 6) {
        return fromRGBA8(byteAt(0), byteAt(2), byteAt(4), 255);
    }
    if (s.size() == 8) {
        return fromRGBA8(byteAt(0), byteAt(2), byteAt(4), byteAt(6));
    }
    return fallback;
}

std::string Color::toHex() const {
    auto to8 = [](double v) { return std::clamp(static_cast<int>(v * 255.0 + 0.5), 0, 255); };
    char buffer[16];
    if (a >= 0.999) {
        std::snprintf(buffer, sizeof(buffer), "#%02x%02x%02x", to8(r), to8(g), to8(b));
    } else {
        std::snprintf(buffer, sizeof(buffer), "#%02x%02x%02x%02x", to8(r), to8(g), to8(b), to8(a));
    }
    return buffer;
}

} // namespace fbr
