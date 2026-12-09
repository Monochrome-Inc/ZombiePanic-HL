// Minimal JSON value for the Dialog Bot SDK.
// Copyright (c) 2026 Johan Ehrendahl. All rights reserved.
// Purpose: let older C++ projects use the SDK without upgrading nlohmann/json.
// Implements only what the SDK needs: objects, arrays, strings, numbers, bools,
// operator[], value(), contains(), parse() and dump().
#pragma once
#include <cctype>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace dialog {

class json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    json() : type_(Type::Null) {}
    json(std::nullptr_t) : type_(Type::Null) {}
    json(bool v) : type_(Type::Bool), bool_(v) {}
    json(int v) : type_(Type::Number), number_(v) {}
    json(long long v) : type_(Type::Number), number_(static_cast<double>(v)) {}
    json(unsigned long long v) : type_(Type::Number), number_(static_cast<double>(v)) {}
    json(double v) : type_(Type::Number), number_(v) {}
    json(const char* v) : type_(Type::String), string_(v ? v : "") {}
    json(const std::string& v) : type_(Type::String), string_(v) {}
    json(std::string&& v) : type_(Type::String), string_(std::move(v)) {}

    json(std::initializer_list<std::pair<std::string, json>> items) : type_(Type::Object) {
        for (const auto& item : items) object_[item.first] = item.second;
    }
    json(std::initializer_list<json> items) : type_(Type::Array) {
        for (const auto& item : items) array_.push_back(item);
    }

    static json object() { return json(std::initializer_list<std::pair<std::string, json>>{}); }
    static json array() { return json(std::initializer_list<json>{}); }

    bool is_null() const { return type_ == Type::Null; }
    bool is_object() const { return type_ == Type::Object; }
    bool is_array() const { return type_ == Type::Array; }
    bool is_string() const { return type_ == Type::String; }

    json& operator[](const std::string& key) {
        if (type_ != Type::Object) { type_ = Type::Object; object_.clear(); }
        return object_[key];
    }
    const json& operator[](const std::string& key) const {
        static const json nullValue;
        auto it = object_.find(key);
        return it == object_.end() ? nullValue : it->second;
    }
    json& operator[](size_t index) {
        if (type_ != Type::Array) { type_ = Type::Array; array_.clear(); }
        if (index >= array_.size()) array_.resize(index + 1);
        return array_[index];
    }
    const json& operator[](size_t index) const {
        static const json nullValue;
        return index < array_.size() ? array_[index] : nullValue;
    }
    size_t size() const {
        if (type_ == Type::Array) return array_.size();
        if (type_ == Type::Object) return object_.size();
        if (type_ == Type::String) return string_.size();
        return 0;
    }
    bool contains(const std::string& key) const {
        return type_ == Type::Object && object_.find(key) != object_.end();
    }

    template <class T>
    T value(const std::string& key, T fallback) const {
        const json& v = (*this)[key];
        return v.get<T>(fallback);
    }

    template <class T>
    T get(T fallback) const { return fallback; }

    std::string dump() const {
        std::ostringstream out;
        write(out);
        return out.str();
    }

    static json parse(const std::string& input) {
        size_t pos = 0;
        json result = parseValue(input, pos);
        skipWhitespace(input, pos);
        if (pos != input.size()) throw std::runtime_error("Trailing JSON data");
        return result;
    }

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0;
    std::string string_;
    std::vector<json> array_;
    std::map<std::string, json> object_;

    double numberValue(double fallback) const {
        if (type_ == Type::Number) return number_;
        if (type_ == Type::String) {
            try { return std::stod(string_); } catch (...) { return fallback; }
        }
        return fallback;
    }

    static void skipWhitespace(const std::string& s, size_t& pos) {
        while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos]))) ++pos;
    }

    static std::string readString(const std::string& s, size_t& pos) {
        if (pos >= s.size() || s[pos] != '"') throw std::runtime_error("Expected JSON string");
        ++pos;
        std::string out;
        while (pos < s.size()) {
            char c = s[pos++];
            if (c == '"') return out;
            if (c != '\\') { out += c; continue; }
            if (pos >= s.size()) break;
            char e = s[pos++];
            switch (e) {
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'u': {
                    if (pos + 4 <= s.size()) {
                        unsigned code = 0;
                        for (int i = 0; i < 4; ++i) {
                            char h = s[pos++];
                            code <<= 4;
                            code += static_cast<unsigned>(std::isdigit(static_cast<unsigned char>(h))
                                ? h - '0' : (std::tolower(h) - 'a' + 10));
                        }
                        if (code < 128) out += static_cast<char>(code);
                        else if (code < 2048) {
                            out += static_cast<char>(0xC0 | (code >> 6));
                            out += static_cast<char>(0x80 | (code & 0x3F));
                        } else {
                            out += static_cast<char>(0xE0 | (code >> 12));
                            out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
                            out += static_cast<char>(0x80 | (code & 0x3F));
                        }
                    }
                    break;
                }
                default: out += e; break;
            }
        }
        throw std::runtime_error("Unterminated JSON string");
    }

    static json parseValue(const std::string& s, size_t& pos) {
        skipWhitespace(s, pos);
        if (pos >= s.size()) throw std::runtime_error("Unexpected end of JSON");
        char c = s[pos];
        if (c == '"') return json(readString(s, pos));
        if (c == '{') {
            ++pos;
            json out = json::object();
            skipWhitespace(s, pos);
            if (pos < s.size() && s[pos] == '}') { ++pos; return out; }
            while (pos < s.size()) {
                skipWhitespace(s, pos);
                std::string key = readString(s, pos);
                skipWhitespace(s, pos);
                if (pos >= s.size() || s[pos] != ':') throw std::runtime_error("Expected ':'");
                ++pos;
                out[key] = parseValue(s, pos);
                skipWhitespace(s, pos);
                if (pos < s.size() && s[pos] == ',') { ++pos; continue; }
                if (pos < s.size() && s[pos] == '}') { ++pos; break; }
                throw std::runtime_error("Expected ',' or '}'");
            }
            return out;
        }
        if (c == '[') {
            ++pos;
            json out = json::array();
            skipWhitespace(s, pos);
            if (pos < s.size() && s[pos] == ']') { ++pos; return out; }
            while (pos < s.size()) {
                out.array_.push_back(parseValue(s, pos));
                skipWhitespace(s, pos);
                if (pos < s.size() && s[pos] == ',') { ++pos; continue; }
                if (pos < s.size() && s[pos] == ']') { ++pos; break; }
                throw std::runtime_error("Expected ',' or ']'");
            }
            return out;
        }
        if (s.compare(pos, 4, "true") == 0) { pos += 4; return json(true); }
        if (s.compare(pos, 5, "false") == 0) { pos += 5; return json(false); }
        if (s.compare(pos, 4, "null") == 0) { pos += 4; return json(nullptr); }
        size_t start = pos;
        while (pos < s.size() && (std::isdigit(static_cast<unsigned char>(s[pos]))
            || s[pos] == '-' || s[pos] == '+' || s[pos] == '.' || s[pos] == 'e' || s[pos] == 'E')) ++pos;
        if (start == pos) throw std::runtime_error("Invalid JSON value");
        return json(std::stod(s.substr(start, pos - start)));
    }

    static void escape(const std::string& value, std::ostringstream& out) {
        out << '"';
        for (unsigned char c : value) {
            switch (c) {
                case '"': out << "\\\""; break;
                case '\\': out << "\\\\"; break;
                case '\n': out << "\\n"; break;
                case '\r': out << "\\r"; break;
                case '\t': out << "\\t"; break;
                case '\b': out << "\\b"; break;
                case '\f': out << "\\f"; break;
                default:
                    if (c < 32) {
                        static const char* hex = "0123456789abcdef";
                        out << "\\u00" << hex[c >> 4] << hex[c & 15];
                    } else out << static_cast<char>(c);
            }
        }
        out << '"';
    }

    void write(std::ostringstream& out) const {
        switch (type_) {
            case Type::Null: out << "null"; break;
            case Type::Bool: out << (bool_ ? "true" : "false"); break;
            case Type::Number:
                if (number_ == static_cast<long long>(number_)) out << static_cast<long long>(number_);
                else out << number_;
                break;
            case Type::String: escape(string_, out); break;
            case Type::Array:
                out << '[';
                for (size_t i = 0; i < array_.size(); ++i) {
                    if (i) out << ',';
                    array_[i].write(out);
                }
                out << ']';
                break;
            case Type::Object:
                out << '{';
                {
                    bool first = true;
                    for (const auto& item : object_) {
                        if (!first) out << ',';
                        first = false;
                        escape(item.first, out);
                        out << ':';
                        item.second.write(out);
                    }
                }
                out << '}';
                break;
        }
    }
};

template <>
inline std::string json::get<std::string>(std::string fallback) const {
    return type_ == Type::String ? string_ : fallback;
}

template <>
inline bool json::get<bool>(bool fallback) const {
    return type_ == Type::Bool ? bool_ : (type_ == Type::Number ? number_ != 0 : fallback);
}

template <>
inline int json::get<int>(int fallback) const {
    return static_cast<int>(numberValue(static_cast<double>(fallback)));
}

template <>
inline long long json::get<long long>(long long fallback) const {
    return static_cast<long long>(numberValue(static_cast<double>(fallback)));
}

template <>
inline double json::get<double>(double fallback) const {
    return numberValue(fallback);
}

} // namespace dialog
