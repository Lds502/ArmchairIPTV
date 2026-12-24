// A JSON value that keeps object keys in the order they were written (as Python's dict does), so a file this
// program writes reads back in the same order, and a file Python wrote is read without losing anything.
#pragma once
#include "platform.h"
#include <charconv>
#include <cstdlib>
#include <cstdio>
#include <cmath>
#include <cstdint>
#include <optional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace arm {

class Json {
public:
    enum Type { Null, Bool, Int, Double, String, Array, Object };
    using ArrayT = std::vector<Json>;
    using ObjectT = std::vector<std::pair<std::string, Json>>;

    Json() = default;
    Json(std::nullptr_t) {}
    Json(bool b) : t_(Bool), i_(b) {}
    Json(int v) : t_(Int), i_(v) {}
    Json(int64_t v) : t_(Int), i_(v) {}
    Json(double d) : t_(Double), d_(d) {}
    Json(const char* s) : t_(String) {
        if (*s) p_ = std::make_shared<std::string>(s);
    }
    Json(std::string s) : t_(String) {
        if (!s.empty()) p_ = std::make_shared<std::string>(std::move(s));
    }
    Json(std::string_view s) : t_(String) {
        if (!s.empty()) p_ = std::make_shared<std::string>(s);
    }
    // A whole number beyond 64 bits (Python's int has no limit): kept as its digits, written back as they were.
    static Json big(std::string digits) {
        bool neg = !digits.empty() && digits[0] == '-';
        size_t a = neg || (!digits.empty() && digits[0] == '+') ? 1 : 0;
        while (a + 1 < digits.size() && digits[a] == '0') a++;
        std::string d = digits.substr(a);
        Json j;
        j.t_ = Int;
        if (d.size() < 19 || (d.size() == 19 && d <= (neg ? "9223372036854775808" : "9223372036854775807"))) {
            j.i_ = std::stoll((neg ? "-" : "") + d);
            return j;
        }
        j.i_ = neg ? INT64_MIN : INT64_MAX;
        j.p_ = std::make_shared<std::string>((neg && d != "0" ? "-" : "") + d);
        return j;
    }
    bool is_big() const { return t_ == Int && p_ != nullptr; }
    const std::string& big_digits() const { return S(); }
    static Json array() {
        Json j;
        j.t_ = Array;
        return j;
    }
    static Json object() {
        Json j;
        j.t_ = Object;
        return j;
    }

    Type type() const { return t_; }
    bool is_null() const { return t_ == Null; }
    bool is_bool() const { return t_ == Bool; }
    bool is_int() const { return t_ == Int; }
    bool is_number() const { return t_ == Int || t_ == Double; }
    bool is_string() const { return t_ == String; }
    bool is_array() const { return t_ == Array; }
    bool is_object() const { return t_ == Object; }

    const std::string& str() const { return S(); }
    int64_t integer() const { return t_ == Double ? static_cast<int64_t>(d_) : i_; }
    double number() const { return t_ == Double ? d_ : is_big() ? std::strtod(S().c_str(), nullptr) : static_cast<double>(i_); }
    bool boolean() const { return (t_ == Bool || t_ == Int) && i_ != 0; }
    const ArrayT& items() const { return A(); }
    ArrayT& items() { return Aw(); }
    const ObjectT& members() const { return O(); }
    ObjectT& members() { return Ow(); }

    // Python's truth value: empty, zero, null and false are false.
    bool truthy() const {
        switch (t_) {
        case Null: return false;
        case Bool:
        case Int: return i_ != 0;
        case Double: return d_ != 0.0;
        case String: return !S().empty();
        case Array: return !A().empty();
        case Object: return !O().empty();
        }
        return false;
    }

