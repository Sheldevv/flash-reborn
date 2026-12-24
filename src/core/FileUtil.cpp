#include "flashreborn/core/FileUtil.h"

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <system_error>
#include <cstdint>

namespace fbr::fileutil {

namespace {
std::string errorText(const std::error_code& ec) { return ec.message(); }

void setError(std::string* error, const std::string& message) {
    if (error) *error = message;
}

std::string envOrEmpty(const char* name) {
    const char* value = std::getenv(name);
    return value ? std::string(value) : std::string();
}
} // namespace

std::optional<std::string> readText(const fs::path& path, std::string* error) {
    auto data = readBinary(path, error);
    if (!data) return std::nullopt;
    return std::string(reinterpret_cast<const char*>(data->data()), data->size());
}

std::optional<std::vector<std::uint8_t>> readBinary(const fs::path& path, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        setError(error, "cannot open file for reading: " + path.string());
        return std::nullopt;
    }
    in.seekg(0, std::ios::end);
    std::streamoff size = in.tellg();
    if (size < 0) {
        setError(error, "cannot determine file size: " + path.string());
        return std::nullopt;
    }
    in.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
    if (size > 0 && !in.read(reinterpret_cast<char*>(data.data()), size)) {
        setError(error, "cannot read file: " + path.string());
        return std::nullopt;
    }
    return data;
}

bool writeBinaryAtomic(const fs::path& path, const void* data, std::size_t size, std::string* error) {
    std::error_code ec;
    fs::path parent = path.parent_path();
    if (!parent.empty()) {
        fs::create_directories(parent, ec);
        if (ec) {
            setError(error, "cannot create directory " + parent.string() + ": " + errorText(ec));
            return false;
        }
    }
    fs::path temp = path;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) {
            setError(error, "cannot open temporary file for writing: " + temp.string());
            return false;
        }
        if (size > 0) {
            out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
        }
        out.flush();
        if (!out) {
            setError(error, "cannot write temporary file: " + temp.string());
            out.close();
            fs::remove(temp, ec);
            return false;
        }
    }
    // Keep the previous file as a backup before replacing it.
    if (fs::exists(path, ec) && !ec) {
        fs::path backup = path;
        backup += ".bak";
        fs::copy_file(path, backup, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            setError(error, "cannot create backup " + backup.string() + ": " + errorText(ec));
            fs::remove(temp, ec);
            return false;
        }
    }
    fs::rename(temp, path, ec);
    if (ec) {
        // Windows does not replace existing files with rename.
        std::error_code removeEc;
        fs::remove(path, removeEc);
        ec.clear();
        fs::rename(temp, path, ec);
        if (ec) {
            setError(error, "cannot replace file " + path.string() + ": " + errorText(ec));
            std::error_code ignored;
            fs::remove(temp, ignored);
            return false;
        }
    }
    return true;
}

bool writeTextAtomic(const fs::path& path, const std::string& text, std::string* error) {
    return writeBinaryAtomic(path, text.data(), text.size(), error);
}

bool ensureDirectory(const fs::path& path, std::string* error) {
    std::error_code ec;
    fs::create_directories(path, ec);
    if (ec) {
        setError(error, "cannot create directory " + path.string() + ": " + errorText(ec));
        return false;
    }
    return true;
}

bool copyFile(const fs::path& from, const fs::path& to, std::string* error) {
    std::error_code ec;
    if (!to.parent_path().empty()) {
        fs::create_directories(to.parent_path(), ec);
        if (ec) {
            setError(error, "cannot create directory " + to.parent_path().string() + ": " + errorText(ec));
            return false;
        }
    }
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        setError(error, "cannot copy " + from.string() + " to " + to.string() + ": " + errorText(ec));
        return false;
    }
    return true;
}

bool isSafeRelativePath(const std::string& path) {
    if (path.empty()) return false;
    if (path.find('\\') != std::string::npos) return false;
    if (path.find(':') != std::string::npos) return false;
    if (path.find('\0') != std::string::npos) return false;
    if (path[0] == '/') return false;
    std::size_t start = 0;
    while (start <= path.size()) {
        std::size_t slash = path.find('/', start);
        std::string part = path.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        if (part.empty() || part == "." || part == "..") return false;
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return true;
}

std::string sanitizeFileName(const std::string& name) {
    std::string out;
    for (unsigned char c : name) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                  c == '.' || c == '_' || c == '-' || c == ' ';
        out.push_back(ok ? static_cast<char>(c) : '_');
    }
    while (!out.empty() && (out.front() == '.' || out.front() == ' ')) out.erase(out.begin());
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    if (out.empty()) out = "file";
    return out;
}

fs::path userDataDir() {
#if defined(_WIN32)
    std::string appData = envOrEmpty("APPDATA");
    if (!appData.empty()) return fs::path(appData) / "FlashReborn";
    return fs::path(envOrEmpty("USERPROFILE")) / "AppData" / "Roaming" / "FlashReborn";
#elif defined(__APPLE__)
    return fs::path(envOrEmpty("HOME")) / "Library" / "Application Support" / "FlashReborn";
#else
    std::string xdg = envOrEmpty("XDG_CONFIG_HOME");
    if (!xdg.empty()) return fs::path(xdg) / "FlashReborn";
    return fs::path(envOrEmpty("HOME")) / ".config" / "FlashReborn";
#endif
}

fs::path userPluginsDir() { return userDataDir() / "plugins"; }
fs::path userWorkspacesDir() { return userDataDir() / "workspaces"; }
fs::path userLayoutsFile() { return userDataDir() / "layouts.json"; }

std::string isoFromUnixSeconds(long long seconds) {
    std::time_t t = static_cast<std::time_t>(seconds);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buffer;
}

std::string timestampNow() {
    using namespace std::chrono;
    auto now = system_clock::now();
    return isoFromUnixSeconds(duration_cast<seconds>(now.time_since_epoch()).count());
}

} // namespace fbr::fileutil
