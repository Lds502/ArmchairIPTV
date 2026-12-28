// IMDb ratings from IMDb's own free data file (datasets.imdbws.com/title.ratings.tsv.gz: one line per title, its number such as
// tt0111161, the average rating and the vote count). IMDb offers that file for personal, non-commercial use. The app downloads it
// itself (no web service in between), keeps only "title number -> rating" in a small sorted file (8 bytes a title) and looks titles
// up in that file on disk, so the ratings take almost no memory.
// The same way, IMDb's title list (title.basics.tsv.gz: names and years) is read as it downloads and only films and shows with a
// rating are kept, as 16-byte records sorted by a hash of the name. A provider's title is then matched on this computer, by name,
// year and kind, with no web request at all. Titles that cannot be matched that way are asked of TMDB (see tmdb.h), once, and the
// answer is kept on disk.
#pragma once
#include <zlib.h>
#include "title_variants.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace arm {
namespace imdb {

inline const char* URL = "https://datasets.imdbws.com/title.ratings.tsv.gz";
inline const char* TITLES_URL = "https://datasets.imdbws.com/title.basics.tsv.gz";
constexpr double STALE = 30 * 86400.0;  // the file changes daily; a month old is plenty for a rating
constexpr size_t MIN_ROWS = 100000;     // a file with fewer titles than this is not the real one
constexpr uint64_t MIN_VOTES = 100;     // fewer votes than this and the rating means nothing (and the title is probably another one)
constexpr size_t MIN_TITLES = 100000;   // the same for the title list (after keeping only rated films and shows)

// "tt0111161" -> 111161 (0 when it is not an IMDb title number).
inline uint32_t tt_number(const std::string& s) {
    if (s.size() < 3 || s[0] != 't' || s[1] != 't') return 0;
    uint64_t n = 0;
    for (size_t i = 2; i < s.size(); i++) {
        if (s[i] < '0' || s[i] > '9') return 0;
        n = n * 10 + static_cast<uint64_t>(s[i] - '0');
        if (n > 0xFFFFFFFFull) return 0;
    }
    return static_cast<uint32_t>(n);
}

// One record: the title number (high 32 bits) and the rating times ten (low 16 bits), in one number so records sort by title.
inline uint64_t pack(uint32_t id, unsigned tenths) {
    return (static_cast<uint64_t>(id) << 16) | (tenths & 0xFFFF);
}

// Reads the data file's text in pieces (the lines may be cut anywhere) and keeps (title number, rating).
class Builder {
public:
    std::vector<uint64_t> rows;
    std::vector<uint64_t> votes;  // title number (high 32 bits) and vote count (low 32), sorted by title
    void feed(const char* p, size_t n) {
        for (size_t i = 0; i < n; i++) {
            if (p[i] == '\n') {
                line_done();
                line_.clear();
            } else if (line_.size() < 200) {
                line_.push_back(p[i]);
            }
        }
    }
    void finish() {
        if (!line_.empty()) line_done();
        line_.clear();
        std::sort(rows.begin(), rows.end());
        rows.erase(std::unique(rows.begin(), rows.end(), [](uint64_t a, uint64_t b) { return (a >> 16) == (b >> 16); }), rows.end());
        std::sort(votes.begin(), votes.end());
        votes.erase(std::unique(votes.begin(), votes.end(), [](uint64_t a, uint64_t b) { return (a >> 32) == (b >> 32); }), votes.end());
    }

private:
    std::string line_;
    void line_done() {
        if (!line_.empty() && line_.back() == '\r') line_.pop_back();
        size_t a = line_.find('\t');
        if (a == std::string::npos) return;
        size_t b = line_.find('\t', a + 1);
        uint32_t id = tt_number(line_.substr(0, a));
        if (!id) return;  // the header line, or something that is not a title
        std::string r = line_.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1);
        char* end = nullptr;
        double v = std::strtod(r.c_str(), &end);
        if (end == r.c_str() || v < 0 || v > 10) return;
        rows.push_back(pack(id, static_cast<unsigned>(v * 10 + 0.5)));
        if (b != std::string::npos) {
            unsigned long long n = std::strtoull(line_.c_str() + b + 1, nullptr, 10);
            votes.push_back((static_cast<uint64_t>(id) << 32) | static_cast<uint64_t>(std::min<unsigned long long>(n, 0xFFFFFFFFull)));
        }
    }
};

