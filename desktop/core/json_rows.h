// Reads a JSON array of objects without building a tree: each field is handed to a callback as it is read, so a list of
// 100,000 channels never exists as 100,000 maps. Nested arrays and objects are skipped (their text is passed raw).
#pragma once
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>

namespace arm {

class JsonRows {
public:
    // row: index of the object; key: field name; value: the text (strings are unescaped, numbers/true/false are raw,
    // null is empty); kind: 's' string, 'n' number or literal, 'x' nested value (raw text).
    using Field = std::function<void(size_t row, std::string_view key, std::string_view value, char kind)>;

    // False (with *err set) when the text is not an array of objects. Rows read before the fault stay delivered.
    static bool parse(std::string_view text, const Field& on_field, std::string* err = nullptr) {
        JsonRows p(text, on_field);
        return p.run(err);
    }

private:
    JsonRows(std::string_view t, const Field& f) : s_(t), f_(f) {}
    std::string_view s_;
    const Field& f_;
    size_t i_ = 0;
    std::string err_;

    void ws() {
        while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\t' || s_[i_] == '\n' || s_[i_] == '\r')) i_++;
    }
    bool fail(const char* m) {
        if (err_.empty()) err_ = std::string(m) + " at offset " + std::to_string(i_);
        return false;
    }

    static void put_utf8(std::string& o, unsigned cp) {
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
        if (i_ + 4 > s_.size()) return false;
        v = 0;
        for (int k = 0; k < 4; k++) {
            char c = s_[i_ + k];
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
        i_ += 4;
        return true;
    }
    // At the opening quote. Fills out with the unescaped text.
    bool str(std::string& out) {
        out.clear();
        i_++;
        while (i_ < s_.size()) {
            char c = s_[i_];
            if (c == '"') {
                i_++;
                return true;
            }
            if (c != '\\') {
                size_t j = i_;
                while (j < s_.size() && s_[j] != '"' && s_[j] != '\\') j++;
                out.append(s_.data() + i_, j - i_);
                i_ = j;
                continue;
            }
            i_++;
            if (i_ >= s_.size()) break;
            char e = s_[i_++];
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
                if (cp >= 0xD800 && cp < 0xDC00 && i_ + 1 < s_.size() && s_[i_] == '\\' && s_[i_ + 1] == 'u') {
                    size_t save = i_;
                    i_ += 2;
                    unsigned lo;
                    if (hex4(lo) && lo >= 0xDC00 && lo < 0xE000)
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    else
                        i_ = save;
                }
                put_utf8(out, cp);
                break;
            }
            default: return fail("bad escape");
            }
        }
        return fail("unterminated string");
    }
    // Past a nested array or object; returns its raw text.
    bool skip_nested(std::string_view& raw) {
        size_t start = i_;
        int depth = 0;
        while (i_ < s_.size()) {
            char c = s_[i_];
            if (c == '"') {
                i_++;
                while (i_ < s_.size() && s_[i_] != '"') i_ += (s_[i_] == '\\') ? 2 : 1;
                if (i_ >= s_.size()) return fail("unterminated string");
                i_++;
                continue;
            }
            if (c == '{' || c == '[')
                depth++;
            else if (c == '}' || c == ']') {
                depth--;
                if (depth == 0) {
                    i_++;
                    raw = s_.substr(start, i_ - start);
                    return true;
                }
            }
            i_++;
        }
        return fail("unterminated value");
    }

    bool run(std::string* err) {
        bool ok = body();
        if (!ok && err) *err = err_;
        return ok;
    }
    bool body() {
        ws();
        if (i_ >= s_.size() || s_[i_] != '[') return fail("expected [");
        i_++;
        ws();
        if (i_ < s_.size() && s_[i_] == ']') return true;
        std::string key, val;
        size_t row = 0;
        for (;;) {
            ws();
            if (i_ >= s_.size() || s_[i_] != '{') return fail("expected {");
            i_++;
            ws();
            if (i_ < s_.size() && s_[i_] == '}') {
                i_++;
            } else
                for (;;) {
                    ws();
                    if (i_ >= s_.size() || s_[i_] != '"') return fail("expected a field name");
                    if (!str(key)) return false;
                    ws();
                    if (i_ >= s_.size() || s_[i_] != ':') return fail("expected :");
                    i_++;
                    ws();
                    if (i_ >= s_.size()) return fail("value missing");
                    char c = s_[i_];
                    if (c == '"') {
                        if (!str(val)) return false;
                        f_(row, key, val, 's');
                    } else if (c == '{' || c == '[') {
                        std::string_view raw;
                        if (!skip_nested(raw)) return false;
                        f_(row, key, raw, 'x');
                    } else {
                        size_t j = i_;
                        while (j < s_.size() && s_[j] != ',' && s_[j] != '}' && s_[j] != ']' && s_[j] != ' ' && s_[j] != '\n' &&
                               s_[j] != '\r' && s_[j] != '\t')
                            j++;
                        std::string_view tok = s_.substr(i_, j - i_);
                        i_ = j;
                        if (tok.empty()) return fail("bad value");
                        f_(row, key, tok == "null" ? std::string_view() : tok, 'n');
                    }
                    ws();
                    if (i_ >= s_.size()) return fail("object not closed");
                    if (s_[i_] == ',') {
                        i_++;
                        continue;
                    }
                    if (s_[i_] == '}') {
                        i_++;
                        break;
                    }
                    return fail("expected , or }");
                }
            row++;
            ws();
            if (i_ >= s_.size()) return fail("array not closed");
            if (s_[i_] == ',') {
                i_++;
                continue;
            }
            if (s_[i_] == ']') {
                i_++;
                return true;
            }
            return fail("expected , or ]");
        }
    }
};

}  // namespace arm
