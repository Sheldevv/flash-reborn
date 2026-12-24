#include "flashreborn/core/NumberFormat.h"
#include "flashreborn/scripting/VisualScriptCompile.h"

#include <cctype>
#include <cstring>
#include <string>

namespace fbr::scripting {

namespace {

class ExprParser {
public:
    explicit ExprParser(const std::string& source) : source_(source) {}

    bool parse(IrExpr& out, std::string& error) {
        skipWhitespace();
        if (atEnd()) {
            error = "expression is empty";
            return false;
        }
        if (!parseOr(out)) {
            error = error_;
            return false;
        }
        skipWhitespace();
        if (!atEnd()) {
            fail("unexpected trailing input");
            error = error_;
            return false;
        }
        return true;
    }

private:
    const std::string& source_;
    std::size_t pos_ = 0;
    std::string error_;

    bool atEnd() const { return pos_ >= source_.size(); }
    char peek() const { return pos_ < source_.size() ? source_[pos_] : '\0'; }

    bool fail(const std::string& message) {
        if (error_.empty()) {
            error_ = "at position " + std::to_string(pos_) + ": " + message;
        }
        return false;
    }

    void skipWhitespace() {
        while (pos_ < source_.size() && std::isspace(static_cast<unsigned char>(source_[pos_]))) {
            ++pos_;
        }
    }

    bool match(const char* text) {
        std::size_t length = std::strlen(text);
        if (source_.compare(pos_, length, text) == 0) {
            pos_ += length;
            return true;
        }
        return false;
    }

    bool parseOr(IrExpr& out) {
        IrExpr left;
        if (!parseAnd(left)) return false;
        while (true) {
            skipWhitespace();
            if (!match("||")) break;
            IrExpr right;
            if (!parseAnd(right)) return false;
            left = IrExpr::binary("||", std::move(left), std::move(right));
        }
        out = std::move(left);
        return true;
    }

    bool parseAnd(IrExpr& out) {
        IrExpr left;
        if (!parseEquality(left)) return false;
        while (true) {
            skipWhitespace();
            if (!match("&&")) break;
            IrExpr right;
            if (!parseEquality(right)) return false;
            left = IrExpr::binary("&&", std::move(left), std::move(right));
        }
        out = std::move(left);
        return true;
    }

    bool parseEquality(IrExpr& out) {
        IrExpr left;
        if (!parseComparison(left)) return false;
        while (true) {
            skipWhitespace();
            std::string op;
            if (match("==")) op = "==";
            else if (match("!=")) op = "!=";
            else break;
            IrExpr right;
            if (!parseComparison(right)) return false;
            left = IrExpr::binary(op, std::move(left), std::move(right));
        }
        out = std::move(left);
        return true;
    }

    bool parseComparison(IrExpr& out) {
        IrExpr left;
        if (!parseAdditive(left)) return false;
        while (true) {
            skipWhitespace();
            std::string op;
            if (match("<=")) op = "<=";
            else if (match(">=")) op = ">=";
            else if (match("<")) op = "<";
            else if (match(">")) op = ">";
            else break;
            IrExpr right;
            if (!parseAdditive(right)) return false;
            left = IrExpr::binary(op, std::move(left), std::move(right));
        }
        out = std::move(left);
        return true;
    }

    bool parseAdditive(IrExpr& out) {
        IrExpr left;
        if (!parseMultiplicative(left)) return false;
        while (true) {
            skipWhitespace();
            std::string op;
            if (match("+")) op = "+";
            else if (match("-")) op = "-";
            else break;
            IrExpr right;
            if (!parseMultiplicative(right)) return false;
            left = IrExpr::binary(op, std::move(left), std::move(right));
        }
        out = std::move(left);
        return true;
    }

    bool parseMultiplicative(IrExpr& out) {
        IrExpr left;
        if (!parseUnary(left)) return false;
        while (true) {
            skipWhitespace();
            std::string op;
            if (match("*")) op = "*";
            else if (match("/")) op = "/";
            else if (match("%")) op = "%";
            else break;
            IrExpr right;
            if (!parseUnary(right)) return false;
            left = IrExpr::binary(op, std::move(left), std::move(right));
        }
        out = std::move(left);
        return true;
    }

    bool parseUnary(IrExpr& out) {
        skipWhitespace();
        if (match("!")) {
            IrExpr operand;
            if (!parseUnary(operand)) return false;
            out = IrExpr::unary("!", std::move(operand));
            return true;
        }
        if (match("-")) {
            IrExpr operand;
            if (!parseUnary(operand)) return false;
            if (operand.kind == IrExpr::Kind::Number) {
                out = IrExpr::numberLiteral(-operand.number);
            } else {
                out = IrExpr::unary("-", std::move(operand));
            }
            return true;
        }
        return parsePrimary(out);
    }

