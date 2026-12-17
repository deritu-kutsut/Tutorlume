// Ruvyxo Tutorial Engine - minimal JSON value, parser and writer (no external dependencies).
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ruvyxo::tutorial::json {

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };
    using Array = std::vector<Value>;
    using Member = std::pair<std::string, Value>;
    using Object = std::vector<Member>; // insertion ordered, deterministic output

    Value() = default;
    Value(std::nullptr_t) {}
    Value(bool b) : type_(Type::Bool), bool_(b) {}
    Value(int n) : type_(Type::Number), number_(n) {}
    Value(double n) : type_(Type::Number), number_(n) {}
    Value(const char* s) : type_(Type::String), string_(s) {}
    Value(std::string s) : type_(Type::String), string_(std::move(s)) {}

    static Value array() { Value v; v.type_ = Type::Array; return v; }
    static Value object() { Value v; v.type_ = Type::Object; return v; }

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isString() const { return type_ == Type::String; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    bool asBool(bool fallback = false) const { return isBool() ? bool_ : fallback; }
    double asNumber(double fallback = 0) const { return isNumber() ? number_ : fallback; }
    const std::string& asString() const { return string_; }
    std::string asString(const std::string& fallback) const { return isString() ? string_ : fallback; }
    const Array& items() const { return array_; }
    Array& items() { return array_; }
    const Object& members() const { return object_; }

    // Object access ---------------------------------------------------------------------------
    const Value* find(std::string_view key) const {
        if (type_ != Type::Object) return nullptr;
        for (const auto& m : object_) if (m.first == key) return &m.second;
        return nullptr;
    }
    bool has(std::string_view key) const { return find(key) != nullptr; }
    void set(std::string key, Value v) {
        if (type_ == Type::Null) type_ = Type::Object;
        for (auto& m : object_) if (m.first == key) { m.second = std::move(v); return; }
        object_.emplace_back(std::move(key), std::move(v));
    }
    void push(Value v) {
        if (type_ == Type::Null) type_ = Type::Array;
        array_.push_back(std::move(v));
    }
    std::string getString(std::string_view key, const std::string& fallback = {}) const {
        const Value* v = find(key);
        return (v && v->isString()) ? v->string_ : fallback;
    }

    // Deep equality; object member order is irrelevant.
    friend bool operator==(const Value& a, const Value& b) {
        if (a.type_ != b.type_) return false;
        switch (a.type_) {
            case Type::Null: return true;
            case Type::Bool: return a.bool_ == b.bool_;
            case Type::Number: return a.number_ == b.number_;
            case Type::String: return a.string_ == b.string_;
            case Type::Array: return a.array_ == b.array_;
            case Type::Object: {
                if (a.object_.size() != b.object_.size()) return false;
                for (const auto& m : a.object_) {
                    const Value* other = b.find(m.first);
                    if (!other || !(m.second == *other)) return false;
                }
                return true;
            }
        }
        return false;
    }
    friend bool operator!=(const Value& a, const Value& b) { return !(a == b); }

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0;
    std::string string_;
    Array array_;
    Object object_;
};

struct ParseError {
    std::string message;
    int line = 0;
    int column = 0;
};

namespace detail {

class Parser {
public:
    explicit Parser(std::string_view text) : text_(text) {}

    std::optional<Value> parse(ParseError& error) {
        skipSpace();
        auto value = parseValue(0);
        if (value) {
            skipSpace();
            if (pos_ != text_.size()) { fail("unexpected trailing characters"); value.reset(); }
        }
        if (!value) error = error_;
        return value;
    }

private:
    static constexpr int kMaxDepth = 64;
    std::string_view text_;
    size_t pos_ = 0;
    ParseError error_;

