#pragma once

// Shared helpers for the visual scripting compilers. This header is private to src/scripting.

#include "flashreborn/scripting/VisualScriptCompile.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <string>
#include <vector>

namespace fbr::scripting::detail {

inline std::string trim(const std::string& text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    return text.substr(begin, end - begin);
}

inline bool isIdentifier(const std::string& text) {
    if (text.empty()) return false;
    unsigned char first = static_cast<unsigned char>(text[0]);
    if (!(std::isalpha(first) || first == '_')) return false;
    for (std::size_t i = 1; i < text.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(text[i]);
        if (!(std::isalnum(c) || c == '_')) return false;
    }
    return true;
}

// Splits a comma separated list while respecting parentheses and quoted strings.
inline std::vector<std::string> splitList(const std::string& text) {
    std::vector<std::string> parts;
    int depth = 0;
    char quote = 0;
    std::string current;
    for (std::size_t i = 0; i < text.size(); ++i) {
        char c = text[i];
        if (quote != 0) {
            current.push_back(c);
            if (c == '\\' && i + 1 < text.size()) {
                current.push_back(text[++i]);
            } else if (c == quote) {
                quote = 0;
            }
            continue;
        }
        if (c == '"' || c == '\'') {
            quote = c;
            current.push_back(c);
        } else if (c == '(') {
            ++depth;
            current.push_back(c);
        } else if (c == ')') {
            --depth;
            current.push_back(c);
        } else if (c == ',' && depth == 0) {
            parts.push_back(trim(current));
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    std::string tail = trim(current);
    if (!tail.empty() || !parts.empty()) parts.push_back(tail);
    return parts;
}

inline std::string formatNumber(double value) {
    if (!std::isfinite(value)) return "0";
    if (value == 0.0) return "0";
    char buffer[64];
    auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    if (result.ec != std::errc()) return "0";
    return std::string(buffer, result.ptr);
}

inline bool parseDoubleLiteral(const std::string& text, double& out) {
    std::string t = trim(text);
    if (t.empty()) return false;
    double value = 0.0;
    auto result = std::from_chars(t.data(), t.data() + t.size(), value);
    if (result.ec != std::errc() || result.ptr != t.data() + t.size()) return false;
    if (!std::isfinite(value)) return false;
    out = value;
    return true;
}

inline bool isTrueLiteral(const IrExpr& expr) {
    return expr.kind == IrExpr::Kind::Bool && expr.flag;
}

inline IrExpr logicalAnd(const IrExpr& left, const IrExpr& right) {
    if (isTrueLiteral(left)) return right;
    if (isTrueLiteral(right)) return left;
    return IrExpr::binary("&&", left, right);
}

// Empty names and "self" both mean the script's target object.
inline std::string normalizeObjectName(const std::string& name) {
    std::string t = trim(name);
    if (t.empty() || t == "self") return std::string();
    return t;
}

inline IrExpr parseOrZero(const std::string& source, std::vector<std::string>& errors, const std::string& context) {
    IrExpr expr;
    std::string error;
    if (!parseExpression(source, expr, &error)) {
        errors.push_back(context + ": " + error);
        return IrExpr::numberLiteral(0.0);
    }
    return expr;
}

inline bool hasSetting(const std::map<std::string, std::string>& settings, const std::string& key) {
    auto it = settings.find(key);
    return it != settings.end();
}

inline std::string settingOr(const std::map<std::string, std::string>& settings, const std::string& key,
                             const std::string& fallback = std::string()) {
    auto it = settings.find(key);
    return it == settings.end() ? fallback : it->second;
}

inline void compileVariables(ScriptProgram& program, const std::vector<VariableDef>& variables,
                             std::vector<std::string>& errors) {
    for (const auto& var : variables) {
        std::string name = trim(var.name);
        if (name.empty()) {
            errors.push_back("variable definition has an empty name");
            continue;
        }
        IrVariable out;
        out.name = name;
        std::string source = trim(var.initial);
        if (source.empty()) source = "0";
        std::string error;
        if (!parseExpression(source, out.initial, &error)) {
            errors.push_back("variable '" + name + "': " + error);
            out.initial = IrExpr::numberLiteral(0.0);
        }
        program.variables.push_back(std::move(out));
    }
}

} // namespace fbr::scripting::detail
