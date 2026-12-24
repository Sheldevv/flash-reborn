#include "flashreborn/core/Json.h"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace fbr {

namespace {

const std::string kEmptyString;
const Json::Array kEmptyArray;
const Json::Object kEmptyObject;

void appendIndent(std::string& out, int indent, int depth) {
    if (indent < 0) {
        return;
    }
    out.push_back('\n');
    out.append(static_cast<std::size_t>(indent * depth), ' ');
}

void appendEscaped(std::string& out, const std::string& value) {
    out.push_back('"');
    for (unsigned char c : value) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                static const char* hex = "0123456789abcdef";
                out += "\\u00";
                out.push_back(hex[(c >> 4) & 0xF]);
                out.push_back(hex[c & 0xF]);
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
    }
    out.push_back('"');
}

void appendNumber(std::string& out, double value) {
    if (!std::isfinite(value)) {
        out += "0";
        return;
    }
    if (value == 0.0) {
        out += "0";
        return;
    }
    char buffer[64];
    auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    if (result.ec == std::errc()) {
        out.append(buffer, result.ptr);
    } else {
        out += "0";
    }
}

void encodeUtf8(std::string& out, std::uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

class Parser {
public:
    explicit Parser(const std::string& text) : text_(text) {}

    bool parse(Json& out) {
        skipWhitespace();
        if (!parseValue(out, 0)) {
            return false;
        }
        skipWhitespace();
        if (pos_ != text_.size()) {
            return fail("unexpected trailing characters");
        }
        return true;
    }

    const std::string& error() const { return error_; }

private:
    const std::string& text_;
    std::size_t pos_ = 0;
    std::string error_;

    bool fail(const std::string& message) {
        if (error_.empty()) {
            error_ = "at offset " + std::to_string(pos_) + ": " + message;
        }
        return false;
    }

    void skipWhitespace() {
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool parseValue(Json& out, int depth) {
        if (depth > 256) {
            return fail("nesting is too deep");
        }
        skipWhitespace();
        if (pos_ >= text_.size()) {
            return fail("unexpected end of input");
        }
        char c = text_[pos_];
        switch (c) {
        case '{': return parseObject(out, depth);
        case '[': return parseArray(out, depth);
        case '"': {
            std::string s;
            if (!parseString(s)) {
                return false;
            }
            out = Json(std::move(s));
            return true;
        }
        case 't':
            if (text_.compare(pos_, 4, "true") == 0) {
                pos_ += 4;
                out = Json(true);
                return true;
            }
            return fail("invalid literal");
        case 'f':
            if (text_.compare(pos_, 5, "false") == 0) {
                pos_ += 5;
                out = Json(false);
                return true;
            }
            return fail("invalid literal");
        case 'n':
            if (text_.compare(pos_, 4, "null") == 0) {
                pos_ += 4;
                out = Json();
                return true;
            }
            return fail("invalid literal");
        default:
            if (c == '-' || (c >= '0' && c <= '9')) {
                return parseNumber(out);
            }
            return fail("unexpected character");
        }
    }

    bool parseObject(Json& out, int depth) {
        ++pos_;
        Json result = Json::object();
        skipWhitespace();
        if (pos_ < text_.size() && text_[pos_] == '}') {
            ++pos_;
            out = std::move(result);
            return true;
        }
        while (true) {
            skipWhitespace();
            if (pos_ >= text_.size() || text_[pos_] != '"') {
                return fail("expected object key string");
            }
            std::string key;
            if (!parseString(key)) {
                return false;
            }
            skipWhitespace();
            if (pos_ >= text_.size() || text_[pos_] != ':') {
                return fail("expected ':' after object key");
            }
            ++pos_;
            Json child;
            if (!parseValue(child, depth + 1)) {
                return false;
            }
            result[key] = std::move(child);
            skipWhitespace();
            if (pos_ >= text_.size()) {
                return fail("unterminated object");
            }
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == '}') {
                ++pos_;
                out = std::move(result);
                return true;
            }
            return fail("expected ',' or '}' in object");
        }
    }

    bool parseArray(Json& out, int depth) {
        ++pos_;
        Json result = Json::array();
        skipWhitespace();
        if (pos_ < text_.size() && text_[pos_] == ']') {
            ++pos_;
            out = std::move(result);
            return true;
        }
        while (true) {
            Json child;
            if (!parseValue(child, depth + 1)) {
                return false;
            }
            result.push(std::move(child));
            skipWhitespace();
            if (pos_ >= text_.size()) {
                return fail("unterminated array");
            }
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == ']') {
                ++pos_;
                out = std::move(result);
                return true;
            }
            return fail("expected ',' or ']' in array");
        }
    }

    bool parseHex4(std::uint32_t& value) {
        if (pos_ + 4 > text_.size()) {
            return fail("incomplete unicode escape");
        }
        value = 0;
        for (int i = 0; i < 4; ++i) {
            char c = text_[pos_++];
            value <<= 4;
            if (c >= '0' && c <= '9') value |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') value |= static_cast<std::uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') value |= static_cast<std::uint32_t>(c - 'A' + 10);
            else return fail("invalid unicode escape");
        }
        return true;
    }

    bool parseString(std::string& out) {
        ++pos_; // opening quote
        out.clear();
        while (pos_ < text_.size()) {
            unsigned char c = static_cast<unsigned char>(text_[pos_++]);
            if (c == '"') {
                return true;
            }
            if (c < 0x20) {
                return fail("control character in string");
            }
            if (c != '\\') {
                out.push_back(static_cast<char>(c));
                continue;
            }
            if (pos_ >= text_.size()) {
                return fail("unterminated escape");
            }
            char esc = text_[pos_++];
            switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                std::uint32_t cp = 0;
                if (!parseHex4(cp)) {
                    return false;
                }
                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    if (pos_ + 2 > text_.size() || text_[pos_] != '\\' || text_[pos_ + 1] != 'u') {
                        return fail("missing low surrogate");
                    }
                    pos_ += 2;
                    std::uint32_t low = 0;
                    if (!parseHex4(low)) {
                        return false;
                    }
                    if (low < 0xDC00 || low > 0xDFFF) {
                        return fail("invalid low surrogate");
                    }
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                    return fail("unexpected low surrogate");
                }
                encodeUtf8(out, cp);
                break;
            }
            default:
                return fail("invalid escape sequence");
            }
        }
        return fail("unterminated string");
    }

    bool parseNumber(Json& out) {
        std::size_t start = pos_;
        if (text_[pos_] == '-') {
            ++pos_;
        }
        if (pos_ >= text_.size()) {
            return fail("invalid number");
        }
        if (text_[pos_] == '0') {
            ++pos_;
        } else if (text_[pos_] >= '1' && text_[pos_] <= '9') {
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') {
                ++pos_;
            }
        } else {
            return fail("invalid number");
        }
        if (pos_ < text_.size() && text_[pos_] == '.') {
            ++pos_;
            if (pos_ >= text_.size() || text_[pos_] < '0' || text_[pos_] > '9') {
                return fail("invalid number fraction");
            }
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') {
                ++pos_;
            }
        }
        if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < text_.size() && (text_[pos_] == '+' || text_[pos_] == '-')) {
                ++pos_;
            }
            if (pos_ >= text_.size() || text_[pos_] < '0' || text_[pos_] > '9') {
                return fail("invalid number exponent");
            }
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') {
                ++pos_;
            }
        }
        double value = 0.0;
        auto result = std::from_chars(text_.data() + start, text_.data() + pos_, value);
        if (result.ec != std::errc() || result.ptr != text_.data() + pos_) {
            return fail("number is out of range");
        }
        out = Json(value);
        return true;
    }
};

} // namespace

