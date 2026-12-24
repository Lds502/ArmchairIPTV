// "Every word of the query is somewhere in the name", over lower-case names held in one block of text.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace arm {

// Lower-case for ASCII and the Latin-1 letters (À-Þ). Other alphabets are left as they are.
inline std::string fold(std::string_view in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); i++) {
        unsigned char c = static_cast<unsigned char>(in[i]);
        if (c >= 'A' && c <= 'Z')
            out += static_cast<char>(c + 32);
        else if (c == 0xC3 && i + 1 < in.size()) {
            unsigned char d = static_cast<unsigned char>(in[i + 1]);
            out += static_cast<char>(c);
            out += static_cast<char>((d >= 0x80 && d <= 0x9E && d != 0x97) ? d + 0x20 : d);
            i++;
        } else
            out += static_cast<char>(c);
    }
    return out;
}

class NameIndex {
public:
    // Adds a name; returns its position (the caller's row number is usually the same).
    uint32_t add(std::string_view name) {
        offsets_.push_back(static_cast<uint32_t>(pool_.size()));
        pool_ += fold(name);
        pool_.push_back('\0');
        return static_cast<uint32_t>(offsets_.size() - 1);
    }
    size_t size() const { return offsets_.size(); }
    std::string_view name(uint32_t i) const { return std::string_view(pool_.data() + offsets_[i]); }
    void finish() {
        pool_.shrink_to_fit();
        offsets_.shrink_to_fit();
    }
    size_t bytes() const { return pool_.capacity() + offsets_.capacity() * sizeof(uint32_t); }

    // Positions of the names that hold every word of the query, in the order they were added.
    std::vector<uint32_t> find(std::string_view query, size_t limit = 300) const {
        std::vector<std::string> words;
        std::string f = fold(query);
        size_t i = 0;
        while (i < f.size()) {
            while (i < f.size() && (f[i] == ' ' || f[i] == '\t')) i++;
            size_t j = i;
            while (j < f.size() && f[j] != ' ' && f[j] != '\t') j++;
            if (j > i) words.emplace_back(f, i, j - i);
            i = j;
        }
        std::vector<uint32_t> out;
        if (words.empty()) return out;
        for (uint32_t n = 0; n < offsets_.size() && out.size() < limit; n++) {
            std::string_view nm = name(n);
            bool all = true;
            for (const auto& w : words)
                if (nm.find(w) == std::string_view::npos) {
                    all = false;
                    break;
                }
            if (all) out.push_back(n);
        }
        return out;
    }

private:
    std::string pool_;
    std::vector<uint32_t> offsets_;
};

}  // namespace arm
