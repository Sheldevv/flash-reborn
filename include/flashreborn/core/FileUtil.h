#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fbr {

// Cross-platform file helpers. Platform-specific locations stay in this module.
namespace fileutil {

namespace fs = std::filesystem;

std::optional<std::string> readText(const fs::path& path, std::string* error = nullptr);
std::optional<std::vector<std::uint8_t>> readBinary(const fs::path& path, std::string* error = nullptr);
bool writeBinaryAtomic(const fs::path& path, const void* data, std::size_t size, std::string* error = nullptr);
bool writeTextAtomic(const fs::path& path, const std::string& text, std::string* error = nullptr);
bool ensureDirectory(const fs::path& path, std::string* error = nullptr);
bool copyFile(const fs::path& from, const fs::path& to, std::string* error = nullptr);

// True when the path is relative, uses '/' separators only, and has no ".." or drive letters.
// Used before reading or extracting any path that comes from a project file or package.
bool isSafeRelativePath(const std::string& path);
std::string sanitizeFileName(const std::string& name);

fs::path userDataDir();
fs::path userPluginsDir();
fs::path userWorkspacesDir();
fs::path userLayoutsFile();

std::string timestampNow();
std::string isoFromUnixSeconds(long long seconds);

} // namespace fileutil
} // namespace fbr