    // Object access. get() is null when the key is missing or this is not an object.
    const Json* find(std::string_view key) const {
        if (t_ != Object) return nullptr;
        for (const auto& kv : O())
            if (kv.first == key) return &kv.second;
        return nullptr;
    }
    Json* find(std::string_view key) {
        if (t_ != Object) return nullptr;
        for (auto& kv : Ow())
            if (kv.first == key) return &kv.second;  // (a copy shared with others is made private first)
        return nullptr;
    }
    Json get(std::string_view key) const {
        const Json* p = find(key);
        return p ? *p : Json();
    }
    std::string get_string(std::string_view key, std::string_view fallback = "") const {
        const Json* p = find(key);
        return p && p->is_string() ? p->str() : std::string(fallback);
    }
    bool has(std::string_view key) const { return find(key) != nullptr; }
    // Sets a key: replaces in place (keeping its position) or appends.
    Json& set(std::string_view key, Json v) {
        if (t_ == Null) t_ = Object;
        if (Json* p = find(key)) {
            *p = std::move(v);
            return *p;
        }
        Ow().emplace_back(std::string(key), std::move(v));
        return Ow().back().second;
    }
    bool erase(std::string_view key) {
        if (t_ != Object) return false;
        ObjectT& o = Ow();
        for (auto it = o.begin(); it != o.end(); ++it)
            if (it->first == key) {
                o.erase(it);
                return true;
            }
        return false;
    }
    void push(Json v) {
        if (t_ == Null) t_ = Array;
        Aw().push_back(std::move(v));
    }
    const Json& at(size_t i) const {
        static const Json none;
        return i < A().size() ? A()[i] : none;
    }  // none (null) past the end
    size_t size() const { return t_ == Array ? A().size() : t_ == Object ? O().size() : 0; }

    // Python's ==, for the cases that matter here: 1 equals 1.0, text equals only text.
    bool operator==(const Json& b) const {
        if (is_number() && b.is_number()) {
            if (is_big() || b.is_big()) return t_ == Int && b.t_ == Int && S() == b.S() && i_ == b.i_;
            return (t_ == Int && b.t_ == Int) ? i_ == b.i_ : number() == b.number();
        }
        if (t_ != b.t_) return false;
        switch (t_) {
        case Null: return true;
        case Bool: return i_ == b.i_;
        case String: return S() == b.S();
        case Array: return A() == b.A();
        case Object: {
            if (O().size() != b.O().size()) return false;
            for (const auto& kv : O()) {
                const Json* q = b.find(kv.first);
                if (!q || !(kv.second == *q)) return false;
            }
            return true;
        }
        default: return false;
        }
    }
    bool operator!=(const Json& b) const { return !(*this == b); }

    // ---- reading -------------------------------------------------------------------------------------------------
    static std::optional<Json> parse(std::string_view text, std::string* err = nullptr) {
        Parser p{text, 0, {}};
        p.ws();
        Json out;
        if (!p.value(out, 0)) {
            if (err) *err = p.err;
            return std::nullopt;
        }
        p.ws();
        if (p.i != text.size()) {
            if (err) *err = "extra text after the value";
            return std::nullopt;
        }
        return out;
    }

    // ---- writing -------------------------------------------------------------------------------------------------
    // Defaults match Python's json.dumps: ", " and ": " between items, non-ASCII written as \uXXXX.
    // compact=true matches separators=(",", ":").
    std::string dump(bool compact = false, bool ensure_ascii = true) const {
        std::string out;
        write(out, compact, ensure_ascii);
        return out;
    }

private:
    // A value that is copied shares what it holds (text, lists, objects) until one of the copies is changed: the lists the app
    // keeps in memory are copied around a good deal, and this keeps one copy of each. The cost of a scalar is 24 bytes.
    Type t_ = Null;
    union {
        int64_t i_ = 0;
        double d_;
    };
    std::shared_ptr<void> p_;  // String (and a number beyond 64 bits): std::string; Array: ArrayT; Object: ObjectT

