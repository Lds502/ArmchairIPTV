// Nerd's per-source address rewrite rules (core/url_rewrite.py): the rule list, the "safe by construction" test for a
// regular expression, its cost estimate, and the rewrite itself.
//
// The Python reads the expression with the standard library's own parser (re._parser) and refuses anything that could
// backtrack without end. This port does the same in three steps:
//   1. a reader for Python's regular-expression syntax that builds the same tree as re._parser (same optimisations, same
//      error texts and positions),
//   2. the Python checks on that tree (parts, steps, probes), line for line,
//   3. matching with PCRE2 instead of Python's re: the tree is written out as a PCRE2 pattern whose meaning is Python's
//      (Python's \d \w \s \b, ^ and $ rules, case folding), and run with hard match, depth and memory limits, so a pattern
//      that gets past the checks still cannot hang the app. Python's re.sub rules (an empty match right after a match,
//      group references in the replacement) are done by hand.
//
// Differences from the Python, all on purpose or unavoidable:
//   * \N{NAME} (a character by its Unicode name) needs the Unicode name table; it is refused with its own message.
//   * identifiers (group names) are judged by letters, digits and _ beyond ASCII, not the full XID tables.
//   * the timed last check (_too_slow) times PCRE2, not Python's re, so it can differ by a few ms either way; a match that
//     passes the limits below counts as fast, one that hits a limit is refused as "too slow".
//   * with the ASCII flag and IGNORECASE together, characters beyond ASCII still fold (PCRE2's UTF mode).
//   * a lone surrogate in a pattern (\ud800) can never match valid text; it is kept as a character that never matches.
#pragma once
#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>
#include <ctime>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <tuple>
#include "catalog_logic.h"
#include "platform.h"