Json::Json() : data_(nullptr) {}
Json::Json(std::nullptr_t) : data_(nullptr) {}
Json::Json(bool value) : data_(value) {}
Json::Json(int value) : data_(static_cast<double>(value)) {}
Json::Json(long long value) : data_(static_cast<double>(value)) {}
Json::Json(double value) : data_(value) {}
Json::Json(const char* value) : data_(std::string(value ? value : "")) {}
Json::Json(std::string value) : data_(std::move(value)) {}

Json Json::array() {
    Json j;
    j.data_ = Array{};
    return j;
}

Json Json::object() {
    Json j;
    j.data_ = Object{};
    return j;
}

const Json& Json::null() {
    static const Json value;
    return value;
}

bool Json::toBool(bool fallback) const {
    if (auto* v = std::get_if<bool>(&data_)) return *v;
    return fallback;
}

double Json::toNumber(double fallback) const {
    if (auto* v = std::get_if<double>(&data_)) return *v;
    return fallback;
}

int Json::toInt(int fallback) const {
    if (auto* v = std::get_if<double>(&data_)) return static_cast<int>(*v);
    return fallback;
}

const std::string& Json::toString(const std::string& fallback) const {
    if (auto* v = std::get_if<std::string>(&data_)) return *v;
    // Returning a reference forces a fallback value to live somewhere stable when empty.
    if (fallback.empty()) return kEmptyString;
    static thread_local std::string scratch;
    scratch = fallback;
    return scratch;
}

