// A small XML reader for what the boxes answer (xml.etree.ElementTree's fromstring, and the parse_xml of providers/boxes.py
// around it).
#pragma once
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include "box_logic.h"
#include "list_cache.h"

namespace arm {

// xml.etree.ElementTree.ParseError (a SyntaxError in Python: not a ValueError).
struct XmlParseError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct XmlNode {
    std::string tag;                  // "{namespace}name" when the name is in a namespace
    std::optional<std::string> text;  // the text before the first child (none when there is none)
    std::vector<XmlNode> kids;

    const XmlNode* find(const std::string& name) const {
        for (const auto& k : kids)
            if (k.tag == name) return &k;
        return nullptr;
    }
    std::vector<const XmlNode*> findall(const std::string& name) const {
        std::vector<const XmlNode*> v;
        for (const auto& k : kids)
            if (k.tag == name) v.push_back(&k);
        return v;
    }
    // every descendant with this tag (and this element itself when it matches), in document order
    std::vector<const XmlNode*> iter(const std::string& name) const {
        std::vector<const XmlNode*> v;
        walk(name, v);
        return v;
    }

private:
    void walk(const std::string& name, std::vector<const XmlNode*>& v) const {
        if (tag == name) v.push_back(this);
        for (const auto& k : kids) k.walk(name, v);
    }
};

namespace xmlp {

struct Parser {
    const std::vector<char32_t>& s;
    size_t i = 0;
    explicit Parser(const std::vector<char32_t>& t) : s(t) {}

