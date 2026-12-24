#include "flashreborn/core/Uuid.h"

#include <cstdio>
#include <random>
#include <cstdint>

namespace fbr::ids {

std::string generate(const std::string& prefix) {
    static std::mt19937_64 rng(std::random_device{}());
    static int counter = 0;
    std::uniform_int_distribution<std::uint32_t> dist;
    std::uint32_t value = dist(rng) ^ static_cast<std::uint32_t>(++counter * 2654435761u);
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%08x", value);
    return prefix + "_" + buffer;
}

} // namespace fbr::ids