// Unpacks gzip data that arrives in pieces; the text goes to `sink.feed(ptr, size)` and is never held whole.
class GzFeed {
public:
    GzFeed() {
        ok_ = inflateInit2(&z_, 31) == Z_OK;
    }
    ~GzFeed() {
        if (ok_) inflateEnd(&z_);
    }
    GzFeed(const GzFeed&) = delete;
    GzFeed& operator=(const GzFeed&) = delete;
    template <class Sink>
    bool feed(const char* p, size_t n, Sink& sink) {
        if (!ok_ || bad_) return false;
        if (done_) return true;  // anything after the end of the data is ignored
        z_.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(p));
        z_.avail_in = static_cast<uInt>(n);
        char buf[65536];
        for (;;) {
            z_.next_out = reinterpret_cast<Bytef*>(buf);
            z_.avail_out = sizeof buf;
            int rc = inflate(&z_, Z_NO_FLUSH);
            if (rc == Z_BUF_ERROR && z_.avail_in == 0) break;  // needs more input
            if (rc != Z_OK && rc != Z_STREAM_END) {
                bad_ = true;
                return false;
            }
            sink.feed(buf, sizeof buf - z_.avail_out);
            if (rc == Z_STREAM_END) {
                done_ = true;
                break;
            }
            if (z_.avail_out != 0 && z_.avail_in == 0) break;  // all of this piece is unpacked
        }
        return true;
    }
    bool done() const { return done_; }

private:
    z_stream z_{};
    bool ok_ = false, bad_ = false, done_ = false;
};

// Unpacks the gzip data (all of it in hand) into `b`.
template <class Sink>
inline bool read_gz(const std::string& data, Sink& b) {
    GzFeed g;
    return g.feed(data.data(), data.size(), b) && g.done();  // false too when the data ends early
}

inline void put_u64(std::string& chunk, uint64_t v) {
    for (int k = 0; k < 8; k++) chunk.push_back(static_cast<char>((v >> (8 * k)) & 0xFF));
}
inline uint64_t get_u64(const unsigned char* b) {
    uint64_t v = 0;
    for (int k = 0; k < 8; k++) v |= static_cast<uint64_t>(b[k]) << (8 * k);
    return v;
}

inline void put_row(std::string& chunk, uint64_t v) {
    put_u64(chunk, v);
}
// Writes `rows` (numbers, or records that have a put_row of their own) to `path`, through a temporary file. "" when done.
template <class Rows>
inline std::string write_rows(const Rows& rows, const std::filesystem::path& path) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::filesystem::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary);
        std::string chunk;
        chunk.reserve((1 << 16) + 16);
        for (const auto& v : rows) {
            put_row(chunk, v);
            if (chunk.size() >= (1 << 16)) {
                out.write(chunk.data(), static_cast<std::streamsize>(chunk.size()));
                chunk.clear();
            }
        }
        out.write(chunk.data(), static_cast<std::streamsize>(chunk.size()));
        if (!out) {
            std::filesystem::remove(tmp, ec);
            return "the ratings could not be saved (disk full?)";
        }
    }
    std::filesystem::rename(tmp, path, ec);
    return ec ? "the ratings could not be saved" : "";
}

// Writes the ratings the builder holds. "" when done, else what went wrong.
inline std::string save_ratings(const Builder& b, const std::filesystem::path& path) {
    if (b.rows.size() < MIN_ROWS) return "the IMDb file held too few ratings (" + std::to_string(b.rows.size()) + ")";
    return write_rows(b.rows, path);
}