    bool parseNumber(IrExpr& out) {
        std::size_t start = pos_;
        while (pos_ < source_.size() && std::isdigit(static_cast<unsigned char>(source_[pos_]))) ++pos_;
        if (pos_ < source_.size() && source_[pos_] == '.') {
            ++pos_;
            if (pos_ >= source_.size() || !std::isdigit(static_cast<unsigned char>(source_[pos_]))) {
                return fail("expected digits after the decimal point");
            }
            while (pos_ < source_.size() && std::isdigit(static_cast<unsigned char>(source_[pos_]))) ++pos_;
        }
        if (pos_ < source_.size() && (source_[pos_] == 'e' || source_[pos_] == 'E')) {
            std::size_t exponentStart = pos_;
            ++pos_;
            if (pos_ < source_.size() && (source_[pos_] == '+' || source_[pos_] == '-')) ++pos_;
            if (pos_ >= source_.size() || !std::isdigit(static_cast<unsigned char>(source_[pos_]))) {
                pos_ = exponentStart;
            } else {
                while (pos_ < source_.size() && std::isdigit(static_cast<unsigned char>(source_[pos_]))) ++pos_;
            }
        }
        double value = 0.0;
        auto result = numfmt::parseDouble(source_.data() + start, source_.data() + pos_, value);
        if (result.ec != std::errc() || result.ptr != source_.data() + pos_) {
            return fail("invalid number literal");
        }
        out = IrExpr::numberLiteral(value);
        return true;
    }

    bool parseString(IrExpr& out) {
        char quote = source_[pos_++];
        std::string value;
        while (pos_ < source_.size()) {
            char c = source_[pos_++];
            if (c == quote) {
                out = IrExpr::stringLiteral(std::move(value));
                return true;
            }
            if (c != '\\') {
                value.push_back(c);
                continue;
            }
            if (pos_ >= source_.size()) return fail("unterminated escape sequence");
            char esc = source_[pos_++];
            switch (esc) {
            case 'n': value.push_back('\n'); break;
            case 't': value.push_back('\t'); break;
            case 'r': value.push_back('\r'); break;
            case '\\': value.push_back('\\'); break;
            case '"': value.push_back('"'); break;
            case '\'': value.push_back('\''); break;
            default: return fail(std::string("invalid escape sequence '\\") + esc + "'");
            }
        }
        return fail("unterminated string literal");
    }

    bool parseIdentifier(std::string& out) {
        std::size_t start = pos_;
        if (atEnd()) return fail("expected identifier");
        unsigned char first = static_cast<unsigned char>(source_[pos_]);
        if (!(std::isalpha(first) || first == '_')) return fail("expected identifier");
        ++pos_;
        while (pos_ < source_.size()) {
            unsigned char c = static_cast<unsigned char>(source_[pos_]);
            if (!(std::isalnum(c) || c == '_')) break;
            ++pos_;
        }
        out = source_.substr(start, pos_ - start);
        return true;
    }

    bool parsePrimary(IrExpr& out) {
        skipWhitespace();
        if (atEnd()) return fail("expected expression");
        char c = peek();
        if (c == '(') {
            ++pos_;
            if (!parseOr(out)) return false;
            skipWhitespace();
            if (!match(")")) return fail("expected ')'");
            return true;
        }
        if (c == '"' || c == '\'') {
            return parseString(out);
        }
        if (std::isdigit(static_cast<unsigned char>(c))) {
            return parseNumber(out);
        }
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            std::string name;
            if (!parseIdentifier(name)) return false;
            skipWhitespace();
            if (peek() == '(') {
                ++pos_;
                std::vector<IrExpr> args;
                skipWhitespace();
                if (peek() == ')') {
                    ++pos_;
                } else {
                    while (true) {
                        IrExpr arg;
                        if (!parseOr(arg)) return false;
                        args.push_back(std::move(arg));
                        skipWhitespace();
                        if (peek() == ',') {
                            ++pos_;
                            continue;
                        }
                        if (peek() == ')') {
                            ++pos_;
                            break;
                        }
                        return fail("expected ',' or ')' in argument list");
                    }
                }
                out = IrExpr::call(name, std::move(args));
                return true;
            }
            if (peek() == '.') {
                ++pos_;
                skipWhitespace();
                std::string propertyName;
                if (!parseIdentifier(propertyName)) return fail("expected property name after '.'");
                skipWhitespace();
                if (peek() == '.') return fail("chained property access is not supported");
                std::string object = (name == "self") ? std::string() : name;
                out = IrExpr::property(std::move(object), std::move(propertyName));
                return true;
            }
            if (name == "true") {
                out = IrExpr::boolLiteral(true);
                return true;
            }
            if (name == "false") {
                out = IrExpr::boolLiteral(false);
                return true;
            }
            if (name == "self") {
                out = IrExpr::self();
                return true;
            }
            out = IrExpr::variable(std::move(name));
            return true;
        }
        if (c == '.') return fail("unexpected '.' (numbers need a leading digit)");
        return fail(std::string("unexpected character '") + c + "'");
    }
};

} // namespace

bool parseExpression(const std::string& source, IrExpr& out, std::string* error) {
    ExprParser parser(source);
    IrExpr result;
    std::string message;
    if (!parser.parse(result, message)) {
        if (error) *error = message;
        return false;
    }
    out = std::move(result);
    if (error) error->clear();
    return true;
}

} // namespace fbr::scripting
