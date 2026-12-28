// A provider often adds a second name in brackets at the end: "Crappy Birthday to You (Felicidades)", "Pebbles (Koozhangal)". Neither the
// whole text nor its bracketed part need be what IMDb or TMDB call the title, so the names worth trying are: as given, without the
// bracketed part, and the bracketed part alone.
#pragma once
#include <string>
#include <vector>

namespace arm {

inline std::vector<std::string> title_variants(const std::string& title) {
    auto trim = [](std::string s) {
        size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
        return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
    };
    std::vector<std::string> out{title};
    std::string t = trim(title);
    if (t.size() > 3 && t.back() == ')') {
        size_t p = t.rfind('(');
        if (p != std::string::npos && p > 0) {
            std::string head = trim(t.substr(0, p)), inner = trim(t.substr(p + 1, t.size() - p - 2));
            if (!head.empty()) out.push_back(head);
            if (inner.size() >= 2) out.push_back(inner);
        }
    }
    return out;
}

}  // namespace arm