    void fail(std::string message) {
        if (!error_.message.empty()) return;
        error_.message = std::move(message);
        error_.line = 1;
        error_.column = 1;
        for (size_t i = 0; i < pos_ && i < text_.size(); ++i) {
            if (text_[i] == '\n') { ++error_.line; error_.column = 1; } else { ++error_.column; }
        }
    }
    bool atEnd() const { return pos_ >= text_.size(); }
    char peek() const { return atEnd() ? '\0' : text_[pos_]; }
    void skipSpace() {
        while (!atEnd() && (peek() == ' ' || peek() == '\t' || peek() == '\n' || peek() == '\r')) ++pos_;
    }
    bool consume(std::string_view literal) {
        if (text_.substr(pos_, literal.size()) == literal) { pos_ += literal.size(); return true; }
        return false;
    }

    std::optional<Value> parseValue(int depth) {
        if (depth > kMaxDepth) { fail("nesting is too deep"); return std::nullopt; }
        skipSpace();
        if (atEnd()) { fail("unexpected end of input"); return std::nullopt; }
        const char c = peek();
        if (c == '{') return parseObject(depth);
        if (c == '[') return parseArray(depth);
        if (c == '"') {
            auto s = parseString();
            if (!s) return std::nullopt;
            return Value(std::move(*s));
        }
        if (consume("true")) return Value(true);
        if (consume("false")) return Value(false);
        if (consume("null")) return Value(nullptr);
        if (c == '-' || (c >= '0' && c <= '9')) return parseNumber();
        fail(std::string("unexpected character '") + c + "'");
        return std::nullopt;
    }

    std::optional<Value> parseObject(int depth) {
        ++pos_; // {
        Value result = Value::object();
        skipSpace();
        if (peek() == '}') { ++pos_; return result; }
        while (true) {
            skipSpace();
            if (peek() != '"') { fail("expected a string key"); return std::nullopt; }
            auto key = parseString();
            if (!key) return std::nullopt;
            skipSpace();
            if (peek() != ':') { fail("expected ':' after key"); return std::nullopt; }
            ++pos_;
            auto value = parseValue(depth + 1);
            if (!value) return std::nullopt;
            if (result.has(*key)) { fail("duplicate key '" + *key + "'"); return std::nullopt; }
            result.set(std::move(*key), std::move(*value));
            skipSpace();
            if (peek() == ',') { ++pos_; continue; }
            if (peek() == '}') { ++pos_; return result; }
            fail("expected ',' or '}'");
            return std::nullopt;
        }
    }

    std::optional<Value> parseArray(int depth) {
        ++pos_; // [
        Value result = Value::array();
        skipSpace();
        if (peek() == ']') { ++pos_; return result; }
        while (true) {
            auto value = parseValue(depth + 1);
            if (!value) return std::nullopt;
            result.push(std::move(*value));
            skipSpace();
            if (peek() == ',') { ++pos_; continue; }
            if (peek() == ']') { ++pos_; return result; }
            fail("expected ',' or ']'");
            return std::nullopt;
        }
    }

    static void appendUtf8(std::string& out, uint32_t cp) {
        if (cp < 0x80) out += static_cast<char>(cp);
        else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    std::optional<uint32_t> parseHex4() {
        if (pos_ + 4 > text_.size()) { fail("truncated \\u escape"); return std::nullopt; }
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            const char h = text_[pos_++];
            v <<= 4;
            if (h >= '0' && h <= '9') v |= static_cast<uint32_t>(h - '0');
            else if (h >= 'a' && h <= 'f') v |= static_cast<uint32_t>(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') v |= static_cast<uint32_t>(h - 'A' + 10);
            else { fail("invalid \\u escape"); return std::nullopt; }
        }
        return v;
    }

    std::optional<std::string> parseString() {
        ++pos_; // opening quote
        std::string out;
        while (true) {
            if (atEnd()) { fail("unterminated string"); return std::nullopt; }
            const char c = text_[pos_++];
            if (c == '"') return out;
            if (static_cast<unsigned char>(c) < 0x20) { --pos_; fail("control character in string"); return std::nullopt; }
            if (c != '\\') { out += c; continue; }
            if (atEnd()) { fail("unterminated escape"); return std::nullopt; }
            const char e = text_[pos_++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    auto cp = parseHex4();
                    if (!cp) return std::nullopt;
                    uint32_t code = *cp;
                    if (code >= 0xD800 && code <= 0xDBFF) {
                        if (!consume("\\u")) { fail("unpaired surrogate"); return std::nullopt; }
                        auto low = parseHex4();
                        if (!low) return std::nullopt;
                        if (*low < 0xDC00 || *low > 0xDFFF) { fail("invalid surrogate pair"); return std::nullopt; }
                        code = 0x10000 + ((code - 0xD800) << 10) + (*low - 0xDC00);
                    } else if (code >= 0xDC00 && code <= 0xDFFF) {
                        fail("unpaired surrogate");
                        return std::nullopt;
                    }
                    appendUtf8(out, code);
                    break;
                }
                default: --pos_; fail("invalid escape sequence"); return std::nullopt;
            }
        }
    }

