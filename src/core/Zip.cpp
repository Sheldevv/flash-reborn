#include "flashreborn/core/Zip.h"

#include "flashreborn/core/FileUtil.h"

#include <cstring>
#include <cstdint>

namespace fbr {

namespace {

constexpr std::uint32_t kLocalSig = 0x04034b50u;
constexpr std::uint32_t kCentralSig = 0x02014b50u;
constexpr std::uint32_t kEndSig = 0x06054b50u;
constexpr std::uint16_t kFlagUtf8 = 0x0800u;

void put16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
}

void put32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFF));
}

std::uint16_t get16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>(p[0] | (p[1] << 8));
}

std::uint32_t get32(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

void setError(std::string* error, const std::string& message) {
    if (error) *error = message;
}

} // namespace

std::uint32_t crc32(const std::uint8_t* data, std::size_t size) {
    static std::uint32_t table[256];
    static bool initialized = false;
    if (!initialized) {
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            table[i] = c;
        }
        initialized = true;
    }
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < size; ++i) {
        crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

bool writeZip(const std::filesystem::path& path, const std::vector<ZipEntry>& entries, std::string* error) {
    std::vector<std::uint8_t> out;
    std::vector<std::uint8_t> central;
    for (const auto& entry : entries) {
        if (entry.name.empty() || entry.name.size() > 0xFFFF || entry.data.size() > 0xFFFFFFFEu) {
            setError(error, "zip entry is too large or has an empty name: " + entry.name);
            return false;
        }
        if (out.size() > 0xFFFFFFFEu) {
            setError(error, "package is too large for the ZIP writer");
            return false;
        }
        std::uint32_t offset = static_cast<std::uint32_t>(out.size());
        std::uint32_t crc = crc32(entry.data.data(), entry.data.size());
        std::uint32_t size = static_cast<std::uint32_t>(entry.data.size());
        std::uint16_t nameLen = static_cast<std::uint16_t>(entry.name.size());

        put32(out, kLocalSig);
        put16(out, 20);
        put16(out, kFlagUtf8);
        put16(out, 0); // stored
        put16(out, 0); // time
        put16(out, 0x21); // date: 1980-01-01
        put32(out, crc);
        put32(out, size);
        put32(out, size);
        put16(out, nameLen);
        put16(out, 0);
        out.insert(out.end(), entry.name.begin(), entry.name.end());
        out.insert(out.end(), entry.data.begin(), entry.data.end());

        put32(central, kCentralSig);
        put16(central, 20);
        put16(central, 20);
        put16(central, kFlagUtf8);
        put16(central, 0);
        put16(central, 0);
        put16(central, 0x21);
        put32(central, crc);
        put32(central, size);
        put32(central, size);
        put16(central, nameLen);
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put32(central, 0);
        put32(central, offset);
        central.insert(central.end(), entry.name.begin(), entry.name.end());
    }
    if (entries.size() > 0xFFFF) {
        setError(error, "too many entries for the ZIP writer");
        return false;
    }
    if (out.size() + central.size() > 0xFFFFFFFEu) {
        setError(error, "package is too large for the ZIP writer");
        return false;
    }
    std::uint32_t centralOffset = static_cast<std::uint32_t>(out.size());
    out.insert(out.end(), central.begin(), central.end());
    put32(out, kEndSig);
    put16(out, 0);
    put16(out, 0);
    put16(out, static_cast<std::uint16_t>(entries.size()));
    put16(out, static_cast<std::uint16_t>(entries.size()));
    put32(out, static_cast<std::uint32_t>(central.size()));
    put32(out, centralOffset);
    put16(out, 0);
    return fileutil::writeBinaryAtomic(path, out.data(), out.size(), error);
}

std::optional<std::vector<ZipEntry>> readZip(const std::filesystem::path& path, std::string* error) {
    auto bytesOpt = fileutil::readBinary(path, error);
    if (!bytesOpt) return std::nullopt;
    const std::vector<std::uint8_t>& bytes = *bytesOpt;
    if (bytes.size() < 22) {
        setError(error, "file is too small to be a ZIP archive");
        return std::nullopt;
    }
    std::size_t eocd = std::string::npos;
    std::size_t searchFrom = bytes.size() > 22 + 65535 ? bytes.size() - 22 - 65535 : 0;
    for (std::size_t i = bytes.size() - 22;; --i) {
        if (get32(bytes.data() + i) == kEndSig) {
            eocd = i;
            break;
        }
        if (i == searchFrom) break;
    }
    if (eocd == std::string::npos) {
        setError(error, "ZIP end-of-central-directory record not found");
        return std::nullopt;
    }
    std::uint16_t count = get16(bytes.data() + eocd + 10);
    std::uint32_t centralSize = get32(bytes.data() + eocd + 12);
    std::uint32_t centralOffset = get32(bytes.data() + eocd + 16);
    if (static_cast<std::uint64_t>(centralOffset) + centralSize > bytes.size() || centralOffset > eocd) {
        setError(error, "ZIP central directory is out of range");
        return std::nullopt;
    }
    std::vector<ZipEntry> entries;
    entries.reserve(count);
    std::size_t pos = centralOffset;
    for (std::uint16_t i = 0; i < count; ++i) {
        if (pos + 46 > bytes.size() || get32(bytes.data() + pos) != kCentralSig) {
            setError(error, "invalid ZIP central directory entry");
            return std::nullopt;
        }
        const std::uint8_t* c = bytes.data() + pos;
        std::uint16_t flags = get16(c + 8);
        std::uint16_t method = get16(c + 10);
        std::uint32_t crc = get32(c + 16);
        std::uint32_t compSize = get32(c + 20);
        std::uint32_t uncompSize = get32(c + 24);
        std::uint16_t nameLen = get16(c + 28);
        std::uint16_t extraLen = get16(c + 30);
        std::uint16_t commentLen = get16(c + 32);
        std::uint32_t localOffset = get32(c + 42);
        if (pos + 46 + nameLen + extraLen + commentLen > bytes.size()) {
            setError(error, "truncated ZIP central directory");
            return std::nullopt;
        }
        std::string name(reinterpret_cast<const char*>(c + 46), nameLen);
        pos += 46 + nameLen + extraLen + commentLen;
        if (flags & 0x0001u) {
            setError(error, "encrypted ZIP entries are not supported: " + name);
            return std::nullopt;
        }
        if (method != 0) {
            setError(error, "compressed ZIP entries are not supported (method " + std::to_string(method) + "): " + name);
            return std::nullopt;
        }
        if (compSize != uncompSize) {
            setError(error, "ZIP entry size mismatch: " + name);
            return std::nullopt;
        }
        if (static_cast<std::uint64_t>(localOffset) + 30 > bytes.size() ||
            get32(bytes.data() + localOffset) != kLocalSig) {
            setError(error, "invalid ZIP local header for " + name);
            return std::nullopt;
        }
        const std::uint8_t* l = bytes.data() + localOffset;
        std::uint16_t localNameLen = get16(l + 26);
        std::uint16_t localExtraLen = get16(l + 28);
        std::uint64_t dataOffset = static_cast<std::uint64_t>(localOffset) + 30 + localNameLen + localExtraLen;
        if (dataOffset + compSize > bytes.size()) {
            setError(error, "truncated ZIP entry data: " + name);
            return std::nullopt;
        }
        ZipEntry entry;
        entry.name = std::move(name);
        entry.data.assign(bytes.begin() + static_cast<std::ptrdiff_t>(dataOffset),
                          bytes.begin() + static_cast<std::ptrdiff_t>(dataOffset + compSize));
        if (crc32(entry.data.data(), entry.data.size()) != crc) {
            setError(error, "CRC mismatch in ZIP entry: " + entry.name);
            return std::nullopt;
        }
        entries.push_back(std::move(entry));
    }
    return entries;
}

} // namespace fbr
