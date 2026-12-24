// Channel logos from a folder on this computer: a picture named like the channel (BBC One.png) is used in place of the playlist's
// own logo, or only where the playlist has none, as Settings > Channels says (logos.py).
#pragma once
#include "platform.h"
#include <algorithm>
#include <filesystem>
#include <map>
#include <unordered_map>
#include "box_logic.h"
#include "catalog_logic.h"
#include "prefs.h"

namespace arm {
namespace logos {

inline const prefs::Rx& rx_country_tail() {
    static prefs::Rx r("[-_ .](?:uk|us|ca|au|nz|ie|de|fr|es|it|nl|be|at|ch|pt|pl|se|no|dk|fi|gr|tr|ru|in|za|mx|br|ar)$",
                       PCRE2_CASELESS);
    return r;
}
inline const prefs::Rx& rx_quality() {
    static prefs::Rx r("(?:[\\s|\\-\\[(]+(?:UHD|FHD|HD|SD|4K|8K|RAW|HEVC|H\\.?265|50\\s?FPS|60\\s?FPS|HDR|MULTI)[\\])]?)+\\s*$",
                       PCRE2_CASELESS);
    return r;
}
inline const prefs::Rx& rx_mark() {
    static prefs::Rx r("^\\s*(?:[\\[(|]\\s*\\w{2,4}\\s*[\\])|]|\\w{2,4}\\s*[:|])\\s*", PCRE2_CASELESS);
    return r;
}
inline const prefs::Rx& rx_digit() {
    static prefs::Rx r("\\b([0-9])\\b", 0);
    return r;
}
inline const prefs::Rx& rx_words() {
    static prefs::Rx r("\\b(one|two|three|four|five|six|seven|eight|nine)\\b", PCRE2_CASELESS);
    return r;
}
inline const char* NUMS[] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine"};
inline bool is_image_ext(const std::string& e) {
    for (const char* x : {".png", ".jpg", ".jpeg", ".webp", ".svg", ".gif"})
        if (e == x) return true;
    return false;
}

// A name reduced to its letters and digits: "BBC One HD" and "bbc_one-hd" are the same.
inline std::string norm(const std::string& text) {
    std::string out;
    for (unsigned char c : py_lower(text))
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += static_cast<char>(c);
    return out;
}
// The name with its single-digit numbers spelled out, and with spelled-out ones as digits.
inline std::vector<std::string> number_variants(const std::string& name) {
    std::vector<std::string> out;
    std::string words =
        rx_digit().replace_fn(name, [](const std::vector<std::string>& g) { return std::string(NUMS[g[1][0] - '0']); });
    if (words != name) out.push_back(words);
    std::string digits = rx_words().replace_fn(name, [](const std::vector<std::string>& g) {
        std::string l = py_lower(g[1]);
        for (int i = 1; i < 10; i++)
            if (l == NUMS[i]) return std::to_string(i);
        return std::string();
    });
    if (digits != name) out.push_back(digits);
    return out;
}
// os.path.splitext
inline std::pair<std::string, std::string> splitext(const std::string& name) {
    size_t dot = name.rfind('.');
    if (dot == std::string::npos) return {name, ""};
    for (size_t i = 0; i < dot; i++)
        if (name[i] != '.') return {name.substr(0, dot), name.substr(dot)};
    return {name, ""};
}

// The pictures in one folder, looked up by channel name.
class LogoFolder {
public:
    std::string folder;
    bool fuzzy = false, first = false;  // first: the folder's logo wins over the playlist's
    bool active() const { return !index_.empty(); }

    void configure(const std::string& folder_in, bool fuzzy_ = false, bool first_ = false) {
        std::string f = expanduser(py_strip(folder_in));
        fuzzy = fuzzy_;
        first = first_;
        double mt = mtime(f);
        if (!seen_ || seen_folder_ != f || seen_mtime_ != mt) {
            seen_ = true;
            seen_folder_ = f;
            seen_mtime_ = mt;
            folder = f;
            scan();
        }
        cache_.clear();
    }
    // The picture for a channel name, or "" when there is none.
    std::string find(const std::string& name) {
        if (index_.empty() || name.empty()) return "";
        auto it = cache_.find(name);
        if (it != cache_.end()) return it->second;
        std::string got = lookup(name);
        if (cache_.size() > 20000) cache_.clear();
        cache_[name] = got;
        return got;
    }
    // The logo to show: from the folder or the playlist, first choice first.
    std::string pick(const std::string& name, const std::string& playlist_icon) {
        std::string mine = find(name);
        std::string url = mine.empty() ? "" : as_uri(mine);
        if (first) return url.empty() ? playlist_icon : url;
        return playlist_icon.empty() ? url : playlist_icon;
    }
    static std::string as_uri(const std::string& path) {
#ifdef _WIN32
        if (path.size() >= 3 && path[1] == ':' && (path[2] == '/' || path[2] == '\\')) {  // C:/Pictures/logos
            std::string p = path;
            for (auto& c : p)
                if (c == '\\') c = '/';
            return "file:///" + url_quote(p, "/:");
        }
#endif
        if (path.empty() || path[0] != '/') throw std::runtime_error("relative path can't be expressed as a file URI");
        return "file://" + url_quote(path, "/");
    }

private:
    std::unordered_map<std::string, std::string> index_, cache_;
    std::vector<std::string>
        order_;  // the keys of index_ in the order they were added (ties between equal-length names go to the first)
    std::vector<std::pair<std::string, std::string>> stems_;
    bool seen_ = false;
    std::string seen_folder_;
    double seen_mtime_ = 0;