// Turns the downloaded gzip file into the small sorted file `path`. "" when done, else what went wrong.
inline std::string build_file(const std::string& gz_data, const std::filesystem::path& path) {
    Builder b;
    if (!read_gz(gz_data, b)) return "the IMDb file did not unpack";
    b.finish();
    return save_ratings(b, path);
}

// ---- the title list: which IMDb title a name, a year and a kind mean
// The comparison form of a name: lower case, letters and digits only ("&" read as "and"), so punctuation and spacing do not matter.
inline std::string loose(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c >= 'A' && c <= 'Z') o.push_back(static_cast<char>(c + 32));
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c >= 0x80) o.push_back(static_cast<char>(c));
        else if (c == '&') o += "and";
    }
    return o;
}
inline uint64_t hash_name(const std::string& loose_name) {  // FNV-1a, 64 bits
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : loose_name) {
        h ^= c;
        h *= 1099511628211ull;
    }
    return h;
}
// One record: the name's hash, and in one number the title (30 bits), year (11, 0 = unknown), kind (1: show) and votes (22, capped).
struct TitleRec {
    uint64_t hash = 0, packed = 0;
    bool operator<(const TitleRec& o) const { return hash != o.hash ? hash < o.hash : packed < o.packed; }
    bool operator==(const TitleRec& o) const { return hash == o.hash && packed == o.packed; }
};
inline void put_row(std::string& chunk, const TitleRec& r) {
    put_u64(chunk, r.hash);
    put_u64(chunk, r.packed);
}
inline uint64_t pack_title(uint32_t id, unsigned year, bool show, uint64_t votes) {
    return (static_cast<uint64_t>(id & 0x3FFFFFFFu) << 34) | (static_cast<uint64_t>(year & 0x7FF) << 23) | (static_cast<uint64_t>(show) << 22) |
           std::min<uint64_t>(votes, 0x3FFFFF);
}
struct TitleInfo {
    uint32_t id = 0;
    unsigned year = 0;
    bool show = false;
    uint64_t votes = 0;
};
inline TitleInfo unpack_title(uint64_t v) {
    TitleInfo t;
    t.id = static_cast<uint32_t>(v >> 34);
    t.year = static_cast<unsigned>((v >> 23) & 0x7FF);
    t.show = ((v >> 22) & 1) != 0;
    t.votes = v & 0x3FFFFF;
    return t;
}

// Reads IMDb's title list (in pieces) and keeps the films and shows that have a rating, under both their names.
class TitleBuilder {
public:
    explicit TitleBuilder(const std::vector<uint64_t>& votes) : votes_(votes) {}
    std::vector<TitleRec> recs;
    void feed(const char* p, size_t n) {
        for (size_t i = 0; i < n; i++) {
            if (p[i] == '\n') {
                line_done();
                line_.clear();
            } else if (line_.size() < 1000) {
                line_.push_back(p[i]);
            }
        }
    }
    void finish() {
        if (!line_.empty()) line_done();
        line_.clear();
        std::sort(recs.begin(), recs.end());
        recs.erase(std::unique(recs.begin(), recs.end()), recs.end());
        recs.shrink_to_fit();
    }

private:
    const std::vector<uint64_t>& votes_;
    std::string line_;
    static bool same(const std::string& s, size_t a, size_t b, const char* w) {
        return s.compare(a, b - a, w) == 0;
    }
    void line_done() {
        if (!line_.empty() && line_.back() == '\r') line_.pop_back();
        size_t t[6];
        size_t from = 0;
        for (int k = 0; k < 6; k++) {
            t[k] = line_.find('\t', from);
            if (t[k] == std::string::npos) return;
            from = t[k] + 1;
        }
        // tconst | titleType | primaryTitle | originalTitle | isAdult | startYear | ...
        bool show;
        if (same(line_, t[0] + 1, t[1], "movie") || same(line_, t[0] + 1, t[1], "tvMovie")) show = false;
        else if (same(line_, t[0] + 1, t[1], "tvSeries") || same(line_, t[0] + 1, t[1], "tvMiniSeries")) show = true;
        else return;
        uint32_t id = tt_number(line_.substr(0, t[0]));
        if (!id) return;
        auto it = std::lower_bound(votes_.begin(), votes_.end(), static_cast<uint64_t>(id) << 32);
        if (it == votes_.end() || (*it >> 32) != id) return;  // no rating, so nothing to show
        uint64_t votes = *it & 0xFFFFFFFFull;
        unsigned year = 0;
        std::string y = line_.substr(t[4] + 1, t[5] - t[4] - 1);
        if (y.size() == 4 && y[0] >= '0' && y[0] <= '9') year = static_cast<unsigned>(std::strtoul(y.c_str(), nullptr, 10));
        uint64_t packed = pack_title(id, year, show, votes);
        std::string primary = loose(line_.substr(t[1] + 1, t[2] - t[1] - 1));
        std::string original = loose(line_.substr(t[2] + 1, t[3] - t[2] - 1));
        if (!primary.empty()) recs.push_back({hash_name(primary), packed});
        if (!original.empty() && original != primary) recs.push_back({hash_name(original), packed});
    }
};