namespace arm {
namespace rw {

using U = std::u32string;
using B128 = unsigned __int128;
using I128 = __int128;

constexpr long long MAXREPEAT = 4294967295LL;  // _sre.MAXREPEAT
constexpr int MAXGROUPS = 1073741823;
constexpr int F_I = 2, F_L = 4, F_M = 8, F_S = 16, F_U = 32, F_X = 64, F_A = 256, F_TYPE = 292, F_GLOBAL = 128;

constexpr size_t MAX_RULES = 20, MAX_PATTERN = 300, MAX_REPLACE = 2000, MAX_SUBJECT = 4096, MAX_ADDRESS = 16384;
constexpr long long MAX_STEPS = 500000000LL;
constexpr double SLOW_MS = 50.0;
constexpr int PROBE_LENGTHS[3] = {32, 128, 512};
// PCRE2's own limits, the hard stop under everything above (calls of its matcher; nested backtracking; KiB of heap).
constexpr uint32_t PCRE_MATCH_LIMIT = 60000000, PCRE_DEPTH_LIMIT = 200000, PCRE_HEAP_LIMIT_KIB = 32768;

inline const char* EMPTY_TEXT = "nothing to find";
inline const char* REPEAT_ONE_TEXT =
    "a repeat (*, +, ?, {m,n}) may only follow one character, class or . - not a group or alternatives like (…)+, which can hang the app";
inline const char* ALT_TEXT = "alternatives (a|b) may only be plain text";
inline const char* COSTLY_TEXT =
    "parts that can each match in many ways, one after another (like .*, \\w+ or x?), can hang the app on a long address - make them narrower ([^/]* instead of .*) or start the pattern with ^";

// ---- errors ------------------------------------------------------------------------------------------------------
// re.error (with a position) and the other errors the compile can raise (ValueError, OverflowError: no position).
struct ReError {
    std::string msg;
    long long pos = -1;
};

inline std::string enc(const U& u) {
    std::string o;
    for (char32_t c : u) put_utf8(o, static_cast<unsigned>(c));
    return o;
}
inline U dec(const std::string& s) {
    auto v = to_cps(s);
    return U(v.begin(), v.end());
}
inline bool printable_cp(char32_t c) {
    if (c < 0x20 || (c >= 0x7F && c <= 0xA0) || c == 0xAD) return false;
    if ((c >= 0x2000 && c <= 0x200F) || (c >= 0x2028 && c <= 0x202F) || (c >= 0x205F && c <= 0x206F)) return false;
    if (c == 0x3000 || c == 0xFEFF || c == 0x1680 || (c >= 0xD800 && c <= 0xF8FF)) return false;
    return true;
}
// repr() of a str.
inline std::string repr_u(const U& s) {
    bool sq = false, dq = false;
    for (char32_t c : s) {
        if (c == '\'') sq = true;
        if (c == '"') dq = true;
    }
    char q = (sq && !dq) ? '"' : '\'';
    std::string o(1, q);
    char buf[16];
    for (char32_t c : s) {
        if (c == static_cast<char32_t>(q) || c == '\\') {
            o += '\\';
            o += static_cast<char>(c);
        } else if (c == '\n')
            o += "\\n";
        else if (c == '\r')
            o += "\\r";
        else if (c == '\t')
            o += "\\t";
        else if (!printable_cp(c)) {
            if (c < 0x100)
                std::snprintf(buf, sizeof buf, "\\x%02x", static_cast<unsigned>(c));
            else if (c < 0x10000)
                std::snprintf(buf, sizeof buf, "\\u%04x", static_cast<unsigned>(c));
            else
                std::snprintf(buf, sizeof buf, "\\U%08x", static_cast<unsigned>(c));
            o += buf;
        } else
            put_utf8(o, static_cast<unsigned>(c));
    }
    return o + q;
}
inline bool is_ascii_u(const U& s) {
    for (char32_t c : s)
        if (c >= 128) return false;
    return true;
}
inline bool ascii_alpha(char32_t c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}
inline bool ascii_digit(char32_t c) {
    return c >= '0' && c <= '9';
}
inline bool oct_digit(char32_t c) {
    return c >= '0' && c <= '7';
}
inline bool hex_digit(char32_t c) {
    return ascii_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
inline bool alpha_cp(char32_t c) {
    return c < 128 ? ascii_alpha(c) : (is_word_cp(c) && c != 0xB2 && c != 0xB3 && c != 0xB9);
}
inline bool identifier_u(const U& s) {
    if (s.empty()) return false;
    for (size_t i = 0; i < s.size(); i++) {
        char32_t c = s[i];
        bool ok = c == '_' || alpha_cp(c) || (i > 0 && (ascii_digit(c) || (c >= 128 && is_word_cp(c))));
        if (!ok) return false;
    }
    return true;
}
inline bool decimal_ascii(const U& s) {
    if (s.empty()) return false;
    for (char32_t c : s)
        if (!ascii_digit(c)) return false;
    return true;
}
// int() of digits, saturated: returns false when it is at least `limit`.
inline bool small_int(const U& digits, long long limit, long long& out) {
    size_t k = 0;
    while (k + 1 < digits.size() && digits[k] == '0') k++;
    if (digits.size() - k > 12) return false;
    long long v = 0;
    for (size_t i = k; i < digits.size(); i++) v = v * 10 + (digits[i] - '0');
    out = v;
    return v < limit;
}

// ---- the tokenizer (re._parser.Tokenizer) --------------------------------------------------------------------------
struct Src {
    U s;
    size_t index = 0;
    U next;
    bool has = false;
    explicit Src(U str) : s(std::move(str)) { advance(); }
    void advance() {
        if (index >= s.size()) {
            has = false;
            next.clear();
            return;
        }
        char32_t c = s[index];
        U tok(1, c);
        if (c == '\\') {
            index++;
            if (index >= s.size()) throw ReError{"bad escape (end of pattern)", static_cast<long long>(s.size()) - 1};
            tok.push_back(s[index]);
        }
        index++;
        next = tok;
        has = true;
    }
    bool is(char32_t c) const { return has && next.size() == 1 && next[0] == c; }
    bool in_digits() const { return has && next.size() == 1 && ascii_digit(next[0]); }
    bool match(char32_t c) {
        if (is(c)) {
            advance();
            return true;
        }
        return false;
    }
    U get() {
        U t = next;
        advance();
        return t;
    }  // only where `has`
    template <class F> U getwhile(int n, F ok) {
        U r;
        for (int i = 0; i < n; i++) {
            if (!has || next.size() != 1 || !ok(next[0])) break;
            r += next;
            advance();
        }
        return r;
    }
    long long tell() const { return static_cast<long long>(index) - static_cast<long long>(next.size()); }
    void seek(size_t i) {
        index = i;
        advance();
    }
    ReError error(const std::string& msg, long long offset = 0) const { return ReError{msg, tell() - offset}; }
    U getuntil(char32_t terminator, const char* name) {
        U result;
        while (true) {
            bool had = has;
            U c = next;
            advance();
            if (!had) {
                if (result.empty()) throw error(std::string("missing ") + name);
                throw error(std::string("missing ") + enc(U(1, terminator)) + ", unterminated name",
                            static_cast<long long>(result.size()));
            }
            if (c.size() == 1 && c[0] == terminator) {
                if (result.empty()) throw error(std::string("missing ") + name, 1);
                break;
            }
            result += c;
        }
        return result;
    }
    void checkgroupname(const U& name, long long offset) const {
        if (!identifier_u(name))
            throw error("bad character in group name " + repr_u(name), static_cast<long long>(name.size()) + offset);
    }
};

// ---- the tree (re._parser's opcodes) ---------------------------------------------------------------------------------
enum Op {
    LITERAL,
    NOT_LITERAL,
    ANY,
    OP_IN,
    AT,
    SUBPATTERN,
    BRANCH,
    MAX_REPEAT,
    MIN_REPEAT,
    POSSESSIVE_REPEAT,
    GROUPREF,
    GROUPREF_EXISTS,
    ASSERT,
    ASSERT_NOT,
    ATOMIC_GROUP,
    FAILURE
};
enum SOp { S_NEGATE, S_LITERAL, S_RANGE, S_CATEGORY };
enum Cat { C_DIGIT, C_NOT_DIGIT, C_WORD, C_NOT_WORD, C_SPACE, C_NOT_SPACE };
enum At { AT_BEGINNING, AT_END, AT_BEGINNING_STRING, AT_END_STRING, AT_BOUNDARY, AT_NON_BOUNDARY };

struct SetItem {
    SOp op;
    long long a = 0, b = 0;
    bool operator==(const SetItem& o) const { return op == o.op && a == o.a && b == o.b; }
};
struct Node;
using Seq = std::vector<Node>;
struct Node {
    Op op = LITERAL;
    long long a = 0, b = 0;    // LITERAL/NOT_LITERAL: code; AT: kind; GROUPREF: group; repeats: min, max; ASSERT*: direction;
                               // SUBPATTERN: group (-1: none); GROUPREF_EXISTS: group
    int add = 0, del = 0;      // SUBPATTERN's flags
    std::vector<SetItem> set;  // OP_IN
    Seq sub;                   // SUBPATTERN, repeats, ASSERT*, ATOMIC_GROUP, GROUPREF_EXISTS (yes branch)
    std::vector<Seq> alts;     // BRANCH; GROUPREF_EXISTS: the "no" branch when has_no
    bool has_no = false;
};
// Python compares two tree items with ==: values for the simple ones; one that holds a sub-pattern object is never equal
// to another (each is its own object).
inline bool same_item(const Node& x, const Node& y) {
    if (x.op != y.op) return false;
    switch (x.op) {
    case LITERAL:
    case NOT_LITERAL:
    case AT:
    case GROUPREF: return x.a == y.a;
    case ANY:
    case FAILURE: return true;
    case OP_IN: return x.set == y.set;
    default: return false;
    }
}

struct State {
    int flags = 0;
    std::vector<std::pair<U, int>> groupdict;
    std::vector<std::optional<std::pair<I128, I128>>> groupwidths{std::nullopt};
    std::optional<int> lookbehindgroups;
    std::vector<std::pair<long long, long long>> grouprefpos;
    int groups() const { return static_cast<int>(groupwidths.size()); }
    std::optional<int> lookup(const U& name) const {
        for (auto& kv : groupdict)
            if (kv.first == name) return kv.second;
        return std::nullopt;
    }
    bool checkgroup(long long gid) const { return gid < groups() && groupwidths[static_cast<size_t>(gid)].has_value(); }
    void checklookbehindgroup(long long gid, const Src& src) const {
        if (lookbehindgroups) {
            if (!checkgroup(gid)) throw src.error("cannot refer to an open group");
            if (gid >= *lookbehindgroups) throw src.error("cannot refer to group defined in the same lookbehind subpattern");
        }
    }
};

inline const I128 MAXWIDTH = static_cast<I128>(1) << 64;
inline std::pair<I128, I128> getwidth(const Seq& seq, const State& st) {
    I128 lo = 0, hi = 0;
    for (const Node& n : seq) {
        switch (n.op) {
        case BRANCH: {
            I128 i = MAXWIDTH, j = 0;
            for (const Seq& a : n.alts) {
                auto w = getwidth(a, st);
                i = std::min(i, w.first);
                j = std::max(j, w.second);
            }
            lo += i;
            hi += j;
            break;
        }
        case ATOMIC_GROUP:
        case SUBPATTERN: {
            auto w = getwidth(n.sub, st);
            lo += w.first;
            hi += w.second;
            break;
        }
        case MAX_REPEAT:
        case MIN_REPEAT:
        case POSSESSIVE_REPEAT: {
            auto w = getwidth(n.sub, st);
            lo += w.first * n.a;
            if (n.b == MAXREPEAT && w.second)
                hi = MAXWIDTH;
            else
                hi += w.second * n.b;
            break;
        }
        case LITERAL:
        case NOT_LITERAL:
        case ANY:
        case OP_IN:
            lo += 1;
            hi += 1;
            break;
        case GROUPREF: {
            auto w = *st.groupwidths[static_cast<size_t>(n.a)];
            lo += w.first;
            hi += w.second;
            break;
        }
        case GROUPREF_EXISTS: {
            auto w = getwidth(n.sub, st);
            I128 i = w.first, j = w.second;
            if (n.has_no) {
                auto w2 = getwidth(n.alts[0], st);
                i = std::min(i, w2.first);
                j = std::max(j, w2.second);
            } else
                i = 0;
            lo += i;
            hi += j;
            break;
        }
        default: break;
        }
        if (lo > MAXWIDTH) lo = MAXWIDTH;
        if (hi > MAXWIDTH) hi = MAXWIDTH;
    }
    return {std::min(lo, MAXWIDTH), std::min(hi, MAXWIDTH)};
}

// ---- the parser (re._parser.parse) -----------------------------------------------------------------------------------
struct Code {
    bool in = false;  // a category (\d ...): `item` is it; otherwise a literal character
    SetItem item{S_LITERAL, 0, 0};
};

inline bool escape_char(char32_t c, char32_t& out) {  // ESCAPES: \a \b \f \n \r \t \v \\ ...
    switch (c) {
    case 'a': out = 7; return true;
    case 'b': out = 8; return true;
    case 'f': out = 12; return true;
    case 'n': out = 10; return true;
    case 'r': out = 13; return true;
    case 't': out = 9; return true;
    case 'v': out = 11; return true;
    case '\\': out = 92; return true;
    default: return false;
    }
}
inline bool category_of(char32_t c, Cat& out) {
    switch (c) {
    case 'd': out = C_DIGIT; return true;
    case 'D': out = C_NOT_DIGIT; return true;
    case 'w': out = C_WORD; return true;
    case 'W': out = C_NOT_WORD; return true;
    case 's': out = C_SPACE; return true;
    case 'S': out = C_NOT_SPACE; return true;
    default: return false;
    }
}
inline long long hex_value(const U& digits) {
    long long v = 0;
    for (char32_t c : digits) v = v * 16 + (ascii_digit(c) ? c - '0' : (c | 0x20) - 'a' + 10);
    return v;
}
inline long long oct_value(const U& digits) {
    long long v = 0;
    for (char32_t c : digits) v = v * 8 + (c - '0');
    return v;
}
[[noreturn]] inline void bad_escape(const Src& src, const U& esc) {
    throw src.error("bad escape " + enc(esc), static_cast<long long>(esc.size()));
}

// \N{NAME}: needs the Unicode name table, which this port does not carry.
[[noreturn]] inline void named_escape(Src& src) {
    if (!src.match('{')) throw src.error("missing {");
    U name = src.getuntil('}', "character name");
    throw src.error("a character by name (\\N{" + enc(name) + "}) is not supported here - write it as \\uXXXX",
                    static_cast<long long>(name.size() + 4));
}

inline Code class_escape(Src& src, U esc) {
    char32_t c1 = esc.size() > 1 ? esc[1] : 0;
    char32_t lit;
    if (escape_char(c1, lit)) return {false, {S_LITERAL, static_cast<long long>(lit), 0}};
    Cat cat;
    if (category_of(c1, cat)) return {true, {S_CATEGORY, cat, 0}};
    if (c1 == 'x') {
        esc += src.getwhile(2, hex_digit);
        if (esc.size() != 4) throw src.error("incomplete escape " + enc(esc), static_cast<long long>(esc.size()));
        return {false, {S_LITERAL, hex_value(esc.substr(2)), 0}};
    } else if (c1 == 'u') {
        esc += src.getwhile(4, hex_digit);
        if (esc.size() != 6) throw src.error("incomplete escape " + enc(esc), static_cast<long long>(esc.size()));
        return {false, {S_LITERAL, hex_value(esc.substr(2)), 0}};
    } else if (c1 == 'U') {
        esc += src.getwhile(8, hex_digit);
        if (esc.size() != 10) throw src.error("incomplete escape " + enc(esc), static_cast<long long>(esc.size()));
        long long v = hex_value(esc.substr(2));
        if (v > 0x10FFFF) bad_escape(src, esc);  // chr() raised ValueError: "bad escape"
        return {false, {S_LITERAL, v, 0}};
    } else if (c1 == 'N') {
        named_escape(src);
    } else if (oct_digit(c1)) {
        esc += src.getwhile(2, oct_digit);
        long long v = oct_value(esc.substr(1));
        if (v > 0377)
            throw src.error("octal escape value " + enc(esc) + " outside of range 0-0o377", static_cast<long long>(esc.size()));
        return {false, {S_LITERAL, v, 0}};
    } else if (ascii_digit(c1)) {
        bad_escape(src, esc);
    }
    if (esc.size() == 2) {
        if (ascii_alpha(c1)) bad_escape(src, esc);
        return {false, {S_LITERAL, static_cast<long long>(c1), 0}};
    }
    bad_escape(src, esc);
}

inline Node lit_node(long long c) {
    Node n;
    n.op = LITERAL;
    n.a = c;
    return n;
}

inline Node escape(Src& src, U esc, State& st) {
    char32_t c1 = esc.size() > 1 ? esc[1] : 0;
    Node n;
    Cat cat;
    if (category_of(c1, cat)) {
        n.op = OP_IN;
        n.set.push_back({S_CATEGORY, cat, 0});
        return n;
    }
    switch (c1) {
    case 'A':
        n.op = AT;
        n.a = AT_BEGINNING_STRING;
        return n;
    case 'b':
        n.op = AT;
        n.a = AT_BOUNDARY;
        return n;
    case 'B':
        n.op = AT;
        n.a = AT_NON_BOUNDARY;
        return n;
    case 'Z':
        n.op = AT;
        n.a = AT_END_STRING;
        return n;
    default: break;
    }
    char32_t lit;
    if (escape_char(c1, lit)) return lit_node(lit);
    if (c1 == 'x') {
        esc += src.getwhile(2, hex_digit);
        if (esc.size() != 4) throw src.error("incomplete escape " + enc(esc), static_cast<long long>(esc.size()));
        return lit_node(hex_value(esc.substr(2)));
    } else if (c1 == 'u') {
        esc += src.getwhile(4, hex_digit);
        if (esc.size() != 6) throw src.error("incomplete escape " + enc(esc), static_cast<long long>(esc.size()));
        return lit_node(hex_value(esc.substr(2)));
    } else if (c1 == 'U') {
        esc += src.getwhile(8, hex_digit);
        if (esc.size() != 10) throw src.error("incomplete escape " + enc(esc), static_cast<long long>(esc.size()));
        long long v = hex_value(esc.substr(2));
        if (v > 0x10FFFF) bad_escape(src, esc);
        return lit_node(v);
    } else if (c1 == 'N') {
        named_escape(src);
    } else if (c1 == '0') {
        esc += src.getwhile(2, oct_digit);
        return lit_node(oct_value(esc.substr(1)));
    } else if (ascii_digit(c1)) {
        if (src.in_digits()) {
            esc += src.get();
            if (oct_digit(esc[1]) && oct_digit(esc[2]) && src.has && src.next.size() == 1 && oct_digit(src.next[0])) {
                esc += src.get();
                long long v = oct_value(esc.substr(1));
                if (v > 0377)
                    throw src.error("octal escape value " + enc(esc) + " outside of range 0-0o377",
                                    static_cast<long long>(esc.size()));
                return lit_node(v);
            }
        }
        long long group = 0;
        for (size_t i = 1; i < esc.size(); i++) group = group * 10 + (esc[i] - '0');
        if (group < st.groups()) {
            if (!st.checkgroup(group)) throw src.error("cannot refer to an open group", static_cast<long long>(esc.size()));
            st.checklookbehindgroup(group, src);
            n.op = GROUPREF;
            n.a = group;
            return n;
        }
        throw src.error("invalid group reference " + std::to_string(group), static_cast<long long>(esc.size()) - 1);
    }
    if (esc.size() == 2) {
        if (ascii_alpha(c1)) bad_escape(src, esc);
        return lit_node(c1);
    }
    bad_escape(src, esc);
}

inline std::vector<SetItem> uniq(const std::vector<SetItem>& v) {
    std::vector<SetItem> out;
    for (const auto& x : v)
        if (std::find(out.begin(), out.end(), x) == out.end()) out.push_back(x);
    return out;
}

inline Seq parse_sub(Src& src, State& st, int verbose, int nested);

inline char32_t flag_of(char32_t c) {  // FLAGS
    switch (c) {
    case 'i': return F_I;
    case 'L': return F_L;
    case 'm': return F_M;
    case 's': return F_S;
    case 'x': return F_X;
    case 'a': return F_A;
    case 'u': return F_U;
    default: return 0;
    }
}
inline bool is_flag(const U& t) {
    return t.size() == 1 && flag_of(t[0]) != 0;
}

// (?flags) / (?flags:...) / (?flags-flags:...): returns false for global flags (already in the state).
inline bool parse_flags(Src& src, State& st, U ch, int& add_out, int& del_out) {
    int add = 0, del = 0;
    if (!(ch.size() == 1 && ch[0] == '-')) {
        while (true) {
            int flag = flag_of(ch[0]);
            if (ch[0] == 'L') throw src.error("bad inline flags: cannot use 'L' flag with a str pattern");
            add |= flag;
            if ((flag & F_TYPE) && (add & F_TYPE) != flag)
                throw src.error("bad inline flags: flags 'a', 'u' and 'L' are incompatible");
            if (!src.has) throw src.error("missing -, : or )");
            ch = src.get();
            if (ch.size() == 1 && (ch[0] == ')' || ch[0] == '-' || ch[0] == ':')) break;
            if (!is_flag(ch))
                throw src.error((ch.size() == 1 && alpha_cp(ch[0])) ? "unknown flag" : "missing -, : or )",
                                static_cast<long long>(ch.size()));
        }
    }
    if (ch.size() == 1 && ch[0] == ')') {
        st.flags |= add;
        return false;
    }
    if (add & F_GLOBAL) throw src.error("bad inline flags: cannot turn on global flag", 1);
    if (ch.size() == 1 && ch[0] == '-') {
        if (!src.has) throw src.error("missing flag");
        ch = src.get();
        if (!is_flag(ch))
            throw src.error((ch.size() == 1 && alpha_cp(ch[0])) ? "unknown flag" : "missing flag",
                            static_cast<long long>(ch.size()));
        while (true) {
            int flag = flag_of(ch[0]);
            if (flag & F_TYPE) throw src.error("bad inline flags: cannot turn off flags 'a', 'u' and 'L'");
            del |= flag;
            if (!src.has) throw src.error("missing :");
            ch = src.get();
            if (ch.size() == 1 && ch[0] == ':') break;
            if (!is_flag(ch))
                throw src.error((ch.size() == 1 && alpha_cp(ch[0])) ? "unknown flag" : "missing :",
                                static_cast<long long>(ch.size()));
        }
    }
    if (del & F_GLOBAL) throw src.error("bad inline flags: cannot turn off global flag", 1);
    if (add & del) throw src.error("bad inline flags: flag turned on and off", 1);
    add_out = add;
    del_out = del;
    return true;
}

inline bool special_char(char32_t c) {
    return c == '.' || c == '\\' || c == '[' || c == '{' || c == '(' || c == ')' || c == '*' || c == '+' || c == '?' ||
           c == '^' || c == '$' || c == '|';
}
inline bool ws_char(char32_t c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}

inline Seq parse_seq(Src& src, State& st, int verbose, int nested, bool first) {
    Seq sp;
    while (true) {
        if (!src.has) break;
        U thisu = src.next;
        if (thisu.size() == 1 && (thisu[0] == '|' || thisu[0] == ')')) break;
        src.get();
        char32_t t0 = thisu[0];
        if (verbose) {
            if (thisu.size() == 1 && ws_char(t0)) continue;
            if (thisu.size() == 1 && t0 == '#') {
                while (true) {
                    if (!src.has) break;
                    U c = src.get();
                    if (c.size() == 1 && c[0] == '\n') break;
                }
                continue;
            }
        }
        if (t0 == '\\') {
            sp.push_back(escape(src, thisu, st));
        } else if (!special_char(t0)) {
            sp.push_back(lit_node(t0));
        } else if (t0 == '[') {
            long long here = src.tell() - 1;
            std::vector<SetItem> set;
            bool negate = src.match('^');
            while (true) {
                if (!src.has) throw src.error("unterminated character set", src.tell() - here);
                U cur = src.get();
                Code code1;
                if (cur.size() == 1 && cur[0] == ']' && !set.empty())
                    break;
                else if (cur[0] == '\\')
                    code1 = class_escape(src, cur);
                else
                    code1 = {false, {S_LITERAL, static_cast<long long>(cur[0]), 0}};
                if (src.match('-')) {
                    if (!src.has) throw src.error("unterminated character set", src.tell() - here);
                    U that = src.get();
                    if (that.size() == 1 && that[0] == ']') {
                        set.push_back(code1.item);
                        set.push_back({S_LITERAL, '-', 0});
                        break;
                    }
                    Code code2;
                    if (that[0] == '\\')
                        code2 = class_escape(src, that);
                    else
                        code2 = {false, {S_LITERAL, static_cast<long long>(that[0]), 0}};
                    if (code1.in || code2.in)
                        throw src.error("bad character range " + enc(cur) + "-" + enc(that),
                                        static_cast<long long>(cur.size() + 1 + that.size()));
                    long long lo = code1.item.a, hi = code2.item.a;
                    if (hi < lo)
                        throw src.error("bad character range " + enc(cur) + "-" + enc(that),
                                        static_cast<long long>(cur.size() + 1 + that.size()));
                    set.push_back({S_RANGE, lo, hi});
                } else {
                    set.push_back(code1.item);
                }
            }
            set = uniq(set);
            if (set.size() == 1 && set[0].op == S_LITERAL) {
                Node n;
                n.op = negate ? NOT_LITERAL : LITERAL;
                n.a = set[0].a;
                sp.push_back(n);
            } else {
                Node n;
                n.op = OP_IN;
                if (negate) n.set.push_back({S_NEGATE, 0, 0});
                for (auto& x : set) n.set.push_back(x);
                sp.push_back(n);
            }
        } else if (t0 == '*' || t0 == '+' || t0 == '?' || t0 == '{') {
            long long here = src.tell();
            long long mn, mx;
            if (t0 == '?') {
                mn = 0;
                mx = 1;
            } else if (t0 == '*') {
                mn = 0;
                mx = MAXREPEAT;
            } else if (t0 == '+') {
                mn = 1;
                mx = MAXREPEAT;
            } else {
                if (src.is('}')) {
                    sp.push_back(lit_node(t0));
                    continue;
                }
                mn = 0;
                mx = MAXREPEAT;
                U lo, hi;
                while (src.in_digits()) lo += src.get();
                if (src.match(',')) {
                    while (src.in_digits()) hi += src.get();
                } else
                    hi = lo;
                if (!src.match('}')) {
                    sp.push_back(lit_node(t0));
                    src.seek(static_cast<size_t>(here));
                    continue;
                }
                if (!lo.empty()) {
                    if (!small_int(lo, MAXREPEAT, mn)) throw ReError{"the repetition number is too large", -1};
                }
                if (!hi.empty()) {
                    if (!small_int(hi, MAXREPEAT, mx)) throw ReError{"the repetition number is too large", -1};
                    if (mx < mn) throw src.error("min repeat greater than max repeat", src.tell() - here);
                }
            }
            if (sp.empty() || sp.back().op == AT) throw src.error("nothing to repeat", src.tell() - here + 1);
            Op lop = sp.back().op;
            if (lop == MAX_REPEAT || lop == MIN_REPEAT || lop == POSSESSIVE_REPEAT)
                throw src.error("multiple repeat", src.tell() - here + 1);
            Seq item;
            if (lop == SUBPATTERN && sp.back().a < 0 && !sp.back().add && !sp.back().del)
                item = sp.back().sub;
            else
                item.push_back(sp.back());
            Node r;
            r.a = mn;
            r.b = mx;
            r.sub = std::move(item);
            if (src.match('?'))
                r.op = MIN_REPEAT;
            else if (src.match('+'))
                r.op = POSSESSIVE_REPEAT;
            else
                r.op = MAX_REPEAT;
            sp.back() = std::move(r);
        } else if (t0 == '.') {
            Node n;
            n.op = ANY;
            sp.push_back(n);
        } else if (t0 == '(') {
            long long start = src.tell() - 1;
            bool capture = true, atomic = false;
            std::optional<U> name;
            int add_flags = 0, del_flags = 0;
            if (src.match('?')) {
                if (!src.has) throw src.error("unexpected end of pattern");
                U ch = src.get();
                char32_t c0 = ch[0];
                bool one = ch.size() == 1;
                if (one && c0 == 'P') {
                    if (src.match('<')) {
                        name = src.getuntil('>', "group name");
                        src.checkgroupname(*name, 1);
                    } else if (src.match('=')) {
                        U nm = src.getuntil(')', "group name");
                        src.checkgroupname(nm, 1);
                        auto gid = st.lookup(nm);
                        if (!gid) throw src.error("unknown group name " + repr_u(nm), static_cast<long long>(nm.size()) + 1);
                        if (!st.checkgroup(*gid))
                            throw src.error("cannot refer to an open group", static_cast<long long>(nm.size()) + 1);
                        st.checklookbehindgroup(*gid, src);
                        Node n;
                        n.op = GROUPREF;
                        n.a = *gid;
                        sp.push_back(n);
                        continue;
                    } else {
                        if (!src.has) throw src.error("unexpected end of pattern");
                        U c2 = src.get();
                        throw src.error("unknown extension ?P" + enc(c2), static_cast<long long>(c2.size()) + 2);
                    }
                } else if (one && c0 == ':') {
                    capture = false;
                } else if (one && c0 == '#') {
                    while (true) {
                        if (!src.has) throw src.error("missing ), unterminated comment", src.tell() - start);
                        U c = src.get();
                        if (c.size() == 1 && c[0] == ')') break;
                    }
                    continue;
                } else if (one && (c0 == '=' || c0 == '!' || c0 == '<')) {
                    int dir = 1;
                    std::optional<int> lookbehindgroups;
                    if (c0 == '<') {
                        if (!src.has) throw src.error("unexpected end of pattern");
                        ch = src.get();
                        c0 = ch[0];
                        if (!(ch.size() == 1 && (c0 == '=' || c0 == '!')))
                            throw src.error("unknown extension ?<" + enc(ch), static_cast<long long>(ch.size()) + 2);
                        dir = -1;
                        lookbehindgroups = st.lookbehindgroups;
                        if (!lookbehindgroups) st.lookbehindgroups = st.groups();
                    }
                    Seq p = parse_sub(src, st, verbose, nested + 1);
                    if (dir < 0 && !lookbehindgroups) st.lookbehindgroups = std::nullopt;
                    if (!src.match(')')) throw src.error("missing ), unterminated subpattern", src.tell() - start);
                    Node n;
                    if (c0 == '=') {
                        n.op = ASSERT;
                        n.a = dir;
                        n.sub = std::move(p);
                    } else if (!p.empty()) {
                        n.op = ASSERT_NOT;
                        n.a = dir;
                        n.sub = std::move(p);
                    } else
                        n.op = FAILURE;
                    sp.push_back(std::move(n));
                    continue;
                } else if (one && c0 == '(') {
                    U condname = src.getuntil(')', "group name");
                    long long condgroup;
                    if (!decimal_ascii(condname)) {
                        src.checkgroupname(condname, 1);
                        auto g = st.lookup(condname);
                        if (!g)
                            throw src.error("unknown group name " + repr_u(condname),
                                            static_cast<long long>(condname.size()) + 1);
                        condgroup = *g;
                    } else {
                        long long cg;
                        bool small = small_int(condname, MAXGROUPS, cg);
                        if (small && cg == 0) throw src.error("bad group number", static_cast<long long>(condname.size()) + 1);
                        if (!small)
                            throw src.error("invalid group reference " + enc(condname),
                                            static_cast<long long>(condname.size()) + 1);
                        condgroup = cg;
                        bool seen = false;
                        for (auto& kv : st.grouprefpos)
                            if (kv.first == condgroup) seen = true;
                        if (!seen)
                            st.grouprefpos.push_back({condgroup, src.tell() - static_cast<long long>(condname.size()) - 1});
                    }
                    st.checklookbehindgroup(condgroup, src);
                    Seq yes = parse_seq(src, st, verbose, nested + 1, false);
                    Seq no;
                    bool has_no = false;
                    if (src.match('|')) {
                        no = parse_seq(src, st, verbose, nested + 1, false);
                        has_no = true;
                        if (src.is('|')) throw src.error("conditional backref with more than two branches");
                    }
                    if (!src.match(')')) throw src.error("missing ), unterminated subpattern", src.tell() - start);
                    Node n;
                    n.op = GROUPREF_EXISTS;
                    n.a = condgroup;
                    n.sub = std::move(yes);
                    n.has_no = has_no;
                    if (has_no) n.alts.push_back(std::move(no));
                    sp.push_back(std::move(n));
                    continue;
                } else if (one && c0 == '>') {
                    capture = false;
                    atomic = true;
                } else if (one && (is_flag(ch) || c0 == '-')) {
                    int a = 0, d = 0;
                    bool scoped = parse_flags(src, st, ch, a, d);
                    if (!scoped) {
                        if (!first || !sp.empty())
                            throw src.error("global flags not at the start of the expression", src.tell() - start);
                        verbose = st.flags & F_X;
                        continue;
                    }
                    add_flags = a;
                    del_flags = d;
                    capture = false;
                } else {
                    throw src.error("unknown extension ?" + enc(ch), static_cast<long long>(ch.size()) + 1);
                }
            }
            long long group = -1;
            if (capture) {
                int gid = st.groups();
                st.groupwidths.push_back(std::nullopt);
                if (st.groups() > MAXGROUPS)
                    throw src.error("too many groups", name ? static_cast<long long>(name->size()) + 1 : 1);
                if (name) {
                    auto old = st.lookup(*name);
                    if (old)
                        throw src.error("redefinition of group name " + repr_u(*name) + " as group " + std::to_string(gid) +
                                            "; was group " + std::to_string(*old),
                                        static_cast<long long>(name->size()) + 1);
                    st.groupdict.push_back({*name, gid});
                }
                group = gid;
            }
            int sub_verbose = ((verbose || (add_flags & F_X)) && !(del_flags & F_X)) ? F_X : 0;
            Seq p = parse_sub(src, st, sub_verbose, nested + 1);
            if (!src.match(')')) throw src.error("missing ), unterminated subpattern", src.tell() - start);
            if (group >= 0) st.groupwidths[static_cast<size_t>(group)] = getwidth(p, st);
            Node n;
            if (atomic) {
                n.op = ATOMIC_GROUP;
                n.sub = std::move(p);
            } else {
                n.op = SUBPATTERN;
                n.a = group;
                n.add = add_flags;
                n.del = del_flags;
                n.sub = std::move(p);
            }
            sp.push_back(std::move(n));
        } else if (t0 == '^') {
            Node n;
            n.op = AT;
            n.a = AT_BEGINNING;
            sp.push_back(n);
        } else if (t0 == '$') {
            Node n;
            n.op = AT;
            n.a = AT_END;
            sp.push_back(n);
        }
    }
    // unpack non-capturing groups
    for (size_t i = sp.size(); i-- > 0;) {
        if (sp[i].op == SUBPATTERN && sp[i].a < 0 && !sp[i].add && !sp[i].del) {
            Seq inner = std::move(sp[i].sub);
            sp.erase(sp.begin() + static_cast<long>(i));
            sp.insert(sp.begin() + static_cast<long>(i), inner.begin(), inner.end());
        }
    }
    return sp;
}

inline Seq parse_sub(Src& src, State& st, int verbose, int nested) {
    std::vector<Seq> items;
    while (true) {
        bool first = nested == 0 && items.empty();
        items.push_back(parse_seq(src, st, verbose, nested + 1, first));
        if (!src.match('|')) break;
        if (nested == 0) verbose = st.flags & F_X;
    }
    if (items.size() == 1) return std::move(items[0]);
    Seq subpattern;
    while (true) {  // a common prefix moves out of the branch
        const Node* prefix = nullptr;
        bool all = true;
        for (const Seq& item : items) {
            if (item.empty()) {
                all = false;
                break;
            }
            if (!prefix)
                prefix = &item[0];
            else if (!same_item(item[0], *prefix)) {
                all = false;
                break;
            }
        }
        if (!all) break;
        Node pre = items[0][0];
        for (Seq& item : items) item.erase(item.begin());
        subpattern.push_back(pre);
        continue;
    }
    std::vector<SetItem> set;  // a branch of single characters becomes a set
    bool as_set = true;
    for (const Seq& item : items) {
        if (item.size() != 1) {
            as_set = false;
            break;
        }
        const Node& n = item[0];
        if (n.op == LITERAL)
            set.push_back({S_LITERAL, n.a, 0});
        else if (n.op == OP_IN && !(n.set[0].op == S_NEGATE))
            for (auto& x : n.set) set.push_back(x);
        else {
            as_set = false;
            break;
        }
    }
    if (as_set) {
        Node n;
        n.op = OP_IN;
        n.set = uniq(set);
        subpattern.push_back(std::move(n));
        return subpattern;
    }
    Node b;
    b.op = BRANCH;
    b.alts = std::move(items);
    subpattern.push_back(std::move(b));
    return subpattern;
}

// What re.compile gives: the tree, the flags, the groups.
struct Pattern {
    Seq tree;
    int flags = 0;
    int groups = 0;
    std::vector<std::pair<U, int>> names;
};

inline void check_lookbehind(const Seq& seq, const State& st) {
    for (const Node& n : seq) {
        if ((n.op == ASSERT || n.op == ASSERT_NOT) && n.a < 0) {
            auto w = getwidth(n.sub, st);
            if (w.first != w.second) throw ReError{"look-behind requires fixed-width pattern", -1};
        }
        check_lookbehind(n.sub, st);
        for (const Seq& a : n.alts) check_lookbehind(a, st);
    }
}

// re.compile(pattern), as far as its errors go.
inline Pattern py_compile(const U& text) {
    Src src(text);
    State st;
    st.flags = 0;
    Seq p = parse_sub(src, st, 0, 0);
    if (!(st.flags & F_A))
        st.flags |= F_U;
    else if (st.flags & F_U)
        throw ReError{"ASCII and UNICODE flags are incompatible", -1};
    if (src.has) throw src.error("unbalanced parenthesis");
    for (auto& kv : st.grouprefpos)
        if (kv.first >= st.groups()) throw ReError{"invalid group reference " + std::to_string(kv.first), kv.second};
    check_lookbehind(p, st);
    Pattern out;
    out.tree = std::move(p);
    out.flags = st.flags;
    out.groups = st.groups() - 1;
    out.names = st.groupdict;
    return out;
}

// ---- the replacement (re._parser.parse_template) -----------------------------------------------------------------------
struct TItem {
    bool group = false;
    int index = 0;
    std::string lit;
};
using Template = std::vector<TItem>;

inline Template parse_template(const U& text, const Pattern& pat) {
    Template result;
    U literal;
    auto addliteral = [&] {
        TItem t;
        t.lit = enc(literal);
        result.push_back(t);
        literal.clear();
    };
    auto addgroup = [&](long long index) {
        if (index > pat.groups) throw ReError{"invalid group reference " + std::to_string(index), -1};
        addliteral();
        TItem t;
        t.group = true;
        t.index = static_cast<int>(index);
        result.push_back(t);
    };
    Src s(text);
    while (s.has) {
        U thisu = s.get();
        if (thisu[0] == '\\') {
            char32_t c = thisu[1];
            if (c == 'g') {
                if (!s.match('<')) throw s.error("missing <");
                U name = s.getuntil('>', "group name");
                long long index;
                if (!decimal_ascii(name)) {
                    s.checkgroupname(name, 1);
                    bool found = false;
                    index = 0;
                    for (auto& kv : pat.names)
                        if (kv.first == name) {
                            index = kv.second;
                            found = true;
                        }
                    if (!found) throw ReError{"unknown group name " + repr_u(name), -1};
                } else {
                    if (!small_int(name, MAXGROUPS, index))
                        throw s.error("invalid group reference " + enc(name), static_cast<long long>(name.size()) + 1);
                }
                addgroup(index);
            } else if (c == '0') {
                if (s.has && s.next.size() == 1 && oct_digit(s.next[0])) {
                    thisu += s.get();
                    if (s.has && s.next.size() == 1 && oct_digit(s.next[0])) thisu += s.get();
                }
                literal.push_back(static_cast<char32_t>(oct_value(thisu.substr(1)) & 0xff));
            } else if (ascii_digit(c)) {
                bool isoctal = false;
                if (s.in_digits()) {
                    thisu += s.get();
                    if (oct_digit(c) && oct_digit(thisu[2]) && s.has && s.next.size() == 1 && oct_digit(s.next[0])) {
                        thisu += s.get();
                        isoctal = true;
                        long long v = oct_value(thisu.substr(1));
                        if (v > 0377)
                            throw s.error("octal escape value " + enc(thisu) + " outside of range 0-0o377",
                                          static_cast<long long>(thisu.size()));
                        literal.push_back(static_cast<char32_t>(v));
                    }
                }
                if (!isoctal) {
                    long long g = 0;
                    for (size_t i = 1; i < thisu.size(); i++) g = g * 10 + (thisu[i] - '0');
                    addgroup(g);
                }
            } else {
                char32_t m;
                if (escape_char(c, m))
                    literal.push_back(m);
                else {
                    if (ascii_alpha(c)) throw s.error("bad escape " + enc(thisu), static_cast<long long>(thisu.size()));
                    literal += thisu;
                }
            }
        } else {
            literal += thisu;
        }
    }
    addliteral();
    return result;
}

// ---- what a regular expression is made of (url_rewrite._Chars and friends) ---------------------------------------------------
inline B128 bit(unsigned c) {
    return static_cast<B128>(1) << c;
}
inline B128 bits_of(const char* chars) {
    B128 o = 0;
    for (; *chars; chars++) o |= bit(static_cast<unsigned char>(*chars));
    return o;
}
inline const B128 ASCII_ALL = ~static_cast<B128>(0);
inline const B128 DIGITS_BITS = bits_of("0123456789");
inline const B128 LETTERS_BITS = bits_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ");
inline const B128 WORD_BITS = DIGITS_BITS | LETTERS_BITS | bits_of("_");
inline const B128 SPACE_UNICODE_BITS = bits_of("\t\n\v\f\r \x1c\x1d\x1e\x1f");
inline const B128 SPACE_ASCII_BITS = bits_of(" \t\n\r\f\v");

struct Chars {
    B128 ascii = 0;
    bool wide = false;
    bool exact = true;
    bool overlaps(const Chars& o) const { return (ascii & o.ascii) != 0 || (wide && o.wide); }
    Chars operator|(const Chars& o) const { return {ascii | o.ascii, wide || o.wide, exact && o.exact}; }
};
inline const Chars NOTHING{0, false, true};
inline const Chars EVERYTHING{ASCII_ALL, true, false};

inline Chars literal_chars(long long code, int flags) {
    bool fold = flags & F_I, uni = !(flags & F_A);
    if (code >= 128) return {fold ? LETTERS_BITS : 0, true, !fold};
    B128 bits = bit(static_cast<unsigned>(code));
    if (fold && ascii_alpha(static_cast<char32_t>(code))) {
        bits |= bit(static_cast<unsigned>(code ^ 0x20));
        return {bits, uni, true};
    }
    return {bits, false, true};
}
inline Chars range_chars(long long lo, long long hi, int flags) {
    Chars out = NOTHING;
    for (long long c = std::max(lo, 0LL); c <= std::min(hi, 127LL); c++) out = out | literal_chars(c, flags);
    if (hi >= 128) out = out | literal_chars(std::max(lo, 128LL), flags);
    return out;
}
inline Chars category_chars(long long cat, int flags) {
    bool uni = !(flags & F_A);
    B128 space = uni ? SPACE_UNICODE_BITS : SPACE_ASCII_BITS;
    switch (cat) {
    case C_DIGIT: return {DIGITS_BITS, uni, true};
    case C_NOT_DIGIT: return {ASCII_ALL & ~DIGITS_BITS, true, true};
    case C_WORD: return {WORD_BITS, uni, true};
    case C_NOT_WORD: return {ASCII_ALL & ~WORD_BITS, true, true};
    case C_SPACE: return {space, uni, true};
    case C_NOT_SPACE: return {ASCII_ALL & ~space, true, true};
    default: return EVERYTHING;
    }
}
inline Chars atom_chars(const Node& n, int flags) {
    switch (n.op) {
    case LITERAL: return literal_chars(n.a, flags);
    case NOT_LITERAL: return {n.a < 128 ? (ASCII_ALL & ~bit(static_cast<unsigned>(n.a))) : ASCII_ALL, true, !(flags & F_I)};
    case ANY: return {(flags & F_S) ? ASCII_ALL : (ASCII_ALL & ~bit('\n')), true, true};
    default: break;
    }
    bool negate = false;
    Chars out = NOTHING;
    for (const SetItem& it : n.set) {
        switch (it.op) {
        case S_NEGATE: negate = true; break;
        case S_LITERAL: out = out | literal_chars(it.a, flags); break;
        case S_RANGE: out = out | range_chars(it.a, it.b, flags); break;
        case S_CATEGORY: out = out | category_chars(it.a, flags); break;
        }
    }
    if (negate) {
        bool exact = out.exact && !(flags & F_I);
        return {exact ? (ASCII_ALL & ~out.ascii) : ASCII_ALL, true, false};
    }
    return out;
}

enum Kind { K_AT, K_ONE, K_REP, K_ALT };
struct Part {
    Kind kind = K_AT;
    Chars chars = NOTHING;
    long long lo = 1, hi = 1;
    bool has_lit = false;
    char32_t lit = 0;
    std::vector<U> alts;
    bool fold = false;
    bool possessive = false;
    bool start = false;
    Node atom;  // "one", "rep": its character
    int flags = 0;
};

struct Refused {
    std::string why;
};

inline bool is_atom_op(Op o) {
    return o == LITERAL || o == NOT_LITERAL || o == ANY || o == OP_IN;
}
inline const char* refused_text(Op o) {
    switch (o) {
    case GROUPREF: return "a backreference (\\1 in what to find) is not allowed";
    case GROUPREF_EXISTS: return "a conditional group (?(1)…) is not allowed";
    case ASSERT: return "a lookahead or lookbehind - (?=…), (?<=…) - is not allowed";
    case ASSERT_NOT: return "a lookahead or lookbehind - (?!…), (?<!…) - is not allowed";
    case ATOMIC_GROUP: return "an atomic group (?>…) is not allowed";
    case FAILURE: return "failure is not allowed";
    default: return "this is not allowed";
    }
}

inline void make_parts(const Seq& items, int flags, std::vector<Part>& out) {
    for (const Node& n : items) {
        bool fold = flags & F_I;
        if (is_atom_op(n.op)) {
            Part p;
            p.kind = K_ONE;
            p.chars = atom_chars(n, flags);
            p.fold = fold;
            if (n.op == LITERAL) {
                p.has_lit = true;
                p.lit = static_cast<char32_t>(n.a);
            }
            p.atom = n;
            p.flags = flags;
            out.push_back(std::move(p));
        } else if (n.op == AT) {
            Part p;
            p.kind = K_AT;
            p.lo = 0;
            p.hi = 0;
            p.start = n.a == AT_BEGINNING_STRING || (n.a == AT_BEGINNING && !(flags & F_M));
            out.push_back(std::move(p));
        } else if (n.op == SUBPATTERN) {
            make_parts(n.sub, (flags | n.add) & ~n.del, out);
        } else if (n.op == BRANCH) {
            std::vector<U> alts;
            for (const Seq& alt : n.alts) {
                U t;
                for (const Node& x : alt) {
                    if (x.op != LITERAL) throw Refused{ALT_TEXT};
                    t.push_back(static_cast<char32_t>(x.a));
                }
                alts.push_back(t);
            }
            Chars chars = NOTHING;
            for (const U& t : alts)
                if (!t.empty()) chars = chars | literal_chars(t[0], flags);
            size_t mn = alts[0].size(), mx = alts[0].size();
            for (const U& t : alts) {
                mn = std::min(mn, t.size());
                mx = std::max(mx, t.size());
            }
            Part p;
            p.kind = K_ALT;
            p.chars = chars;
            p.lo = static_cast<long long>(mn);
            p.hi = static_cast<long long>(mx);
            p.alts = alts;
            p.fold = fold;
            out.push_back(std::move(p));
        } else if (n.op == MAX_REPEAT || n.op == MIN_REPEAT || n.op == POSSESSIVE_REPEAT) {
            if (n.sub.size() != 1 || !is_atom_op(n.sub[0].op)) throw Refused{REPEAT_ONE_TEXT};
            const Node& a = n.sub[0];
            Part p;
            p.kind = K_REP;
            p.chars = atom_chars(a, flags);
            p.lo = n.a;
            p.hi = n.b;
            p.fold = fold;
            if (a.op == LITERAL) {
                p.has_lit = true;
                p.lit = static_cast<char32_t>(a.a);
            }
            p.possessive = n.op == POSSESSIVE_REPEAT;
            p.atom = a;
            p.flags = flags;
            out.push_back(std::move(p));
        } else {
            throw Refused{refused_text(n.op)};
        }
    }
}

// *text* as two of its characters compare: as it is, or in lower case when matched without regard to case; nullopt when
// that cannot be told.
inline std::optional<U> compared(const U& text, bool fold) {
    if (!fold) return text;
    if (!is_ascii_u(text)) return std::nullopt;
    U o = text;
    for (auto& c : o)
        if (c >= 'A' && c <= 'Z') c = c + 32;
    return o;
}
inline long long period(const U& s) {
    if (s.empty()) return 1;
    std::vector<size_t> fail(s.size(), 0);
    size_t k = 0;
    for (size_t i = 1; i < s.size(); i++) {
        while (k && s[i] != s[k]) k = fail[k - 1];
        if (s[i] == s[k]) k++;
        fail[i] = k;
    }
    return static_cast<long long>(s.size() - fail.back());
}
inline long long alt_ways(const Part& part) {
    std::vector<std::optional<U>> texts;
    for (const U& t : part.alts) texts.push_back(compared(t, part.fold));
    for (size_t i = 0; i < texts.size(); i++) {
        for (size_t j = 0; j < texts.size(); j++) {
            const auto& a = texts[i];
            const auto& b = texts[j];
            if (!a) return static_cast<long long>(texts.size());
            if (i != j && b && b->size() >= a->size() && b->compare(0, a->size(), *a) == 0)
                return static_cast<long long>(texts.size());
        }
    }
    return 1;
}

struct Follow {
    Chars chars = NOTHING;
    long long looked = 0;
    U text;
    std::vector<const Part*> run;
    size_t end = 0;
};
inline Follow follow(const std::vector<Part>& parts, size_t j) {
    Follow f;
    for (size_t k = j + 1; k < parts.size(); k++) {
        const Part& q = parts[k];
        f.looked++;
        if (q.kind == K_AT) continue;
        f.chars = f.chars | q.chars;
        if (q.lo > 0) break;
    }
    U text;
    bool fold = false;
    f.end = j + 1;
    for (size_t k = j + 1; k < parts.size(); k++) {
        const Part& q = parts[k];
        if (q.kind != K_AT && (q.kind != K_ONE || !q.has_lit)) break;
        f.end++;
        if (q.kind == K_ONE) {
            text.push_back(q.lit);
            fold = fold || q.fold;
            f.run.push_back(&q);
        }
    }
    auto c = compared(text, fold);
    f.text = c ? *c : U();
    return f;
}

constexpr I128 SAT = static_cast<I128>(1000000000000000000LL) * 1000000000000LL;
inline I128 sat(I128 v) {
    return v > SAT ? SAT : v;
}
inline I128 mul_sat(I128 a, I128 b) {
    if (a == 0 || b == 0) return 0;
    if (a > SAT / b) return SAT;
    return a * b;
}

inline I128 steps(const std::vector<Part>& parts, long long n = static_cast<long long>(MAX_SUBJECT), I128 cap = MAX_STEPS) {
    I128 total = 0, paths = 1;
    struct Spread {
        size_t end;
        I128 paths;
        std::vector<const Part*> run;
    };
    std::optional<Spread> spread;
    size_t N = parts.size();
    std::vector<char> free_(N + 1, 1);
    for (size_t j = N; j-- > 0;) free_[j] = free_[j + 1] && parts[j].kind != K_AT && parts[j].lo == 0;
    for (size_t j = 0; j < N; j++) {
        const Part& p = parts[j];
        if (free_[j]) {
            for (size_t k = j; k < N; k++) total += std::min(parts[k].hi, n) + 1;
            break;
        }
        if (p.kind == K_AT || p.kind == K_ONE) {
            total = sat(total + paths);
        } else if (p.kind == K_ALT) {
            long long sum = 0;
            for (const U& a : p.alts) sum += static_cast<long long>(a.size());
            total = sat(total + mul_sat(paths, sum + static_cast<long long>(p.alts.size())));
            paths = mul_sat(paths, alt_ways(p));
        } else {
            long long top = std::min(p.hi, n);
            long long span = std::max(top - std::min(p.lo, n), 0LL) + 1;
            Follow f = follow(parts, j);
            bool loose = span > 1 && !p.possessive && p.chars.overlaps(f.chars);
            if (free_[j + 1]) {
                total = sat(total + mul_sat(paths, std::min(p.lo, n) + 1) + top);
            } else {
                bool spread_ok = false;
                if (!loose && spread && spread->end == j) {
                    for (const Part* q : spread->run)
                        if (!q->chars.overlaps(p.chars)) spread_ok = true;
                }
                if (spread_ok) {
                    total = sat(total + mul_sat(mul_sat(spread->paths, n), 2 + f.looked) + mul_sat(paths, 2));
                } else {
                    long long extra = 1 + f.looked + (loose ? static_cast<long long>(f.text.size()) : 0);
                    total = sat(total + mul_sat(paths, top + span * extra));
                }
            }
            if (loose) {
                bool any_fold = false;
                for (const Part* q : f.run)
                    if (q->fold) any_fold = true;
                if (!f.run.empty() && !any_fold)
                    spread = Spread{f.end, paths, f.run};
                else
                    spread = std::nullopt;
                if (!f.text.empty())
                    paths = mul_sat(paths, std::min(span, n / period(f.text) + 1));
                else
                    paths = mul_sat(paths, span);
            }
        }
        if (total > cap) return total;
    }
    bool anchored = !parts.empty() && parts[0].kind == K_AT && parts[0].start;
    return (anchored ? total : total * (n + 1)) + n + 1;
}

// ---- PCRE2: the tree written out with Python's meaning ----------------------------------------------------------------------
inline std::string hexcode(long long c) {
    char buf[24];
    std::snprintf(buf, sizeof buf, "\\x{%llX}", static_cast<unsigned long long>(c));
    return buf;
}
inline bool surrogate(long long c) {
    return c >= 0xD800 && c <= 0xDFFF;
}
inline const char* NEVER = "(?:(?!))";
inline const char* ANYCHAR = "(?s:.)";
inline const char* SPACE_SET =
    "\\x{9}-\\x{D}\\x{1C}-\\x{20}\\x{85}\\x{A0}\\x{1680}\\x{2000}-\\x{200A}\\x{2028}\\x{2029}\\x{202F}\\x{205F}\\x{3000}";

inline std::string class_range(long long lo, long long hi) {
    std::string o;
    auto one = [&](long long a, long long b) {
        if (a > b) return;
        o += hexcode(a);
        if (b > a) {
            o += "-";
            o += hexcode(b);
        }
    };
    if (hi < 0xD800 || lo > 0xDFFF)
        one(lo, hi);
    else {
        one(lo, std::min(hi, 0xD7FFLL));
        one(std::max(lo, 0xE000LL), hi);
    }
    return o;
}

inline std::string emit_in(const std::vector<SetItem>& items, int flags) {
    bool ascii = flags & F_A, neg = false;
    std::string cls;
    std::vector<std::string> extra;
    for (const SetItem& it : items) {
        switch (it.op) {
        case S_NEGATE: neg = true; break;
        case S_LITERAL:
            if (!surrogate(it.a)) cls += hexcode(it.a);
            break;
        case S_RANGE: cls += class_range(it.a, it.b); break;
        case S_CATEGORY:
            switch (it.a) {
            case C_DIGIT: cls += ascii ? "0-9" : "\\p{Nd}"; break;
            case C_NOT_DIGIT: cls += ascii ? "\\D" : "\\P{Nd}"; break;
            case C_WORD: cls += ascii ? "A-Za-z0-9_" : "\\p{L}\\p{N}_"; break;
            case C_NOT_WORD:
                if (ascii)
                    cls += "\\W";
                else
                    extra.push_back("(?:(?![\\p{L}\\p{N}_])(?s:.))");
                break;
            case C_SPACE: cls += ascii ? "\\x{9}-\\x{D}\\x{20}" : SPACE_SET; break;
            case C_NOT_SPACE:
                if (ascii)
                    cls += "\\S";
                else
                    extra.push_back(std::string("(?:(?![") + SPACE_SET + "])(?s:.))");
                break;
            }
            break;
        }
    }
    std::vector<std::string> alts;
    if (!cls.empty()) alts.push_back("[" + cls + "]");
    for (auto& e : extra) alts.push_back(e);
    if (alts.empty()) return neg ? ANYCHAR : NEVER;
    if (neg && extra.empty()) return "[^" + cls + "]";
    std::string joined;
    for (size_t i = 0; i < alts.size(); i++) joined += (i ? "|" : "") + alts[i];
    if (!neg) return alts.size() == 1 ? alts[0] : "(?:" + joined + ")";
    return "(?:(?!(?:" + joined + "))(?s:.))";
}

inline std::string emit_atom(const Node& n, int flags) {
    std::string s;
    switch (n.op) {
    case LITERAL: s = surrogate(n.a) ? NEVER : hexcode(n.a); break;
    case NOT_LITERAL: s = surrogate(n.a) ? ANYCHAR : "[^" + hexcode(n.a) + "]"; break;
    case ANY: s = (flags & F_S) ? ANYCHAR : "[^\\n]"; break;
    default: s = emit_in(n.set, flags); break;
    }
    if (flags & F_I) return "(?i:" + s + ")";
    return s;
}

inline std::string emit_seq(const Seq& seq, int flags);

inline std::string emit_at(long long kind, int flags) {
    const char* W = (flags & F_A) ? "[A-Za-z0-9_]" : "[\\p{L}\\p{N}_]";
    std::string w = W;
    switch (kind) {
    case AT_BEGINNING: return (flags & F_M) ? "(?:\\A|(?<=\\n))" : "\\A";
    case AT_END: return (flags & F_M) ? "(?=\\n|\\z)" : "(?=\\n?\\z)";
    case AT_BEGINNING_STRING: return "\\A";
    case AT_END_STRING: return "\\z";
    case AT_BOUNDARY: return "(?!\\A\\z)(?:(?<=" + w + ")(?!" + w + ")|(?<!" + w + ")(?=" + w + "))";
    default: return "(?!\\A\\z)(?:(?<=" + w + ")(?=" + w + ")|(?<!" + w + ")(?!" + w + "))";
    }
}

inline std::string emit_seq(const Seq& seq, int flags) {
    std::string out;
    for (const Node& n : seq) {
        if (is_atom_op(n.op))
            out += emit_atom(n, flags);
        else if (n.op == AT)
            out += emit_at(n.a, flags);
        else if (n.op == SUBPATTERN) {
            int nf = (flags | n.add) & ~n.del;
            out += (n.a >= 0 ? "(" : "(?:") + emit_seq(n.sub, nf) + ")";
        } else if (n.op == BRANCH) {
            std::string b = "(?:";
            for (size_t i = 0; i < n.alts.size(); i++) {
                if (i) b += "|";
                for (const Node& x : n.alts[i]) b += surrogate(x.a) ? std::string(NEVER) : hexcode(x.a);
            }
            b += ")";
            out += (flags & F_I) ? "(?i:" + b + ")" : b;
        } else if (n.op == MAX_REPEAT || n.op == MIN_REPEAT || n.op == POSSESSIVE_REPEAT) {
            std::string atom = emit_atom(n.sub[0], flags);
            long long lo = n.a, hi = n.b;
            if (lo > static_cast<long long>(MAX_SUBJECT)) {
                out += NEVER;
                continue;
            }  // never fits an address that is run
            std::string q;
            if (hi == MAXREPEAT || hi > static_cast<long long>(MAX_SUBJECT))
                q = lo == 0 ? "*" : lo == 1 ? "+" : "{" + std::to_string(lo) + ",}";
            else if (lo == hi)
                q = "{" + std::to_string(lo) + "}";
            else
                q = "{" + std::to_string(lo) + "," + std::to_string(hi) + "}";
            if (n.op == MIN_REPEAT)
                q += "?";
            else if (n.op == POSSESSIVE_REPEAT)
                q += "+";
            out += atom + q;
        }
    }
    return out;
}

struct PcreCode {
    pcre2_code* code = nullptr;
    explicit PcreCode(const std::string& pattern) {
        int err = 0;
        PCRE2_SIZE off = 0;
        code = pcre2_compile(reinterpret_cast<PCRE2_SPTR>(pattern.c_str()), pattern.size(), PCRE2_UTF, &err, &off, nullptr);
        if (!code) {
            PCRE2_UCHAR buf[256];
            pcre2_get_error_message(err, buf, sizeof buf);
            throw std::runtime_error(std::string("regular expression not usable: ") + reinterpret_cast<char*>(buf));
        }
    }
    ~PcreCode() {
        if (code) pcre2_code_free(code);
    }
    PcreCode(const PcreCode&) = delete;
    PcreCode& operator=(const PcreCode&) = delete;
};

// One regular expression: Python's reading of it and the PCRE2 code for it.
struct Compiled {
    bool bad = false;
    ReError err;
    Pattern pat;
    bool shaped = false;
    std::vector<Part> parts;
    std::string why;
    std::unique_ptr<PcreCode> code;
    bool run_done = false;
    std::unique_ptr<PcreCode> run;
};

inline std::string error_text(const ReError& e) {
    std::string m = e.msg;
    if (e.pos >= 0) m += " (at position " + std::to_string(e.pos) + ")";
    return m;
}

inline void shape(Compiled& c) {
    if (c.shaped) return;
    c.shaped = true;
    try {
        make_parts(c.pat.tree, c.pat.flags, c.parts);
    } catch (const Refused& r) {
        c.parts.clear();
        c.why = r.why;
        return;
    }
    if (steps(c.parts) > MAX_STEPS) c.why = COSTLY_TEXT;
}

// ---- running a rule ---------------------------------------------------------------------------------------------------------
struct MatchError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Matcher {
    pcre2_match_context* ctx;
    Matcher() {
        ctx = pcre2_match_context_create(nullptr);
        pcre2_set_match_limit(ctx, PCRE_MATCH_LIMIT);
        pcre2_set_depth_limit(ctx, PCRE_DEPTH_LIMIT);
        pcre2_set_heap_limit(ctx, PCRE_HEAP_LIMIT_KIB);
    }
    ~Matcher() { pcre2_match_context_free(ctx); }
};

inline size_t next_char(const std::string& s, size_t i) {
    size_t k = i + 1;
    while (k < s.size() && (static_cast<unsigned char>(s[k]) & 0xC0) == 0x80) k++;
    return k;
}

// One match from `start` (anchored or not); false when there is none. Throws when a limit is hit.
inline bool match_from(const PcreCode& pc, pcre2_match_data* md, Matcher& m, const std::string& s, size_t start,
                       uint32_t options) {
    int rc = pcre2_match(pc.code, reinterpret_cast<PCRE2_SPTR>(s.data()), s.size(), start, options, md, m.ctx);
    if (rc >= 0) return true;
    if (rc == PCRE2_ERROR_NOMATCH) return false;
    if (rc == PCRE2_ERROR_MATCHLIMIT || rc == PCRE2_ERROR_DEPTHLIMIT || rc == PCRE2_ERROR_HEAPLIMIT)
        throw MatchError("too slow: the match limit was reached");
    throw MatchError("the address could not be matched (PCRE2 error " + std::to_string(rc) + ")");
}

inline void expand(const Template& t, const std::string& s, const PCRE2_SIZE* ov, std::string& out) {
    for (const TItem& it : t) {
        if (!it.group) {
            out += it.lit;
            continue;
        }
        PCRE2_SIZE a = ov[2 * it.index], b = ov[2 * it.index + 1];
        if (a != PCRE2_UNSET && b != PCRE2_UNSET && a <= b) out.append(s, a, b - a);
    }
}

// re.sub(find, replace, s) the way Python runs it (an empty match right after a match is a match; one at the same place as
// the last empty match is not).
inline std::string sub_plain(Compiled& c, const Template& t, const std::string& s) {
    Matcher m;
    pcre2_match_data* md = pcre2_match_data_create_from_pattern(c.code->code, nullptr);
    std::string out;
    size_t done = 0, pos = 0;
    bool must_advance = false;
    try {
        while (pos <= s.size()) {
            if (!match_from(*c.code, md, m, s, pos, must_advance ? PCRE2_NOTEMPTY_ATSTART : 0)) break;
            const PCRE2_SIZE* ov = pcre2_get_ovector_pointer(md);
            size_t b = ov[0], e = ov[1];
            if (done < b) out.append(s, done, b - done);
            expand(t, s, ov, out);
            done = e;
            must_advance = b == e;
            pos = e;
        }
    } catch (...) {
        pcre2_match_data_free(md);
        throw;
    }
    pcre2_match_data_free(md);
    if (done < s.size()) out.append(s, done, std::string::npos);
    return out;
}

// _runs: for a pattern that begins with a repeat of one class without an end (and never matches nothing), a pattern for
// a stretch of that class; none for any other.
inline PcreCode* runs_of(Compiled& c) {
    if (c.run_done) return c.run.get();
    c.run_done = true;
    shape(c);
    if (!c.why.empty() || c.parts.empty()) return nullptr;
    const Part& lead = c.parts[0];
    if (lead.kind != K_REP || lead.hi < static_cast<long long>(MAX_SUBJECT)) return nullptr;
    bool needs = false;
    for (const Part& p : c.parts)
        if (p.kind != K_AT && p.lo > 0) needs = true;
    if (!needs) return nullptr;
    try {
        int fl = lead.flags & (F_I | F_A | F_S);
        c.run = std::make_unique<PcreCode>("(?:" + emit_atom(lead.atom, fl) + ")*");
    } catch (const std::exception&) {
        c.run.reset();
    }
    return c.run.get();
}

// _sub_runs: sub() without the tries that must fail: where a try from the start of a stretch failed, so does one from
// further in it.
inline std::string sub_runs(Compiled& c, PcreCode& run, const Template& t, const std::string& s) {
    Matcher m;
    pcre2_match_data* md = pcre2_match_data_create_from_pattern(c.code->code, nullptr);
    pcre2_match_data* rd = pcre2_match_data_create_from_pattern(run.code, nullptr);
    std::string out;
    size_t done = 0, i = 0;
    try {
        while (i < s.size()) {
            if (!match_from(*c.code, md, m, s, i, PCRE2_ANCHORED)) {
                size_t end = i;
                if (match_from(run, rd, m, s, i, PCRE2_ANCHORED)) end = pcre2_get_ovector_pointer(rd)[1];
                i = std::max(end, next_char(s, i));
                continue;
            }
            const PCRE2_SIZE* ov = pcre2_get_ovector_pointer(md);
            out.append(s, done, i - done);
            expand(t, s, ov, out);
            done = i = ov[1];
        }
    } catch (...) {
        pcre2_match_data_free(md);
        pcre2_match_data_free(rd);
        throw;
    }
    pcre2_match_data_free(md);
    pcre2_match_data_free(rd);
    out.append(s, done, std::string::npos);
    return out;
}

// ---- the engine: what is parsed and compiled is kept ---------------------------------------------------------------
struct Rule {
    std::string find, replace;
    bool regex = false;
};

inline double clock_ms() {
    double t = plat::thread_cpu_ms();
    return t > 0 ? t : static_cast<double>(std::clock()) * 1000.0 / CLOCKS_PER_SEC;
}

struct Engine {
    std::map<std::string, std::shared_ptr<Compiled>> compiled;
    std::map<std::tuple<std::string, std::string, bool>, std::string> verdicts;

    std::shared_ptr<Compiled> get(const std::string& find) {
        auto it = compiled.find(find);
        if (it != compiled.end()) return it->second;
        auto c = std::make_shared<Compiled>();
        try {
            c->pat = py_compile(dec(find));
        } catch (const ReError& e) {
            c->bad = true;
            c->err = e;
        }
        if (compiled.size() > 256) compiled.clear();
        compiled[find] = c;
        return c;
    }
    PcreCode& code_of(Compiled& c) {
        if (!c.code) {
            c.code = std::make_unique<PcreCode>(emit_seq(c.pat.tree, c.pat.flags));
        }
        return *c.code;
    }
    std::string regex_sub(Compiled& c, const std::string& replace, const std::string& s) {
        code_of(c);
        Template t =
            replace.find('\\') == std::string::npos ? Template{TItem{false, 0, replace}} : parse_template(dec(replace), c.pat);
        PcreCode* run = runs_of(c);
        return run ? sub_runs(c, *run, t, s) : sub_plain(c, t, s);
    }

    // Made-up addresses that make a pattern work hardest (_probe_texts).
    static std::vector<std::string> probe_texts(const std::vector<Part>& parts, int length) {
        std::vector<char32_t> chars;
        auto add = [&](char32_t ch) {
            if (std::find(chars.begin(), chars.end(), ch) == chars.end()) chars.push_back(ch);
        };
        for (char32_t ch : U(U"a0 /._-=?&:%\u00e9")) add(ch);
        std::vector<U> runs;
        U text;
        std::vector<Part> all = parts;
        all.push_back(Part{});
        for (const Part& p : all) {
            if ((p.kind == K_ONE || p.kind == K_REP) && p.has_lit) {
                add(p.lit);
                text.push_back(p.lit);
                continue;
            }
            if (!text.empty()) {
                runs.push_back(text);
                text.clear();
            }
            for (const U& alt : p.alts) {
                for (char32_t ch : alt) add(ch);
                runs.push_back(alt);
            }
        }
        std::vector<std::string> out;
        size_t L = static_cast<size_t>(length);
        for (size_t k = 0; k < chars.size() && k < 24; k++) {
            std::string one;
            put_utf8(one, static_cast<unsigned>(chars[k]));
            std::string a, b;
            for (size_t i = 0; i < L; i++) a += one;
            for (size_t i = 0; i + 1 < L; i++) b += one;
            out.push_back(a);
            out.push_back(b + std::string(1, '\0'));
        }
        for (size_t k = 0; k < runs.size() && k < 8; k++) {
            const U& run = runs[k];
            if (run.empty()) continue;
            U rep;
            for (size_t i = 0; i < L / run.size() + 1; i++) rep += run;
            out.push_back(enc(rep.substr(0, L)));
        }
        std::string ab;
        for (size_t i = 0; i < L; i++) ab += "ab ";
        out.push_back(enc(dec(ab).substr(0, L)));
        out.push_back("http://h.example/" + std::string(static_cast<size_t>(std::max(length - 17, 0)), 'x'));
        return out;
    }

    std::string too_slow(Compiled& c, const std::string& find, const std::string& replace) {
        double spent = 0;
        for (int length : PROBE_LENGTHS) {
            for (const std::string& text : probe_texts(c.parts, length)) {
                double took = 0;
                for (int attempt = 0; attempt < 2; attempt++) {
                    double t0 = clock_ms();
                    regex_sub(c, replace, text);
                    took = clock_ms() - t0;
                    if (took <= SLOW_MS) break;
                }
                spent += took;
                if (took > SLOW_MS || spent > 6 * SLOW_MS) {
                    char buf[96];
                    std::snprintf(buf, sizeof buf, "too slow: %.0f ms on an address of %d characters", std::max(took, spent),
                                  length);
                    return buf;
                }
            }
        }
        (void)find;
        return "";
    }

    std::string compute(const std::string& find, const std::string& replace, bool regex) {
        if (find.empty()) return EMPTY_TEXT;
        if (!regex) return "";
        if (cp_len(find) > MAX_PATTERN) return "longer than " + std::to_string(MAX_PATTERN) + " characters";
        if (cp_len(replace) > MAX_REPLACE) return "the replacement is longer than " + std::to_string(MAX_REPLACE) + " characters";
        auto c = get(find);
        if (c->bad) {
            std::string t = error_text(c->err);
            return t;
        }
        shape(*c);
        if (!c->why.empty()) return c->why;
        try {
            if (replace.find('\\') != std::string::npos) parse_template(dec(replace), c->pat);
        } catch (const ReError& e) {
            return "in the replacement: " + e.msg;
        }
        try {
            return too_slow(*c, find, replace);
        } catch (const std::exception& e) {
            return e.what();
        }
    }

    std::string verdict(const std::string& find, const std::string& replace, bool regex) {
        auto key = std::make_tuple(find, replace, regex);
        auto it = verdicts.find(key);
        if (it != verdicts.end()) return it->second;
        std::string v = compute(find, replace, regex);
        if (verdicts.size() > 512) verdicts.clear();
        verdicts[key] = v;
        return v;
    }

    // url_rewrite._one: nullopt when the address would get too long.
    std::optional<std::string> one(const std::string& url, const Rule& rule) {
        if (!rule.regex) {
            size_t found = 0, at = 0;
            while ((at = url.find(rule.find, at)) != std::string::npos) {
                found++;
                at += rule.find.size();
            }
            long long grow = static_cast<long long>(cp_len(rule.replace)) - static_cast<long long>(cp_len(rule.find));
            if (found &&
                static_cast<long long>(cp_len(url)) + static_cast<long long>(found) * grow > static_cast<long long>(MAX_ADDRESS))
                return std::nullopt;
            std::string out;
            size_t from = 0;
            while ((at = url.find(rule.find, from)) != std::string::npos) {
                out.append(url, from, at - from);
                out += rule.replace;
                from = at + rule.find.size();
            }
            out.append(url, from, std::string::npos);
            return out;
        }
        if (cp_len(url) > MAX_SUBJECT) return url;
        auto c = get(rule.find);
        std::string out = regex_sub(*c, rule.replace, url);
        if (cp_len(out) > MAX_ADDRESS) return std::nullopt;
        return out;
    }
};

inline Engine& engine() {
    static thread_local Engine e;
    return e;
}

// ---- the public functions ---------------------------------------------------------------------------------------------------
// The rules a source's options hold: JSON text as stored, or a list itself. Anything else, or an entry without a find, is no
// rule.
inline std::vector<Rule> parse(const Json& value) {
    Json data = value;
    if (value.is_string()) {
        if (py_strip(value.str()).empty()) return {};
        auto parsed = Json::parse(value.str());
        if (!parsed) return {};
        data = *parsed;
    }
    std::vector<Rule> out;
    if (!data.is_array()) return out;
    size_t n = 0;
    for (const Json& row : data.items()) {
        if (n++ >= MAX_RULES) break;
        if (!row.is_object()) continue;
        Json find = row.get("find");
        if (!find.is_string() || find.str().empty()) continue;
        Json replace = row.get("replace");
        out.push_back(Rule{find.str(), replace.is_string() ? replace.str() : "", row.get("regex").truthy()});
    }
    return out;
}

inline std::string dump(const std::vector<Rule>& rules) {
    Json rows = Json::array();
    for (const Rule& r : rules) {
        Json o = Json::object();
        o.set("find", r.find);
        o.set("replace", r.replace);
        if (r.regex) o.set("regex", true);
        rows.push(o);
    }
    return rules.empty() ? "" : rows.dump(false, false);
}

// Why a rule cannot work ("" when it can).
inline std::string problem(const Rule& rule) {
    return engine().verdict(rule.find, rule.replace, rule.regex);
}

// (rule number from 1, what is wrong) of each rule that cannot work.
inline std::vector<std::pair<int, std::string>> problems(const std::vector<Rule>& rules) {
    std::vector<std::pair<int, std::string>> out;
    for (size_t i = 0; i < rules.size(); i++) {
        std::string p = problem(rules[i]);
        if (!p.empty()) out.push_back({static_cast<int>(i) + 1, p});
    }
    return out;
}

// *url* through *rules*, in order; a rule that cannot work is skipped, and so is one that would make the address longer
// than MAX_ADDRESS. A regular expression is not run on an address longer than MAX_SUBJECT.
inline std::string apply(const std::string& url, const std::vector<Rule>& rules) {
    if (url.empty() || rules.empty()) return url;
    std::string out = url;
    for (const Rule& rule : rules) {
        if (!problem(rule).empty()) continue;
        std::optional<std::string> nw;
        try {
            nw = engine().one(out, rule);
        } catch (const std::exception&) {
            continue;
        }  // never an error in playback
        if (!nw) continue;
        out = *nw;
    }
    if (py_strip(out).empty()) return url;
    return out == url ? url : out;
}

// What the app plays instead of *url*, an address of *source* (the source's options): its rules applied while Nerd is on.
inline std::string rewrite(const std::string& url, const Json& source, bool nerd_on) {
    if (url.empty() || !source.is_object() || !source.get("rewrite").truthy() || !nerd_on) return url;
    auto rules = parse(source.get("rewrite"));
    return rules.empty() ? url : rw::apply(url, rules);
}

}  // namespace rw
}  // namespace arm