    static std::string expanduser(const std::string& p) {
        if (p.empty() || p[0] != '~') return p;
        if (p.size() == 1 || p[1] == '/') {
            std::string home = plat::home_env();
            if (home.empty()) return p;
            while (home.size() > 1 && home.back() == '/') home.pop_back();
            return home + p.substr(1);
        }
        return p;
    }
    // The newest change to the folder or any folder under it (adding a file touches only its own folder).
    static double mtime(const std::string& f) {
        namespace fs = std::filesystem;
        if (f.empty()) return 0.0;
        double newest = -1e300;
        bool any = false;  // (the file clock's own epoch is not 1970: its times can be negative)
        std::error_code ec;
        std::vector<fs::path> todo{f};
        while (!todo.empty()) {
            fs::path root = todo.back();
            todo.pop_back();
            auto t = fs::last_write_time(root, ec);
            if (ec) return any ? newest : 0.0;
            newest = std::max(newest, std::chrono::duration<double>(t.time_since_epoch()).count());
            any = true;
            std::vector<fs::path> subs;
            for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
                std::error_code e2;
                if (it->is_directory(e2) && !it->is_symlink(e2) && it->path().filename().string().rfind('.', 0) != 0)
                    subs.push_back(it->path());
            }
            todo.insert(todo.end(), subs.begin(), subs.end());
        }
        return any ? newest : 0.0;
    }
    void scan() {
        namespace fs = std::filesystem;
        index_.clear();
        stems_.clear();
        order_.clear();
        if (folder.empty()) return;
        struct Dir {
            std::string path;
            std::vector<std::string> files;
        };
        std::vector<Dir> walk;
        std::error_code ec;
        std::vector<std::string> todo{folder};
        while (!todo.empty()) {  // os.walk, top down; unreadable folders are skipped
            std::string root = todo.back();
            todo.pop_back();
            std::vector<std::string> dirs, files;
            fs::directory_iterator it(root, ec);
            if (ec) {
                ec.clear();
                continue;
            }
            for (fs::directory_iterator end; it != end; it.increment(ec)) {
                if (ec) break;
                std::error_code e2;
                std::string nm = it->path().filename().string();
                if (it->is_directory(e2))
                    dirs.push_back(nm);
                else
                    files.push_back(nm);
            }
            ec.clear();
            std::sort(files.begin(), files.end());
            std::vector<std::string> keep = dirs;  // Python's scan sorts the whole walk first, so its "skip folders starting with
                                                   // a dot" never takes effect here: they are read too
            std::sort(keep.begin(), keep.end());
            walk.push_back({root, files});
            for (auto d = keep.rbegin(); d != keep.rend(); ++d) {
                std::error_code e3;
                fs::path sub = fs::path(root) / *d;
                if (!fs::is_symlink(sub, e3)) todo.push_back(sub.string());
            }
        }
        std::stable_sort(walk.begin(), walk.end(), [](const Dir& a, const Dir& b) {
            auto n = [](const std::string& s) { return std::count(s.begin(), s.end(), '/'); };
            auto na = n(a.path), nb = n(b.path);
            return na != nb ? na < nb : a.path < b.path;
        });
        std::vector<std::pair<std::string, std::string>> aliases;
        for (auto& d : walk) {
            for (auto& name : d.files) {
                auto [stem, ext] = splitext(name);
                if (!is_image_ext(py_lower(ext))) continue;
                std::string path = (fs::path(d.path) / name).string();
                {
                    std::string k = norm(stem);
                    if (index_.emplace(k, path).second) order_.push_back(k);
                }  // the folder itself wins over a subfolder
                if (auto m = rx_country_tail().match_at(stem))
                    aliases.push_back({norm(stem.substr(0, (*m)[0].first)), path});  // bbc-one-uk.png also answers to "BBC One"
            }
        }
        for (auto& a : aliases)
            if (index_.emplace(a.first, a.second).second) order_.push_back(a.first);  // after every full name, so those win
        for (auto& k : order_)
            if (k.size() >= 4) stems_.push_back({k, index_[k]});
        std::stable_sort(stems_.begin(), stems_.end(), [](auto& a, auto& b) { return a.first.size() > b.first.size(); });
    }
    std::string lookup(const std::string& name) {
        auto hit = index_.find(norm(name));
        if (hit != index_.end()) return hit->second;
        if (!fuzzy) return "";
        std::string tidy = rx_quality().sub(name), tidy2 = rx_mark().sub(tidy);
        std::vector<std::string> cands;
        auto add = [&](const std::string& v) {
            if (std::find(cands.begin(), cands.end(), v) == cands.end()) cands.push_back(v);
        };
        for (const std::string* c : std::vector<const std::string*>{&name, &tidy, &tidy2}) {
            add(*c);
            for (auto& v : number_variants(*c)) add(v);
        }
        for (auto& c : cands) {
            auto h = index_.find(norm(c));
            if (h != index_.end()) return h->second;
        }
        for (auto& c : cands) {
            std::string n = norm(c);
            for (auto& sp : stems_)
                if (n.find(sp.first) != std::string::npos) return sp.second;
        }  // the longest file name that the channel name holds
        return "";
    }
};

}  // namespace logos
}  // namespace arm
