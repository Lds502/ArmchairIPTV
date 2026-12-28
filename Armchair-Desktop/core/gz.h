// gzip files through zlib (Python's gzip module reads and writes the same format).
#pragma once
#include <zlib.h>
#include <optional>
#include <string>

namespace arm::gz {

constexpr size_t MAX_UNPACKED = size_t(1) << 30;

inline std::optional<std::string> decompress(const std::string& data, size_t max = MAX_UNPACKED) {
    z_stream z{};
    if (inflateInit2(&z, 31) != Z_OK) return std::nullopt;  // 31: gzip only
    z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.data()));
    z.avail_in = static_cast<uInt>(data.size());
    std::string out;
    char buf[65536];
    int rc;
    do {
        z.next_out = reinterpret_cast<Bytef*>(buf);
        z.avail_out = sizeof buf;
        rc = inflate(&z, Z_NO_FLUSH);
        if ((rc != Z_OK && rc != Z_STREAM_END) || out.size() + sizeof buf - z.avail_out > max) {
            inflateEnd(&z);
            return std::nullopt;
        }
        out.append(buf, sizeof buf - z.avail_out);
        if (rc == Z_OK && z.avail_in == 0 && z.avail_out != 0) {
            inflateEnd(&z);
            return std::nullopt;
        }  // ends early
    } while (rc != Z_STREAM_END);
    inflateEnd(&z);
    return out;
}

inline std::string compress(const std::string& text, int level = 3) {
    z_stream z{};
    deflateInit2(&z, level, Z_DEFLATED, 31, 8, Z_DEFAULT_STRATEGY);
    z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(text.data()));
    z.avail_in = static_cast<uInt>(text.size());
    std::string out;
    char buf[65536];
    int rc;
    do {
        z.next_out = reinterpret_cast<Bytef*>(buf);
        z.avail_out = sizeof buf;
        rc = deflate(&z, Z_FINISH);
        out.append(buf, sizeof buf - z.avail_out);
    } while (rc != Z_STREAM_END);
    deflateEnd(&z);
    return out;
}

}  // namespace arm::gz