    std::optional<Value> parseNumber() {
        const size_t start = pos_;
        if (peek() == '-') ++pos_;
        if (peek() == '0') { ++pos_; }
        else if (peek() >= '1' && peek() <= '9') { while (peek() >= '0' && peek() <= '9') ++pos_; }
        else { fail("invalid number"); return std::nullopt; }
        if (peek() == '.') {
            ++pos_;
            if (!(peek() >= '0' && peek() <= '9')) { fail("invalid number"); return std::nullopt; }
            while (peek() >= '0' && peek() <= '9') ++pos_;
        }
        if (peek() == 'e' || peek() == 'E') {
            ++pos_;
            if (peek() == '+' || peek() == '-') ++pos_;
            if (!(peek() >= '0' && peek() <= '9')) { fail("invalid number"); return std::nullopt; }
            while (peek() >= '0' && peek() <= '9') ++pos_;
        }
        const std::string token(text_.substr(start, pos_ - start));
        return Value(std::strtod(token.c_str(), nullptr));
    }
};

inline void writeString(std::string& out, const std::string& s) {
    out += '"';
    for (const unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            default:
                if (c < 0x20) { char buf[8]; std::snprintf(buf, sizeof buf, "\\u%04x", c); out += buf; }
                else out += static_cast<char>(c);
        }
    }
    out += '"';
}

inline void write(std::string& out, const Value& v, int indent, int level) {
    auto newline = [&](int lvl) {
        if (indent < 0) return;
        out += '\n';
        out.append(static_cast<size_t>(lvl * indent), ' ');
    };
    switch (v.type()) {
        case Value::Type::Null: out += "null"; break;
        case Value::Type::Bool: out += v.asBool() ? "true" : "false"; break;
        case Value::Type::Number: {
            const double n = v.asNumber();
            char buf[40];
            if (std::isfinite(n) && std::floor(n) == n && std::fabs(n) < 1e15) std::snprintf(buf, sizeof buf, "%.0f", n);
            else if (std::isfinite(n)) std::snprintf(buf, sizeof buf, "%.17g", n);
            else std::snprintf(buf, sizeof buf, "null");
            out += buf;
            break;
        }
        case Value::Type::String: writeString(out, v.asString()); break;
        case Value::Type::Array: {
            if (v.items().empty()) { out += "[]"; break; }
            out += '[';
            bool first = true;
            for (const auto& item : v.items()) {
                if (!first) out += ',';
                first = false;
                newline(level + 1);
                write(out, item, indent, level + 1);
            }
            newline(level);
            out += ']';
            break;
        }
        case Value::Type::Object: {
            if (v.members().empty()) { out += "{}"; break; }
            out += '{';
            bool first = true;
            for (const auto& m : v.members()) {
                if (!first) out += ',';
                first = false;
                newline(level + 1);
                writeString(out, m.first);
                out += indent < 0 ? ":" : ": ";
                write(out, m.second, indent, level + 1);
            }
            newline(level);
            out += '}';
            break;
        }
    }
}

} // namespace detail

inline std::optional<Value> parse(std::string_view text, ParseError& error) {
    return detail::Parser(text).parse(error);
}

// indent < 0 produces compact output.
inline std::string stringify(const Value& v, int indent = -1) {
    std::string out;
    detail::write(out, v, indent, 0);
    return out;
}

} // namespace ruvyxo::tutorial::json
