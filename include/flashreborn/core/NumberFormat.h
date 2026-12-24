#pragma once

// Portable floating-point formatting/parsing helpers.
//
// GCC (libstdc++) and MSVC implement the floating-point overloads of
// std::to_chars / std::from_chars. Apple libc++ only has floating-point
// std::to_chars from macOS 13.3 and floating-point std::from_chars from macOS 26,
// so on Apple platforms this header falls back to snprintf/strtod to keep the
// default deployment target working.

#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <system_error>

namespace fbr::numfmt {

struct DoubleParseResult {
    std::errc ec = std::errc();
    const char* ptr = nullptr;
};

#if defined(__APPLE__)

inline std::string formatDouble(double value) {
    char buffer[64];
    // Find the shortest "%g" precision that round-trips to the same double.
    for (int precision = 1; precision <= 17; ++precision) {
        std::snprintf(buffer, sizeof(buffer), "%.*g", precision, value);
        char* end = nullptr;
        const double roundTrip = std::strtod(buffer, &end);
        if (end && *end == '\0' && roundTrip == value) return std::string(buffer);
    }
    std::snprintf(buffer, sizeof(buffer), "%.17g", value);
    return std::string(buffer);
}

inline DoubleParseResult parseDouble(const char* first, const char* last, double& value) noexcept {
    DoubleParseResult result;
    result.ptr = first;
    if (!first || !last || first >= last) return result;
    // std::from_chars does not skip leading white space and does not accept a leading '+'.
    if (*first == '+' || *first == ' ' || *first == '\t' || *first == '\n' || *first == '\r' || *first == '\f' ||
        *first == '\v') {
        return result;
    }
    const std::string token(first, last);
    // strtod accepts hexadecimal floats ("0x1p2"); from_chars does not.
    if (token.find_first_of("xXpP") != std::string::npos) return result;
    errno = 0;
    char* end = nullptr;
    value = std::strtod(token.c_str(), &end);
    if (!end || end == token.c_str()) return result;
    result.ptr = first + (end - token.c_str());
    if (errno == ERANGE) {
        result.ec = std::errc::result_out_of_range;
        result.ptr = last;
    }
    return result;
}

#else

inline std::string formatDouble(double value) {
    char buffer[64];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    if (result.ec != std::errc()) return std::string();
    return std::string(buffer, result.ptr);
}

inline DoubleParseResult parseDouble(const char* first, const char* last, double& value) noexcept {
    const auto result = std::from_chars(first, last, value);
    return {result.ec, result.ptr};
}

#endif

} // namespace fbr::numfmt