// Reads the title list (a streamed download or a whole string) and writes it to `path`. "" when done.
inline std::string save_titles(TitleBuilder& tb, const std::filesystem::path& path) {
    tb.finish();
    if (tb.recs.size() < MIN_TITLES) return "the IMDb title list held too few titles (" + std::to_string(tb.recs.size()) + ")";
    return write_rows(tb.recs, path);
}
inline std::string build_titles(const std::string& gz_data, const std::vector<uint64_t>& votes, const std::filesystem::path& path) {
    TitleBuilder tb(votes);
    if (!read_gz(gz_data, tb)) return "the IMDb title list did not unpack";
    return save_titles(tb, path);
}

// Looks titles up in the small file, on disk (a binary search; nothing is kept in memory).
class Ratings {
public:
    explicit Ratings(std::filesystem::path path) : path_(std::move(path)) {}
    bool have() const {
        std::error_code ec;
        return std::filesystem::exists(path_, ec) && std::filesystem::file_size(path_, ec) >= 8;
    }
    // How many seconds old the file is, or -1 when there is none.
    double age(double now) const {
        std::error_code ec;
        auto t = std::filesystem::last_write_time(path_, ec);
        if (ec) return -1;
        auto sys = std::chrono::time_point_cast<std::chrono::seconds>(t - std::filesystem::file_time_type::clock::now() +
                                                                       std::chrono::system_clock::now());
        return now - static_cast<double>(sys.time_since_epoch().count());
    }
    size_t count() const {
        std::error_code ec;
        auto n = std::filesystem::file_size(path_, ec);
        return ec ? 0 : static_cast<size_t>(n / 8);
    }
    // The rating (0.0 to 10.0) of "tt0111161", or none.
    std::optional<double> rating(const std::string& tt) const {
        uint32_t id = tt_number(tt);
        if (!id) return std::nullopt;
        std::ifstream in(path_, std::ios::binary);
        if (!in) return std::nullopt;
        in.seekg(0, std::ios::end);
        long long n = static_cast<long long>(in.tellg()) / 8;
        long long lo = 0, hi = n - 1;
        while (lo <= hi) {
            long long mid = (lo + hi) / 2;
            unsigned char b[8];
            in.seekg(mid * 8);
            in.read(reinterpret_cast<char*>(b), 8);
            if (!in) return std::nullopt;
            uint64_t v = 0;
            for (int k = 0; k < 8; k++) v |= static_cast<uint64_t>(b[k]) << (8 * k);
            uint32_t got = static_cast<uint32_t>(v >> 16);
            if (got == id) return static_cast<double>(v & 0xFFFF) / 10.0;
            if (got < id)
                lo = mid + 1;
            else
                hi = mid - 1;
        }
        return std::nullopt;
    }

private:
    std::filesystem::path path_;
};

