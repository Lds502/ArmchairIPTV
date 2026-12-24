// A long list of rows (every film, every show) kept as compact JSON text, one row after another in one block, and read back one
// row at a time. A row as a Json value takes about 2 KB; as text about a sixth of that. Rows are only read back for what is on
// screen.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "catalog_logic.h"
#include "fsutil.h"
#include "json_value.h"

namespace arm {

class PackedRows {
public:
    size_t size() const { return off_.empty() ? 0 : off_.size() - 1; }
    // Row i as a value (null when it is not readable).
    Json at(size_t i) const {
        if (i >= size()) return Json();
        auto v = Json::parse(std::string_view(blob_).substr(off_[i], off_[i + 1] - off_[i]));
        return v ? *v : Json();
    }
    // The positions of the rows whose category_id is `cid` (as py_str shows it), in order.
    std::vector<size_t> in_category(const std::string& cid) const {
        std::vector<size_t> out;
        auto it = pool_index_.find(cid);
        if (it == pool_index_.end()) return out;
        for (size_t i = 0; i < cat_.size(); i++)
            if (cat_[i] == it->second) out.push_back(i);
        return out;
    }
    Json all() const {
        Json a = Json::array();
        for (size_t i = 0; i < size(); i++) a.push(at(i));
        return a;
    }
    size_t bytes() const { return blob_.size() + off_.size() * 4 + cat_.size() * 4; }

    // The packed list as a file of its own, so the next start reads it back at once instead of unpacking and parsing the whole
    // playlist again. `tag` is whatever says which source it was made from (the source file's size and time, the format version).
    bool save(const std::string& path, const std::string& tag, double stamp) const {
        std::string tmp = path + ".tmp";
        {
            std::ofstream f(tmp, std::ios::binary);
            if (!f) return false;
            auto put = [&f](const void* p, size_t n) { f.write(static_cast<const char*>(p), static_cast<std::streamsize>(n)); };
            auto put64 = [&](uint64_t v) { put(&v, 8); };
            put("PKR1", 4);
            put(&stamp, 8);
            put64(tag.size());
            put(tag.data(), tag.size());
            std::vector<const std::string*> pool(pool_index_.size());
            for (const auto& kv : pool_index_) pool[kv.second] = &kv.first;
            put64(pool.size());
            for (const auto* k : pool) {
                put64(k->size());
                put(k->data(), k->size());
            }
            put64(off_.size());
            put(off_.data(), off_.size() * 4);
            put64(cat_.size());
            put(cat_.data(), cat_.size() * 4);
            put64(blob_.size());
            put(blob_.data(), blob_.size());
            if (!f) {
                f.close();
                fsu::remove(tmp);
                return false;
            }
        }
        if (fsu::replace(tmp, path)) return true;
        fsu::remove(tmp);
        return false;
    }
    // nullptr when the file is missing, damaged, or made from another source (`tag`)
    static std::shared_ptr<const PackedRows> load(const std::string& path, const std::string& tag, double* stamp) {
        std::ifstream f(path, std::ios::binary);
        if (!f) return nullptr;
        f.seekg(0, std::ios::end);
        uint64_t total = static_cast<uint64_t>(f.tellg());
        f.seekg(0);
        auto get = [&f](void* p, size_t n) {
            f.read(static_cast<char*>(p), static_cast<std::streamsize>(n));
            return static_cast<bool>(f);
        };
        auto get64 = [&](uint64_t& v) { return get(&v, 8); };
        char magic[4];
        double st = 0;
        uint64_t n = 0;
        if (!get(magic, 4) || std::memcmp(magic, "PKR1", 4) != 0 || !get(&st, 8) || !get64(n) || n > total) return nullptr;
        std::string t(n, '\0');
        if (!get(t.data(), n) || t != tag) return nullptr;
        auto p = std::make_shared<PackedRows>();
        uint64_t np = 0;
        if (!get64(np) || np > total) return nullptr;
        for (uint64_t i = 0; i < np; i++) {
            uint64_t len = 0;
            if (!get64(len) || len > total) return nullptr;
            std::string k(len, '\0');
            if (!get(k.data(), len)) return nullptr;
            p->pool_index_.emplace(std::move(k), static_cast<uint32_t>(i));
        }
        uint64_t no = 0;
        if (!get64(no) || no * 4 > total) return nullptr;
        p->off_.resize(no);
        if (!get(p->off_.data(), no * 4)) return nullptr;
        uint64_t nc = 0;
        if (!get64(nc) || nc * 4 > total) return nullptr;
        p->cat_.resize(nc);
        if (!get(p->cat_.data(), nc * 4)) return nullptr;
        uint64_t nb = 0;
        if (!get64(nb) || nb > total) return nullptr;
        p->blob_.resize(nb);
        if (!get(p->blob_.data(), nb)) return nullptr;
        if (p->off_.empty() || p->cat_.size() + 1 != p->off_.size() || p->off_.back() != nb) return nullptr;
        if (!std::is_sorted(p->off_.begin(), p->off_.end())) return nullptr;
        for (uint32_t c : p->cat_)
            if (c >= np) return nullptr;
        if (stamp) *stamp = st;
        return p;
    }

    class Builder {
    public:
        Builder() {
            p_ = std::make_shared<PackedRows>();
            p_->off_.push_back(0);
        }
        void add(const Json& row) {
            std::string cid = row.is_object() ? py_str(row.get("category_id")) : std::string();
            auto it = p_->pool_index_.find(cid);
            uint32_t k;
            if (it == p_->pool_index_.end()) {
                k = static_cast<uint32_t>(p_->pool_index_.size());
                p_->pool_index_.emplace(cid, k);
            } else
                k = it->second;
            p_->cat_.push_back(k);
            p_->blob_ += row.dump(true, false);
            p_->off_.push_back(static_cast<uint32_t>(p_->blob_.size()));
        }
        std::shared_ptr<const PackedRows> done() {
            p_->blob_.shrink_to_fit();
            p_->off_.shrink_to_fit();
            p_->cat_.shrink_to_fit();
            return std::move(p_);
        }

    private:
        std::shared_ptr<PackedRows> p_;
    };

private:
    std::string blob_;
    std::vector<uint32_t> off_, cat_;
    std::unordered_map<std::string, uint32_t> pool_index_;
};

}  // namespace arm
