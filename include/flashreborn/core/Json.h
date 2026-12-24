#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace fbr {

// Small self-contained JSON value used by the document format and package manifests.
// The document model must not depend on Qt, so it carries its own JSON implementation.
class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };
    using Array = std::vector<Json>;
    using Object = std::map<std::string, Json>;

    Json();
    Json(std::nullptr_t);
    Json(bool value);
    Json(int value);
    Json(long long value);
    Json(double value);
    Json(const char* value);
    Json(std::string value);

    static Json array();
    static Json object();
    static const Json& null();

    Type type() const { return static_cast<Type>(data_.index()); }
    bool isNull() const { return type() == Type::Null; }
    bool isBool() const { return type() == Type::Bool; }
    bool isNumber() const { return type() == Type::Number; }
    bool isString() const { return type() == Type::String; }
    bool isArray() const { return type() == Type::Array; }
    bool isObject() const { return type() == Type::Object; }

    bool toBool(bool fallback = false) const;
    double toNumber(double fallback = 0.0) const;
    int toInt(int fallback = 0) const;
    const std::string& toString(const std::string& fallback = std::string()) const;

    // Object access. Non-const operator[] converts null into an object.
    bool contains(const std::string& key) const;
    Json& operator[](const std::string& key);
    const Json& at(const std::string& key) const;
    // Returns a reference to the member or to the fallback (never to a temporary member).
    const Json& value(const std::string& key, const Json& fallback = null()) const;

    // Array access.
    Json& operator[](std::size_t index);
    Json& at(std::size_t index);
    const Json& at(std::size_t index) const;
    void push(Json value);

    std::size_t size() const;
    const Array& items() const;
    Array& items();
    const Object& members() const;
    Object& members();

    std::string dump(int indent = -1) const;
    static std::optional<Json> parse(const std::string& text, std::string* error = nullptr);

    bool operator==(const Json& other) const { return data_ == other.data_; }
    bool operator!=(const Json& other) const { return !(*this == other); }

private:
    std::variant<std::nullptr_t, bool, double, std::string, Array, Object> data_;
    void dumpTo(std::string& out, int indent, int depth) const;
};

} // namespace fbr