// Looks names up in the title list, on disk (a binary search on the name's hash; nothing is kept in memory).
class Titles {
public:
    explicit Titles(std::filesystem::path path) : path_(std::move(path)) {}
    bool have() const {
        std::error_code ec;
        return std::filesystem::exists(path_, ec) && std::filesystem::file_size(path_, ec) >= 16;
    }
    size_t count() const {
        std::error_code ec;
        auto n = std::filesystem::file_size(path_, ec);
        return ec ? 0 : static_cast<size_t>(n / 16);
    }
    // Every title that goes by this name (its own or its original one), one entry per title, up to 64.
    std::vector<TitleInfo> named(const std::string& title) const {
        std::vector<TitleInfo> out;
        std::string l = loose(title);
        if (l.empty()) return out;
        const uint64_t want = hash_name(l);
        std::ifstream& in = stream();  // kept open between calls: a whole list is rated in one go
        if (!in) return out;
        in.seekg(0, std::ios::end);
        long long n = static_cast<long long>(in.tellg()) / 16;
        long long lo = 0, hi = n;
        unsigned char b[16];
        while (lo < hi) {
            long long mid = (lo + hi) / 2;
            in.seekg(mid * 16);
            in.read(reinterpret_cast<char*>(b), 16);
            if (!in) return out;
            if (get_u64(b) < want) lo = mid + 1;
            else hi = mid;
        }
        in.clear();
        in.seekg(lo * 16);
        for (long long i = lo; i < n && out.size() < 64; i++) {
            in.read(reinterpret_cast<char*>(b), 16);
            if (!in || get_u64(b) != want) break;
            TitleInfo t = unpack_title(get_u64(b + 8));
            bool seen = false;
            for (const auto& o : out) seen = seen || o.id == t.id;
            if (!seen) out.push_back(t);
        }
        return out;
    }
    // "tt0111161" for the film (or show) the provider calls `title`, or "" when it is not clear which one it is: the name has to be
    // the same, a known year has to be that year or one either side, a provider rating near IMDb's counts for the title, and when two
    // titles are left that look equally likely (and neither has twice the votes) the answer is "" - a blank is better than somebody
    // else's rating.
    // `why`, when given, is filled with what decided it (for the debug log). The name is tried as given, then without a bracketed
    // second name at its end, then as that bracketed name alone.
    std::string match(bool show, const std::string& title, std::optional<long long> year, double provider_rating,
                      const Ratings* ratings, std::string* why = nullptr) const {
        const auto names = title_variants(title);
        std::string first;
        for (size_t i = 0; i < names.size(); i++) {
            std::string w;
            std::string tt = match_one(show, names[i], year, provider_rating, ratings, &w);
            if (!tt.empty()) {
                if (why) *why = (i ? "as '" + names[i] + "': " : std::string()) + w;
                return tt;
            }
            if (i == 0) first = w;
        }
        if (why) {
            *why = first;
            if (names.size() > 1) {
                *why += " (also tried";
                for (size_t i = 1; i < names.size(); i++) *why += std::string(i > 1 ? "," : "") + " '" + names[i] + "'";
                *why += ")";
            }
        }
        return "";
    }

private:
    std::string match_one(bool show, const std::string& title, std::optional<long long> year, double provider_rating,
                          const Ratings* ratings, std::string* why) const {
        struct C {
            TitleInfo t;
            double score;
        };
        std::vector<C> ok;
        const auto names = named(title);
        int few_votes = 0;
        std::string wrong_years;
        for (const auto& t : names) {
            if (t.show != show) continue;
            if (t.votes < MIN_VOTES) {
                few_votes++;
                continue;
            }
            double score = 0;
            if (year && *year) {
                if (!t.year) continue;
                long long d = static_cast<long long>(t.year) - *year;
                if (d < 0) d = -d;
                if (d > 1) {  // the wrong year
                    wrong_years += (wrong_years.empty() ? "" : ", ") + std::to_string(t.year);
                    continue;
                }
                score += d == 0 ? 2 : 0;
            }
            if (provider_rating > 0 && ratings) {
                char tt[24];
                std::snprintf(tt, sizeof tt, "tt%07u", t.id);
                auto r = ratings->rating(tt);
                if (r && std::fabs(*r - provider_rating) <= 0.7) score += 1;  // providers copy these
            }
            ok.push_back({t, score});
        }
        if (ok.empty()) {
            if (why) {
                if (names.empty()) *why = "no title of that name in IMDb's list";
                else if (!wrong_years.empty())
                    *why = "the name is there but only for the year(s) " + wrong_years + " (wanted " + (year ? std::to_string(*year) : "?") + " give or take one)";
                else if (few_votes) *why = "the name is there but with fewer than " + std::to_string(MIN_VOTES) + " votes";
                else *why = std::string("the name is there but only as a ") + (show ? "film" : "show") + ", not a " + (show ? "show" : "film");
            }
            return "";
        }
        std::stable_sort(ok.begin(), ok.end(), [](const C& a, const C& b) {
            return a.score != b.score ? a.score > b.score : a.t.votes > b.t.votes;
        });
        if (ok.size() > 1 && ok[0].score == ok[1].score && ok[0].t.votes < 2 * ok[1].t.votes) {  // a coin flip
            if (why)
                *why = "two titles look equally likely: tt" + std::to_string(ok[0].t.id) + " (" + std::to_string(ok[0].t.year) + ", " +
                       std::to_string(ok[0].t.votes) + " votes) and tt" + std::to_string(ok[1].t.id) + " (" + std::to_string(ok[1].t.year) +
                       ", " + std::to_string(ok[1].t.votes) + " votes)";
            return "";
        }
        char out[24];
        std::snprintf(out, sizeof out, "tt%07u", ok[0].t.id);
        if (why) *why = "matched " + std::string(out) + " (" + std::to_string(ok[0].t.year) + ", " + std::to_string(ok[0].t.votes) + " votes)";
        return out;
    }
    std::filesystem::path path_;
    mutable std::ifstream in_;  // (one Titles is used by one thread)
    std::ifstream& stream() const {
        if (!in_.is_open()) in_.open(path_, std::ios::binary);
        in_.clear();
        return in_;
    }
};

