// A list of rows (channels, films, shows) held as one block of numbers and one block of text.
// A row costs four bytes per column plus its text; the same words (a category id, a file type) are stored once.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "json_rows.h"

namespace arm {

class Table {
public:
    struct Column {
        std::string key;       // the field name in the provider's answer
        bool shared = false;   // true for words that repeat across many rows
    };

    explicit Table(std::vector<Column> cols) : cols_(std::move(cols)), seen_(cols_.size()) {
        pool_.push_back('\0');                     // offset 0 is the empty string
        for (size_t c = 0; c < cols_.size(); c++) index_[cols_[c].key] = c;
    }

    size_t rows() const { return rows_; }
    size_t columns() const { return cols_.size(); }
    int column(std::string_view key) const {
        auto it = index_.find(std::string(key));
        return it == index_.end() ? -1 : static_cast<int>(it->second);
    }
    std::string_view get(size_t row, size_t col) const {
        return std::string_view(pool_.data() + cells_[row * cols_.size() + col]);
    }
    std::string_view get(size_t row, std::string_view key) const {
        int c = column(key);
        return c < 0 ? std::string_view() : get(row, static_cast<size_t>(c));
    }
    int64_t get_int(size_t row, size_t col, int64_t fallback = 0) const {
        std::string_view v = get(row, col);
        if (v.empty()) return fallback;
        bool neg = v[0] == '-';
        int64_t n = 0;
        size_t i = neg ? 1 : 0;
        if (i >= v.size()) return fallback;
        for (; i < v.size() && v[i] >= '0' && v[i] <= '9'; i++) n = n * 10 + (v[i] - '0');
        return neg ? -n : n;
    }

    // Replaces the rows with those in a provider's JSON answer. Only the listed columns are kept.
    bool load_json(std::string_view text, std::string* err = nullptr) {
        clear();
        bool ok = JsonRows::parse(text, [&](size_t row, std::string_view key, std::string_view val, char kind) {
            if (row >= rows_) { rows_ = row + 1; cells_.resize(rows_ * cols_.size(), 0); }
            if (kind == 'x') return;               // nested values are not kept
            auto it = index_.find(std::string(key));
            if (it == index_.end()) return;
            size_t c = it->second;
            cells_[row * cols_.size() + c] = add(c, val);
        }, err);
        cells_.shrink_to_fit();
        pool_.shrink_to_fit();
        return ok;
    }

    // Bytes held: what this table costs in memory.
    size_t bytes() const { return cells_.capacity() * sizeof(uint32_t) + pool_.capacity(); }

private:
    uint32_t add(size_t col, std::string_view v) {
        if (v.empty()) return 0;
        if (cols_[col].shared) {
            auto& m = seen_[col];
            auto it = m.find(std::string(v));
            if (it != m.end()) return it->second;
            uint32_t off = put(v);
            m.emplace(std::string(v), off);
            return off;
        }
        return put(v);
    }
    uint32_t put(std::string_view v) {
        uint32_t off = static_cast<uint32_t>(pool_.size());
        pool_.append(v);
        pool_.push_back('\0');
        return off;
    }
    void clear() {
        rows_ = 0;
        cells_.clear();
        pool_.assign(1, '\0');
        for (auto& m : seen_) m.clear();
    }

    std::vector<Column> cols_;
    std::unordered_map<std::string, size_t> index_;
    std::vector<std::unordered_map<std::string, uint32_t>> seen_;
    std::vector<uint32_t> cells_;
    std::string pool_;
    size_t rows_ = 0;
};

}  // namespace arm
