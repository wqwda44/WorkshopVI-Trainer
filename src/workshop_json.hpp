// Workshop Trainer - a small JSON reader for language files (lang\*.json) and the GitHub release answer the update
// check reads. Header-only and free of Windows and game code, so the tests and WorkshopVI-Setup.exe use it as is.
//
// Reads standard JSON (RFC 8259) into a tree; a UTF-8 byte order mark is skipped. Nesting deeper than 64 levels is
// refused, so a hostile file can't exhaust the stack. Errors name the line and column, for translators.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace workshop::json {

struct Value {
    enum class Type : uint8_t { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Value> a;
    std::vector<std::pair<std::string, Value>> o;  // in file order; a repeated key keeps every copy, get() finds the first

    bool isObject() const { return type == Type::Object; }
    bool isString() const { return type == Type::String; }
    const Value* get(std::string_view key) const {
        if (type != Type::Object) return nullptr;
        for (const auto& kv : o)
            if (kv.first == key) return &kv.second;
        return nullptr;
    }
    // The string member `key`, or `def` when there's none (or it isn't a string).
    std::string str(std::string_view key, std::string def = {}) const {
        const Value* v = get(key);
        return v && v->type == Type::String ? v->s : def;
    }
};

namespace detail {
class Parser {
public:
    explicit Parser(std::string_view t) : t_(t) {
        if (t_.size() >= 3 && uint8_t(t_[0]) == 0xEF && uint8_t(t_[1]) == 0xBB && uint8_t(t_[2]) == 0xBF) p_ = 3;
    }
    bool parse(Value* out, std::string* why) {
        ws();
        if (!value(out, 0)) return fail(why);
        ws();
        if (p_ != t_.size()) { err_ = "unexpected text after the end"; return fail(why); }
        return true;
    }

private:
    std::string_view t_;
    size_t p_ = 0;
    std::string err_;