    [[noreturn]] void fail(const char* m) { throw XmlParseError(std::string(m) + ": line 1, column " + std::to_string(i)); }
    bool more() const { return i < s.size(); }
    bool starts(const char* lit) const {
        size_t n = 0;
        while (lit[n]) n++;
        if (i + n > s.size()) return false;
        for (size_t k = 0; k < n; k++)
            if (s[i + k] != static_cast<char32_t>(static_cast<unsigned char>(lit[k]))) return false;
        return true;
    }
    static bool ws(char32_t c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
    void skip_ws() {
        while (more() && ws(s[i])) i++;
    }
    static bool high_name(char32_t c) {
        return c >= 0xC0 && c != 0xD7 && c != 0xF7 && !(c >= 0x2000 && c < 0x3000 && !(c >= 0x2070 && c < 0x2190)) &&
               !(c >= 0xD800 && c < 0xF900) && c < 0xFFFD;
    }
    static bool name_start(char32_t c) {
        return c == ':' || c == '_' || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || high_name(c);
    }
    static bool name_char(char32_t c) { return name_start(c) || c == '-' || c == '.' || (c >= '0' && c <= '9') || c == 0xB7; }
    static bool xml_char(char32_t c) {
        return c == 9 || c == 10 || c == 13 || (c >= 0x20 && c <= 0xD7FF) || (c >= 0xE000 && c <= 0xFFFD) ||
               (c >= 0x10000 && c <= 0x10FFFF);
    }

    std::string read_name() {
        if (!more() || !name_start(s[i])) fail("not well-formed (invalid token)");
        std::vector<char32_t> v;
        while (more() && name_char(s[i])) v.push_back(s[i++]);
        return from_cps(v);
    }
    // &...; at s[i] == '&' -> the character(s)
    void entity(std::vector<char32_t>& out) {
        i++;
        std::vector<char32_t> name;
        while (more() && s[i] != ';' && name.size() < 12 && s[i] != '<' && s[i] != '&' && !ws(s[i])) name.push_back(s[i++]);
        if (!more() || s[i] != ';') fail("not well-formed (invalid token)");
        i++;
        std::string n = from_cps(name);
        if (n == "lt")
            out.push_back('<');
        else if (n == "gt")
            out.push_back('>');
        else if (n == "amp")
            out.push_back('&');
        else if (n == "quot")
            out.push_back('"');
        else if (n == "apos")
            out.push_back('\'');
        else if (!n.empty() && n[0] == '#') {
            bool hex = n.size() > 1 && n[1] == 'x';
            std::string digits = n.substr(hex ? 2 : 1);
            if (digits.empty()) fail("not well-formed (invalid token)");
            unsigned long v = 0;
            for (char c : digits) {
                int d = (c >= '0' && c <= '9')          ? c - '0'
                        : (hex && c >= 'a' && c <= 'f') ? c - 'a' + 10
                        : (hex && c >= 'A' && c <= 'F') ? c - 'A' + 10
                                                        : -1;
                if (d < 0) fail("not well-formed (invalid token)");
                v = v * (hex ? 16 : 10) + static_cast<unsigned>(d);
                if (v > 0x10FFFF) fail("reference to invalid character number");
            }
            if (!xml_char(static_cast<char32_t>(v))) fail("reference to invalid character number");
            out.push_back(static_cast<char32_t>(v));
        } else
            fail("undefined entity");
    }
    std::string attr_value() {
        if (!more() || (s[i] != '"' && s[i] != '\'')) fail("not well-formed (invalid token)");
        char32_t q = s[i++];
        std::vector<char32_t> v;
        while (more() && s[i] != q) {
            if (s[i] == '<') fail("not well-formed (invalid token)");
            if (s[i] == '&') {
                entity(v);
                continue;
            }
            v.push_back(ws(s[i]) ? U' ' : s[i]);
            i++;
        }
        if (!more()) fail("unclosed token");
        i++;
        return from_cps(v);
    }

    using NsMap = std::vector<std::pair<std::string, std::string>>;  // prefix ("" = default) -> uri, innermost last
    static const std::string* ns_lookup(const NsMap& ns, const std::string& prefix) {
        for (size_t k = ns.size(); k-- > 0;)
            if (ns[k].first == prefix) return &ns[k].second;
        return nullptr;
    }
    std::string qualify(const std::string& name, const NsMap& ns, bool is_attr) {
        auto c = name.find(':');
        if (c == std::string::npos) {
            if (is_attr) return name;
            const std::string* d = ns_lookup(ns, "");
            return d && !d->empty() ? "{" + *d + "}" + name : name;
        }
        std::string prefix = name.substr(0, c), local = name.substr(c + 1);
        if (prefix.empty() || local.empty() || local.find(':') != std::string::npos) fail("not well-formed (invalid token)");
        {
            auto cp1 = to_cps(prefix);
            auto cp2 = to_cps(local);
            if (!name_start(cp1[0]) || !name_start(cp2[0])) fail("not well-formed (invalid token)");
        }
        if (prefix == "xml") return "{http://www.w3.org/XML/1998/namespace}" + local;
        const std::string* u = ns_lookup(ns, prefix);
        if (!u) fail("unbound prefix");
        return "{" + *u + "}" + local;
    }

    // One element, s[i] == '<'.
    void element(XmlNode& node, NsMap& ns, int depth) {
        if (depth > 200) fail("too deeply nested");
        i++;
        std::string raw = read_name();
        size_t ns_mark = ns.size();
        std::vector<std::pair<std::string, std::string>> attrs;
        bool empty = false;
        for (;;) {
            bool had_ws = more() && ws(s[i]);
            skip_ws();
            if (!more()) fail("unclosed token");
            if (s[i] == '>') {
                i++;
                break;
            }
            if (s[i] == '/') {
                i++;
                if (!more() || s[i] != '>') fail("not well-formed (invalid token)");
                i++;
                empty = true;
                break;
            }
            if (!had_ws) fail("not well-formed (invalid token)");
            std::string an = read_name();
            skip_ws();
            if (!more() || s[i] != '=') fail("not well-formed (invalid token)");
            i++;
            skip_ws();
            std::string av = attr_value();
            for (const auto& a : attrs)
                if (a.first == an) fail("duplicate attribute");
            attrs.push_back({an, av});
        }
        for (const auto& a : attrs) {
            if (a.first == "xmlns")
                ns.push_back({"", a.second});
            else if (a.first.compare(0, 6, "xmlns:") == 0) {
                if (a.second.empty() || a.first.size() == 6 || !name_start(to_cps(a.first.substr(6))[0]) ||
                    a.first.find(':', 6) != std::string::npos)
                    fail("not well-formed (invalid token)");
                ns.push_back({a.first.substr(6), a.second});
            }
        }
        for (const auto& a : attrs)
            if (a.first != "xmlns" && a.first.compare(0, 6, "xmlns:") != 0)
                qualify(a.first, ns, true);  // an unbound prefix is an error here too
        node.tag = qualify(raw, ns, false);
        if (!empty) content(node, raw, ns, depth);
        ns.resize(ns_mark);
    }
    void content(XmlNode& node, const std::string& raw, NsMap& ns, int depth) {
        std::vector<char32_t> text;
        bool have_text = false;
        auto flush = [&] {
            if (text.empty()) return;
            std::string t = from_cps(text);
            if (node.kids.empty()) node.text = (node.text ? *node.text : "") + t;  // only the text before the first child
            text.clear();
            have_text = true;
        };
        (void)have_text;
        for (;;) {
            if (!more()) fail("no element found");
            char32_t c = s[i];
            if (c == '<') {
                if (starts("</")) {
                    flush();
                    i += 2;
                    std::string end = read_name();
                    skip_ws();
                    if (!more() || s[i] != '>') fail("not well-formed (invalid token)");
                    i++;
                    if (end != raw) fail("mismatched tag");
                    return;
                }
                if (starts("<!--")) {
                    flush();
                    comment();
                    continue;
                }
                if (starts("<![CDATA[")) {
                    i += 9;
                    for (;;) {
                        if (!more()) fail("unclosed CDATA section");
                        if (starts("]]>")) {
                            i += 3;
                            break;
                        }
                        char32_t d = s[i++];
                        if (d == '\r') {
                            if (more() && s[i] == '\n') i++;
                            d = '\n';
                        }
                        text.push_back(d);
                    }
                    continue;
                }
                if (starts("<?")) {
                    flush();
                    pi();
                    continue;
                }
                if (starts("<!")) fail("not well-formed (invalid token)");
                flush();
                XmlNode kid;
                element(kid, ns, depth + 1);
                node.kids.push_back(std::move(kid));
                continue;
            }
            if (c == '&') {
                entity(text);
                continue;
            }
            if (c == ']' && starts("]]>")) fail("not well-formed (invalid token)");
            if (!xml_char(c)) fail("not well-formed (invalid token)");
            i++;
            if (c == '\r') {
                if (more() && s[i] == '\n') i++;
                c = '\n';
            }
            text.push_back(c);
        }
    }
    void comment() {
        i += 4;
        for (;;) {
            if (!more()) fail("unclosed token");
            if (starts("--")) {
                if (starts("-->")) {
                    i += 3;
                    return;
                }
                fail("not well-formed (invalid token)");
            }
            i++;
        }
    }
    void pi() {
        i += 2;
        std::string target = read_name();
        if (!(more() && ws(s[i])) && !starts("?>")) fail("not well-formed (invalid token)");
        if (to_lower_ascii(target) == "xml") fail("XML or text declaration not at start of entity");
        for (;;) {
            if (!more()) fail("unclosed token");
            if (starts("?>")) {
                i += 2;
                return;
            }
            i++;
        }
    }
    static std::string to_lower_ascii(std::string t) {
        for (auto& c : t) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return t;
    }

    bool seen_doctype = false;
    // <!DOCTYPE name [external id] [internal subset]>: read and dropped (entities declared in it are not kept)
    void doctype() {
        i += 9;
        if (!more() || !ws(s[i])) fail("not well-formed (invalid token)");
        skip_ws();
        read_name();
        for (;;) {
            if (!more()) fail("unclosed token");
            char32_t c = s[i];
            if (c == '>') {
                i++;
                return;
            }
            if (c == '"' || c == '\'') {
                i++;
                while (more() && s[i] != c) i++;
                if (!more()) fail("unclosed token");
                i++;
                continue;
            }
            if (c == '[') {
                i++;
                for (;;) {
                    skip_ws();
                    if (!more()) fail("unclosed token");
                    if (s[i] == ']') {
                        i++;
                        break;
                    }
                    if (starts("<!--")) {
                        comment();
                        continue;
                    }
                    if (starts("<?")) {
                        pi();
                        continue;
                    }
                    if (s[i] == '%') {
                        while (more() && s[i] != ';') i++;
                        if (!more()) fail("unclosed token");
                        i++;
                        continue;
                    }
                    if (!(starts("<!ENTITY") || starts("<!ELEMENT") || starts("<!ATTLIST") || starts("<!NOTATION")))
                        fail("not well-formed (invalid token)");
                    while (more() && s[i] != '>') {
                        if (s[i] == '"' || s[i] == '\'') {
                            char32_t q = s[i++];
                            while (more() && s[i] != q) i++;
                        }
                        i++;
                    }
                    if (!more()) fail("unclosed token");
                    i++;
                }
                skip_ws();
                if (!more() || s[i] != '>') fail("not well-formed (invalid token)");
                i++;
                return;
            }
            i++;
        }
    }
    // <?xml version="1.0" [encoding="x"] [standalone="yes|no"] ?> as the first thing of the text
    void xml_decl() {
        if (!(starts("<?xml") && i + 5 < s.size() && ws(s[i + 5]))) return;
        i += 5;
        auto word = [&](const char* w) {
            if (!starts(w)) return false;
            size_t n = 0;
            while (w[n]) n++;
            i += n;
            return true;
        };
        auto eq_quoted = [&](auto valid) {
            skip_ws();
            if (!more() || s[i] != '=') fail("XML declaration not well-formed");
            i++;
            skip_ws();
            if (!more() || (s[i] != '"' && s[i] != '\'')) fail("XML declaration not well-formed");
            char32_t q = s[i++];
            std::string v;
            while (more() && s[i] != q) {
                if (s[i] >= 128) fail("XML declaration not well-formed");
                v += static_cast<char>(s[i++]);
            }
            if (!more()) fail("XML declaration not well-formed");
            i++;
            if (!valid(v)) fail("XML declaration not well-formed");
        };
        skip_ws();
        if (!word("version")) fail("XML declaration not well-formed");
        eq_quoted([](const std::string& v) {
            if (v.size() < 3 || v[0] != '1' || v[1] != '.') return false;
            for (size_t k = 2; k < v.size(); k++)
                if (!std::isdigit(static_cast<unsigned char>(v[k]))) return false;
            return true;
        });
        bool sp = more() && ws(s[i]);
        skip_ws();
        if (sp && starts("encoding")) {
            word("encoding");
            eq_quoted([](const std::string& v) {
                if (v.empty() || !std::isalpha(static_cast<unsigned char>(v[0]))) return false;
                for (char c : v)
                    if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-')) return false;
                return true;
            });
            sp = more() && ws(s[i]);
            skip_ws();
        }
        if (sp && starts("standalone")) {
            word("standalone");
            eq_quoted([](const std::string& v) { return v == "yes" || v == "no"; });
            skip_ws();
        }
        if (!starts("?>")) fail("XML declaration not well-formed");
        i += 2;
    }
    XmlNode document() {
        xml_decl();
        // before the root: whitespace, comments, processing instructions
        for (;;) {
            skip_ws();
            if (!more()) fail("no element found");
            if (starts("<!--")) {
                comment();
                continue;
            }
            if (starts("<?")) {
                pi();
                continue;
            }
            if (starts("<!DOCTYPE") && !seen_doctype) {
                doctype();
                seen_doctype = true;
                continue;
            }
            break;
        }
        if (s[i] != '<') fail("syntax error");
        XmlNode root;
        NsMap ns;
        element(root, ns, 0);
        for (;;) {  // after it: whitespace, comments, instructions
            skip_ws();
            if (!more()) return root;
            if (starts("<!--")) {
                comment();
                continue;
            }
            if (starts("<?")) {
                pi();
                continue;
            }
            fail("junk after document element");
        }
    }
};

inline bool is_c0_bad(char32_t c) {
    return c <= 8 || c == 0x0B || c == 0x0C || (c >= 0x0E && c <= 0x1F) || c == 0xFFFE || c == 0xFFFF;
}
inline std::string lower(std::string t) {
    for (auto& c : t) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return t;
}

// The bytes as text for the declared encoding, nothing when this encoding cannot read them (Python's strict decode, or an unknown
// name).
inline std::optional<std::string> decode_strict(const std::string& bytes, const std::string& name_in) {
    std::string n;
    for (char c : name_in) n += (c == '-' || c == ' ') ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    auto in = [&](std::initializer_list<const char*> names) {
        for (const char* x : names)
            if (n == x) return true;
        return false;
    };
    if (in({"utf_8", "utf8", "u8", "utf", "utf8_ucs2", "utf8_ucs4", "cp65001", "utf_8_sig"})) {
        if (!utf8_valid(bytes)) return std::nullopt;
        return bytes;
    }
    bool latin = in({"latin_1", "latin1", "iso_8859_1", "iso8859_1", "iso8859", "8859", "l1", "latin", "cp819", "ibm819",
                     "iso_ir_100", "iso_8859_1_1987"});
    bool cp1252 = in({"cp1252", "windows_1252", "1252"});
    bool ascii = in({"ascii", "us_ascii", "646", "ansi_x3.4_1968", "ansi_x3.4_1986", "iso646_us", "us", "ibm367", "cp367",
                     "iso_ir_6", "iso_646.irv_1991", "iso_646.irv:1991"});
    if (ascii) {
        for (unsigned char c : bytes)
            if (c >= 0x80) return std::nullopt;
        return bytes;
    }
    if (latin) {
        std::vector<char32_t> v;
        for (unsigned char c : bytes) v.push_back(c);
        return from_cps(v);
    }
    if (cp1252) {
        static const char32_t hi[32] = {0x20AC, 0xFFFF, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                                        0x2039, 0x0152, 0xFFFF, 0x017D, 0xFFFF, 0xFFFF, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                                        0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0xFFFF, 0x017E, 0x0178};
        std::vector<char32_t> v;
        for (unsigned char c : bytes) {
            if (c >= 0x80 && c < 0xA0) {
                if (hi[c - 0x80] == 0xFFFF) return std::nullopt;
                v.push_back(hi[c - 0x80]);
            } else
                v.push_back(c);
        }
        return from_cps(v);
    }
    return std::nullopt;  // not a name this reader knows: Python may know it, the answer is read as UTF-8
}

}  // namespace xmlp

// A box's XML answer, whatever it got wrong: a declared charset that is not what was sent, bytes that are not UTF-8, control
// characters XML does not allow. A DOCTYPE (entities) is dropped before the parse.
inline XmlNode parse_xml(const std::string& content) {
    // <?xml ... encoding="x" ...: the last such name inside the declaration
    std::string declared = "utf-8";
    {
        size_t a = 0;
        while (a < content.size() && (content[a] == ' ' || content[a] == '\t' || content[a] == '\n' || content[a] == '\r' ||
                                      content[a] == '\f' || content[a] == '\v'))
            a++;
        if (content.compare(a, 5, "<?xml") == 0) {
            size_t end = content.find('>', a + 5);
            std::string decl = content.substr(a + 5, end == std::string::npos ? std::string::npos : end - (a + 5));
            size_t pos = decl.size();
            while (pos > 0) {
                size_t f = decl.rfind("encoding=", pos - 1);
                if (f == std::string::npos) break;
                size_t q = f + 9;
                if (q < decl.size() && (decl[q] == '"' || decl[q] == '\'')) {
                    size_t e = q + 1;
                    while (e < decl.size() && (std::isalnum(static_cast<unsigned char>(decl[e])) || decl[e] == '.' ||
                                               decl[e] == '_' || decl[e] == '-'))
                        e++;
                    if (e > q + 1) {
                        declared = decl.substr(q + 1, e - q - 1);
                        break;
                    }
                }
                if (f == 0) break;
                pos = f;
            }
        }
    }
    std::optional<std::string> text;
    for (const std::string& enc : {declared, std::string("utf-8")}) {
        text = xmlp::decode_strict(content, enc);
        if (text) break;
    }
    if (!text) text = utf8_lossy(content);
    std::vector<char32_t> v = to_cps(*text);
    size_t b = 0;
    while (b < v.size() && v[b] == 0xFEFF) b++;
    v.erase(v.begin(), v.begin() + static_cast<long>(b));
    // _DECL: ^\s*<\?xml[^>]*\?>  (once)
    {
        size_t a = 0;
        while (a < v.size() && is_space_cp(v[a])) a++;
        const char* lit = "<?xml";
        bool ok = a + 5 <= v.size();
        for (size_t k = 0; ok && k < 5; k++) ok = v[a + k] == static_cast<char32_t>(lit[k]);
        if (ok) {
            size_t gt = a + 5;
            while (gt < v.size() && v[gt] != '>') gt++;
            if (gt < v.size() && gt >= a + 6 && v[gt - 1] == '?') v.erase(v.begin(), v.begin() + static_cast<long>(gt + 1));
        }
    }
    // _DOCTYPE: <!DOCTYPE[^>\[]*(\[[^\]]*\])?\s*>  (every one, any case)
    {
        std::vector<char32_t> o;
        size_t k = 0;
        auto at_doctype = [&](size_t p) {
            const char* lit = "<!doctype";
            if (p + 9 > v.size()) return false;
            for (size_t m = 0; m < 9; m++) {
                char32_t c = v[p + m];
                if (c < 128) c = static_cast<char32_t>(std::tolower(static_cast<int>(c)));
                if (c != static_cast<char32_t>(lit[m])) return false;
            }
            return true;
        };
        while (k < v.size()) {
            if (v[k] == '<' && at_doctype(k)) {
                size_t j = k + 9;
                while (j < v.size() && v[j] != '>' && v[j] != '[') j++;
                bool good = true;
                if (j < v.size() && v[j] == '[') {
                    size_t e = j + 1;
                    while (e < v.size() && v[e] != ']') e++;
                    if (e < v.size())
                        j = e + 1;
                    else
                        good = false;
                }
                if (good) {
                    while (j < v.size() && is_space_cp(v[j])) j++;
                    good = j < v.size() && v[j] == '>';
                }
                if (good) {
                    k = j + 1;
                    continue;
                }
            }
            o.push_back(v[k++]);
        }
        v = std::move(o);
    }
    std::vector<char32_t> clean;
    for (char32_t c : v)
        if (!xmlp::is_c0_bad(c)) clean.push_back(c);
    xmlp::Parser p(clean);
    return p.document();
}

// The cleaned text of a child element ("" when there is none).
inline std::string child_text(const XmlNode& el, const std::string& tag, bool lines = false) {
    const XmlNode* f = el.find(tag);
    return clean_text(Json(f && f->text ? *f->text : std::string()), lines);
}

}  // namespace arm
