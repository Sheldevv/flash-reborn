#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fbr {

struct ZipEntry {
    std::string name;
    std::vector<std::uint8_t> data;
};

// Minimal ZIP support for .fbrpkg packages. Entries are stored without compression,
// which keeps the writer and reader small and dependency-free.
std::uint32_t crc32(const std::uint8_t* data, std::size_t size);

bool writeZip(const std::filesystem::path& path, const std::vector<ZipEntry>& entries, std::string* error = nullptr);
std::optional<std::vector<ZipEntry>> readZip(const std::filesystem::path& path, std::string* error = nullptr);

} // namespace fbr