    bool fail(std::string* why) {
        if (!why) return false;
        size_t line = 1, col = 1;
        for (size_t i = 0; i < p_ && i < t_.size(); ++i) {
            if (t_[i] == '\n') { ++line; col = 1; }
            else if ((uint8_t(t_[i]) & 0xC0) != 0x80) ++col;  // count characters, not UTF-8 bytes
        }
        *why = "line " + std::to_string(line) + ", column " + std::to_string(col) + ": " + (err_.empty() ? "not valid JSON" : err_);
        return false;
    }
    void ws() {
        while (p_ < t_.size() && (t_[p_] == ' ' || t_[p_] == '\t' || t_[p_] == '\n' || t_[p_] == '\r')) ++p_;
    }
    bool lit(std::string_view w) {
        if (t_.substr(p_, w.size()) != w) { err_ = "unknown word"; return false; }
        p_ += w.size();
        return true;
    }
    bool value(Value* v, int depth) {
        if (depth > 64) { err_ = "nested too deep"; return false; }
        if (p_ >= t_.size()) { err_ = "the file ends too early"; return false; }
        const char c = t_[p_];
        if (c == '{') return object(v, depth);
        if (c == '[') return array(v, depth);
        if (c == '"') { v->type = Value::Type::String; return string(&v->s); }
        if (c == 't') { v->type = Value::Type::Bool; v->b = true; return lit("true"); }
        if (c == 'f') { v->type = Value::Type::Bool; v->b = false; return lit("false"); }
        if (c == 'n') { v->type = Value::Type::Null; return lit("null"); }
        if (c == '-' || (c >= '0' && c <= '9')) return number(v);
        err_ = "expected a value";
        return false;
    }
    bool object(Value* v, int depth) {
        v->type = Value::Type::Object;
        ++p_;
        ws();
        if (p_ < t_.size() && t_[p_] == '}') { ++p_; return true; }
        for (;;) {
            ws();
            if (p_ >= t_.size() || t_[p_] != '"') { err_ = "expected a \"key\" in quotes"; return false; }
            std::string key;
            if (!string(&key)) return false;
            ws();
            if (p_ >= t_.size() || t_[p_] != ':') { err_ = "expected ':' after the key"; return false; }
            ++p_;
            ws();
            Value item;
            if (!value(&item, depth + 1)) return false;
            v->o.emplace_back(std::move(key), std::move(item));
            ws();
            if (p_ < t_.size() && t_[p_] == ',') { ++p_; continue; }
            if (p_ < t_.size() && t_[p_] == '}') { ++p_; return true; }
            err_ = "expected ',' or '}' (a missing comma?)";
            return false;
        }
    }
    bool array(Value* v, int depth) {
        v->type = Value::Type::Array;
        ++p_;
        ws();
        if (p_ < t_.size() && t_[p_] == ']') { ++p_; return true; }
        for (;;) {
            ws();
            Value item;
            if (!value(&item, depth + 1)) return false;
            v->a.push_back(std::move(item));
            ws();
            if (p_ < t_.size() && t_[p_] == ',') { ++p_; continue; }
            if (p_ < t_.size() && t_[p_] == ']') { ++p_; return true; }
            err_ = "expected ',' or ']'";
            return false;
        }
    }
    bool number(Value* v) {
        const size_t start = p_;
        if (t_[p_] == '-') ++p_;
        auto digits = [&] {
            const size_t s = p_;
            while (p_ < t_.size() && t_[p_] >= '0' && t_[p_] <= '9') ++p_;
            return p_ > s;
        };
        if (!digits()) { err_ = "bad number"; return false; }
        if (p_ < t_.size() && t_[p_] == '.') { ++p_; if (!digits()) { err_ = "bad number"; return false; } }
        if (p_ < t_.size() && (t_[p_] == 'e' || t_[p_] == 'E')) {
            ++p_;
            if (p_ < t_.size() && (t_[p_] == '+' || t_[p_] == '-')) ++p_;
            if (!digits()) { err_ = "bad number"; return false; }
        }
        v->type = Value::Type::Number;
        v->n = std::strtod(std::string(t_.substr(start, p_ - start)).c_str(), nullptr);
        return true;
    }
    static void utf8(std::string* out, uint32_t cp) {
        if (cp < 0x80) out->push_back(char(cp));
        else if (cp < 0x800) { out->push_back(char(0xC0 | (cp >> 6))); out->push_back(char(0x80 | (cp & 0x3F))); }
        else if (cp < 0x10000) {
            out->push_back(char(0xE0 | (cp >> 12)));
            out->push_back(char(0x80 | ((cp >> 6) & 0x3F)));
            out->push_back(char(0x80 | (cp & 0x3F)));
        } else {
            out->push_back(char(0xF0 | (cp >> 18)));
            out->push_back(char(0x80 | ((cp >> 12) & 0x3F)));
            out->push_back(char(0x80 | ((cp >> 6) & 0x3F)));
            out->push_back(char(0x80 | (cp & 0x3F)));
        }
    }
    bool hex4(uint32_t* cp) {
        if (p_ + 4 > t_.size()) { err_ = "bad \\u escape"; return false; }
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = t_[p_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= uint32_t(c - '0');
            else if (c >= 'a' && c <= 'f') v |= uint32_t(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= uint32_t(c - 'A' + 10);
            else { err_ = "bad \\u escape"; return false; }
        }
        *cp = v;
        return true;
    }
    bool string(std::string* out) {
        ++p_;  // opening quote
        for (;;) {
            if (p_ >= t_.size()) { err_ = "a text has no closing quote"; return false; }
            const char c = t_[p_++];
            if (c == '"') return true;
            if (uint8_t(c) < 0x20) {
                --p_;
                err_ = c == '\n' ? "a line break inside a text: write \\n instead" : "a control character inside a text";
                return false;
            }
            if (c != '\\') { out->push_back(c); continue; }
            if (p_ >= t_.size()) { err_ = "a text has no closing quote"; return false; }
            const char e = t_[p_++];
            switch (e) {
            case '"': out->push_back('"'); break;
            case '\\': out->push_back('\\'); break;
            case '/': out->push_back('/'); break;
            case 'b': out->push_back('\b'); break;
            case 'f': out->push_back('\f'); break;
            case 'n': out->push_back('\n'); break;
            case 'r': out->push_back('\r'); break;
            case 't': out->push_back('\t'); break;
            case 'u': {
                uint32_t cp = 0;
                if (!hex4(&cp)) return false;
                if (cp >= 0xD800 && cp <= 0xDBFF) {  // a surrogate pair: the low half must follow
                    uint32_t lo = 0;
                    if (t_.substr(p_, 2) != "\\u") { err_ = "half of a \\u surrogate pair"; return false; }
                    p_ += 2;
                    if (!hex4(&lo) || lo < 0xDC00 || lo > 0xDFFF) { err_ = "half of a \\u surrogate pair"; return false; }
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                    err_ = "half of a \\u surrogate pair";
                    return false;
                }
                utf8(out, cp);
                break;
            }
            default:
                --p_;
                err_ = std::string("unknown escape \\") + e + " (write \\\\ for a backslash)";
                return false;
            }
        }
    }
};
}  // namespace detail

// Parses `text` into *out; false with the reason in *why (line and column first).
inline bool parse(std::string_view text, Value* out, std::string* why = nullptr) {
    *out = Value{};
    return detail::Parser(text).parse(out, why);
}

// Writes `s` as a JSON string literal (quotes included). Non-ASCII stays UTF-8, so files stay readable.
inline std::string quote(std::string_view s) {
    std::string out = "\"";
    for (const char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (uint8_t(c) < 0x20) {
                static const char* hex = "0123456789abcdef";
                out += "\\u00";
                out.push_back(hex[(uint8_t(c) >> 4) & 0xF]);
                out.push_back(hex[uint8_t(c) & 0xF]);
            } else {
                out.push_back(c);
            }
        }
    }
    return out + "\"";
}

}  // namespace workshop::json