// What TMDB said for titles the list could not place, kept so each is asked only once: one line "key<TAB>tt0111161" (or "-" for
// "TMDB could not tell either"). The lines are only ever added to; a new IMDb file forgets the "-" ones.
inline std::unordered_map<std::string, std::string> load_saved(const std::filesystem::path& path) {
    std::unordered_map<std::string, std::string> m;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t t = line.find('\t');
        if (t == std::string::npos || t == 0) continue;
        std::string v = line.substr(t + 1);
        if (v == "-" || tt_number(v)) m[line.substr(0, t)] = v;
    }
    return m;
}
inline void append_saved(const std::filesystem::path& path, const std::string& key, const std::string& tt) {
    if (key.empty() || key.find('\t') != std::string::npos || key.find('\n') != std::string::npos) return;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::app);
    out << key << '\t' << (tt.empty() ? "-" : tt) << '\n';
}
inline void forget_misses(const std::filesystem::path& path) {
    auto m = load_saved(path);
    std::error_code ec;
    std::filesystem::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp);
        for (const auto& kv : m)
            if (kv.second != "-") out << kv.first << '\t' << kv.second << '\n';
        if (!out) {
            std::filesystem::remove(tmp, ec);
            return;
        }
    }
    std::filesystem::rename(tmp, path, ec);
}

}  // namespace imdb
}  // namespace arm