bool Json::contains(const std::string& key) const {
    auto* obj = std::get_if<Object>(&data_);
    return obj && obj->find(key) != obj->end();
}

Json& Json::operator[](const std::string& key) {
    if (isNull()) {
        data_ = Object{};
    }
    auto* obj = std::get_if<Object>(&data_);
    if (!obj) {
        throw std::runtime_error("Json: operator[] used on a non-object value");
    }
    return (*obj)[key];
}

const Json& Json::at(const std::string& key) const {
    auto* obj = std::get_if<Object>(&data_);
    if (!obj) return null();
    auto it = obj->find(key);
    return it == obj->end() ? null() : it->second;
}

const Json& Json::value(const std::string& key, const Json& fallback) const {
    auto* obj = std::get_if<Object>(&data_);
    if (!obj) return fallback;
    auto it = obj->find(key);
    return it == obj->end() ? fallback : it->second;
}

Json& Json::operator[](std::size_t index) {
    auto* arr = std::get_if<Array>(&data_);
    if (!arr || index >= arr->size()) {
        throw std::out_of_range("Json: array index out of range");
    }
    return (*arr)[index];
}

Json& Json::at(std::size_t index) {
    auto* arr = std::get_if<Array>(&data_);
    if (!arr || index >= arr->size()) {
        throw std::out_of_range("Json: array index out of range");
    }
    return (*arr)[index];
}

const Json& Json::at(std::size_t index) const {
    auto* arr = std::get_if<Array>(&data_);
    if (!arr || index >= arr->size()) return null();
    return (*arr)[index];
}

void Json::push(Json value) {
    if (isNull()) {
        data_ = Array{};
    }
    auto* arr = std::get_if<Array>(&data_);
    if (!arr) {
        throw std::runtime_error("Json: push used on a non-array value");
    }
    arr->push_back(std::move(value));
}

std::size_t Json::size() const {
    if (auto* arr = std::get_if<Array>(&data_)) return arr->size();
    if (auto* obj = std::get_if<Object>(&data_)) return obj->size();
    if (auto* str = std::get_if<std::string>(&data_)) return str->size();
    return 0;
}

const Json::Array& Json::items() const {
    auto* arr = std::get_if<Array>(&data_);
    if (!arr) return kEmptyArray;
    return *arr;
}

Json::Array& Json::items() {
    auto* arr = std::get_if<Array>(&data_);
    if (!arr) {
        throw std::runtime_error("Json: items() used on a non-array value");
    }
    return *arr;
}

const Json::Object& Json::members() const {
    auto* obj = std::get_if<Object>(&data_);
    if (!obj) return kEmptyObject;
    return *obj;
}

Json::Object& Json::members() {
    auto* obj = std::get_if<Object>(&data_);
    if (!obj) {
        throw std::runtime_error("Json: members() used on a non-object value");
    }
    return *obj;
}

std::string Json::dump(int indent) const {
    std::string out;
    dumpTo(out, indent, 0);
    return out;
}

void Json::dumpTo(std::string& out, int indent, int depth) const {
    switch (type()) {
    case Type::Null:
        out += "null";
        break;
    case Type::Bool:
        out += std::get<bool>(data_) ? "true" : "false";
        break;
    case Type::Number:
        appendNumber(out, std::get<double>(data_));
        break;
    case Type::String:
        appendEscaped(out, std::get<std::string>(data_));
        break;
    case Type::Array: {
        const auto& arr = std::get<Array>(data_);
        if (arr.empty()) {
            out += "[]";
            break;
        }
        out.push_back('[');
        bool first = true;
        for (const auto& item : arr) {
            if (!first) out.push_back(',');
            first = false;
            appendIndent(out, indent, depth + 1);
            item.dumpTo(out, indent, depth + 1);
        }
        appendIndent(out, indent, depth);
        out.push_back(']');
        break;
    }
    case Type::Object: {
        const auto& obj = std::get<Object>(data_);
        if (obj.empty()) {
            out += "{}";
            break;
        }
        out.push_back('{');
        bool first = true;
        for (const auto& [key, value] : obj) {
            if (!first) out.push_back(',');
            first = false;
            appendIndent(out, indent, depth + 1);
            appendEscaped(out, key);
            out.push_back(':');
            if (indent >= 0) out.push_back(' ');
            value.dumpTo(out, indent, depth + 1);
        }
        appendIndent(out, indent, depth);
        out.push_back('}');
        break;
    }
    }
}

std::optional<Json> Json::parse(const std::string& text, std::string* error) {
    Parser parser(text);
    Json result;
    if (!parser.parse(result)) {
        if (error) *error = parser.error();
        return std::nullopt;
    }
    return result;
}

} // namespace fbr