    const std::string& S() const {
        static const std::string none;
        return p_ ? *static_cast<const std::string*>(p_.get()) : none;
    }
    const ArrayT& A() const {
        static const ArrayT none;
        return (p_ && t_ == Array) ? *static_cast<const ArrayT*>(p_.get()) : none;
    }
    const ObjectT& O() const {
        static const ObjectT none;
        return (p_ && t_ == Object) ? *static_cast<const ObjectT*>(p_.get()) : none;
    }
    ArrayT& Aw() {
        if (!p_)
            p_ = std::make_shared<ArrayT>();
        else if (p_.use_count() > 1)
            p_ = std::make_shared<ArrayT>(*static_cast<const ArrayT*>(p_.get()));
        return *static_cast<ArrayT*>(p_.get());
    }
    ObjectT& Ow() {
        if (!p_)
            p_ = std::make_shared<ObjectT>();
        else if (p_.use_count() > 1)
            p_ = std::make_shared<ObjectT>(*static_cast<const ObjectT*>(p_.get()));
        return *static_cast<ObjectT*>(p_.get());
    }

    struct Parser {
        std::string_view s;
        size_t i;
        std::string err;
        void ws() {
            while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++;
        }
        bool fail(const char* m) {
            if (err.empty()) err = std::string(m) + " at offset " + std::to_string(i);
            return false;
        }
        static void utf8(std::string& o, unsigned cp) {
            if (cp < 0x80)
                o += static_cast<char>(cp);
            else if (cp < 0x800) {
                o += static_cast<char>(0xC0 | (cp >> 6));
                o += static_cast<char>(0x80 | (cp & 0x3F));
            } else if (cp < 0x10000) {
                o += static_cast<char>(0xE0 | (cp >> 12));
                o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                o += static_cast<char>(0x80 | (cp & 0x3F));
            } else {
                o += static_cast<char>(0xF0 | (cp >> 18));
                o += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
                o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                o += static_cast<char>(0x80 | (cp & 0x3F));
            }
        }
        bool hex4(unsigned& v) {
            if (i + 4 > s.size()) return false;
            v = 0;
            for (int k = 0; k < 4; k++) {
                char c = s[i + k];
                v <<= 4;
                if (c >= '0' && c <= '9')
                    v |= static_cast<unsigned>(c - '0');
                else if (c >= 'a' && c <= 'f')
                    v |= static_cast<unsigned>(c - 'a' + 10);
                else if (c >= 'A' && c <= 'F')
                    v |= static_cast<unsigned>(c - 'A' + 10);
                else
                    return false;
            }
            i += 4;
            return true;
        }
        bool string(std::string& out) {
            out.clear();
            i++;
            while (i < s.size()) {
                char c = s[i];
                if (c == '"') {
                    i++;
                    return true;
                }
                if (c != '\\') {
                    out += c;
                    i++;
                    continue;
                }
                i++;
                if (i >= s.size()) break;
                char e = s[i++];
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
                    unsigned cp;
                    if (!hex4(cp)) return fail("bad \\u escape");
                    if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                        size_t save = i;
                        i += 2;
                        unsigned lo;
                        if (hex4(lo) && lo >= 0xDC00 && lo < 0xE000)
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        else
                            i = save;
                    }
                    utf8(out, cp);
                    break;
                }
                default: return fail("bad escape");
                }
            }
            return fail("unterminated string");
        }
        bool value(Json& out, int depth) {
            if (depth > 200) return fail("nested too deep");
            if (i >= s.size()) return fail("value missing");
            char c = s[i];
            if (c == '{') {
                out = Json::object();
                i++;
                ws();
                if (i < s.size() && s[i] == '}') {
                    i++;
                    return true;
                }
                for (;;) {
                    ws();
                    if (i >= s.size() || s[i] != '"') return fail("expected a field name");
                    std::string key;
                    if (!string(key)) return false;
                    ws();
                    if (i >= s.size() || s[i] != ':') return fail("expected :");
                    i++;
                    ws();
                    Json v;
                    if (!value(v, depth + 1)) return false;
                    out.set(key, std::move(v));  // a repeated key keeps the last value, as Python does
                    ws();
                    if (i < s.size() && s[i] == ',') {
                        i++;
                        continue;
                    }
                    if (i < s.size() && s[i] == '}') {
                        i++;
                        return true;
                    }
                    return fail("expected , or }");
                }
            }
            if (c == '[') {
                out = Json::array();
                i++;
                ws();
                if (i < s.size() && s[i] == ']') {
                    i++;
                    return true;
                }
                for (;;) {
                    ws();
                    Json v;
                    if (!value(v, depth + 1)) return false;
                    out.items().push_back(std::move(v));
                    ws();
                    if (i < s.size() && s[i] == ',') {
                        i++;
                        continue;
                    }
                    if (i < s.size() && s[i] == ']') {
                        i++;
                        return true;
                    }
                    return fail("expected , or ]");
                }
            }
            if (c == '"') {
                std::string v;
                if (!string(v)) return false;
                out = Json(std::move(v));
                return true;
            }
            if (s.compare(i, 4, "true") == 0) {
                out = Json(true);
                i += 4;
                return true;
            }
            if (s.compare(i, 5, "false") == 0) {
                out = Json(false);
                i += 5;
                return true;
            }
            if (s.compare(i, 4, "null") == 0) {
                out = Json();
                i += 4;
                return true;
            }
            if (s.compare(i, 3, "NaN") == 0 || s.compare(i, 8, "Infinity") == 0) return fail("NaN and Infinity are not kept");
            size_t j = i;
            bool real = false;
            if (j < s.size() && s[j] == '-') j++;
            size_t digits = j;
            while (j < s.size() && s[j] >= '0' && s[j] <= '9') j++;
            if (j == digits) return fail("bad value");
            if (j < s.size() && s[j] == '.') {
                real = true;
                j++;
                while (j < s.size() && s[j] >= '0' && s[j] <= '9') j++;
            }
            if (j < s.size() && (s[j] == 'e' || s[j] == 'E')) {
                real = true;
                j++;
                if (j < s.size() && (s[j] == '+' || s[j] == '-')) j++;
                while (j < s.size() && s[j] >= '0' && s[j] <= '9') j++;
            }
            std::string_view tok = s.substr(i, j - i);
            if (!real) {
                int64_t v = 0;
                auto r = std::from_chars(tok.data(), tok.data() + tok.size(), v);
                if (r.ec == std::errc() && r.ptr == tok.data() + tok.size()) {
                    out = Json(v);
                    i = j;
                    return true;
                }
                if (r.ec == std::errc::result_out_of_range) {
                    out = Json::big(std::string(tok));
                    i = j;
                    return true;
                }
            }
            double d = 0;
            auto r = std::from_chars(tok.data(), tok.data() + tok.size(), d);
            if (r.ec != std::errc() && r.ec != std::errc::result_out_of_range) return fail("bad number");
            out = Json(d);
            i = j;
            return true;
        }
    };

    static void put_string(std::string& o, const std::string& s, bool ascii) {
        o += '"';
        for (size_t k = 0; k < s.size();) {
            unsigned char c = static_cast<unsigned char>(s[k]);
            if (c == '"') {
                o += "\\\"";
                k++;
            } else if (c == '\\') {
                o += "\\\\";
                k++;
            } else if (c == '\n') {
                o += "\\n";
                k++;
            } else if (c == '\r') {
                o += "\\r";
                k++;
            } else if (c == '\t') {
                o += "\\t";
                k++;
            } else if (c == '\b') {
                o += "\\b";
                k++;
            } else if (c == '\f') {
                o += "\\f";
                k++;
            } else if (c < 0x20) {
                char b[8];
                std::snprintf(b, sizeof b, "\\u%04x", c);
                o += b;
                k++;
            } else if (c < 0x80 || !ascii) {
                o += static_cast<char>(c);
                k++;
            } else {
                unsigned cp = 0;
                int n = 0;
                if ((c & 0xE0) == 0xC0) {
                    cp = c & 0x1F;
                    n = 1;
                } else if ((c & 0xF0) == 0xE0) {
                    cp = c & 0x0F;
                    n = 2;
                } else if ((c & 0xF8) == 0xF0) {
                    cp = c & 0x07;
                    n = 3;
                } else {
                    o += "\\ufffd";
                    k++;
                    continue;
                }
                bool ok = true;
                for (int m = 1; m <= n; m++) {
                    if (k + m >= s.size() || (static_cast<unsigned char>(s[k + m]) & 0xC0) != 0x80) {
                        ok = false;
                        break;
                    }
                    cp = (cp << 6) | (static_cast<unsigned char>(s[k + m]) & 0x3F);
                }
                if (!ok) {
                    o += "\\ufffd";
                    k++;
                    continue;
                }
                k += n + 1;
                char b[16];
                if (cp >= 0x10000) {
                    unsigned v = cp - 0x10000;
                    std::snprintf(b, sizeof b, "\\u%04x\\u%04x", 0xD800 + (v >> 10), 0xDC00 + (v & 0x3FF));
                } else
                    std::snprintf(b, sizeof b, "\\u%04x", cp);
                o += b;
            }
        }
        o += '"';
    }
    void write(std::string& o, bool compact, bool ascii) const {
        switch (t_) {
        case Null: o += "null"; break;
        case Bool: o += i_ ? "true" : "false"; break;
        case Int: o += is_big() ? S() : std::to_string(i_); break;
        case Double: {
            if (!std::isfinite(d_)) {
                o += "null";
                break;
            }
            // repr()'s layout: positional for exponents -4..15, else d.ddde+XX
            char b[40];
            auto r = std::to_chars(b, b + sizeof b, d_, std::chars_format::scientific);
            std::string m(b, r.ptr);
            size_t e = m.find('e');
            int x = std::atoi(m.c_str() + e + 1);
            std::string mant = m.substr(0, e), digits, num;
            bool neg = mant[0] == '-';
            if (neg) mant.erase(0, 1);
            for (char c : mant)
                if (c != '.') digits += c;
            if (x >= -4 && x < 16) {
                if (x >= 0) {
                    std::string ip = digits.substr(0, std::min<size_t>(digits.size(), static_cast<size_t>(x) + 1));
                    while (ip.size() < static_cast<size_t>(x) + 1) ip += '0';
                    num =
                        ip + "." + (digits.size() > static_cast<size_t>(x) + 1 ? digits.substr(static_cast<size_t>(x) + 1) : "0");
                } else
                    num = "0." + std::string(static_cast<size_t>(-x - 1), '0') + digits;
            } else {
                char eb[16];
                std::snprintf(eb, sizeof eb, "e%c%02d", x < 0 ? '-' : '+', std::abs(x));
                num = digits.substr(0, 1) + (digits.size() > 1 ? "." + digits.substr(1) : "") + eb;
            }
            if (neg) num = "-" + num;
            o += num;
            break;
        }
        case String: put_string(o, S(), ascii); break;
        case Array: {
            o += '[';
            const ArrayT& a = A();
            for (size_t k = 0; k < a.size(); k++) {
                if (k) o += compact ? "," : ", ";
                a[k].write(o, compact, ascii);
            }
            o += ']';
            break;
        }
        case Object: {
            o += '{';
            const ObjectT& ob = O();
            for (size_t k = 0; k < ob.size(); k++) {
                if (k) o += compact ? "," : ", ";
                put_string(o, ob[k].first, ascii);
                o += compact ? ":" : ": ";
                ob[k].second.write(o, compact, ascii);
            }
            o += '}';
            break;
        }
        }
    }
};

}  // namespace arm
