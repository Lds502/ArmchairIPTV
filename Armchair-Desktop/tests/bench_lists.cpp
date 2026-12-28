// Memory and time to hold a provider list: the C++ table plus its search index.
#include <chrono>
#include <cstdio>
#include <fstream>
#include <malloc.h>
#include <sstream>
#include <unistd.h>
#include "../core/table.h"
#include "../core/search.h"
using namespace arm;
static double rss_mb() {
    long pages = 0, x;
    FILE* f = std::fopen("/proc/self/statm", "r");
    if (f) { if (std::fscanf(f, "%ld %ld", &x, &pages) != 2) pages = 0; std::fclose(f); }
    return pages * (sysconf(_SC_PAGESIZE) / 1048576.0);
}
int main(int argc, char** argv) {
    double base = rss_mb();
    Table t({{"num", false}, {"name", false}, {"stream_id", false}, {"stream_icon", false}, {"rating", false},
             {"added", false}, {"category_id", true}, {"container_extension", true}});
    NameIndex idx;
    auto t0 = std::chrono::steady_clock::now();
    {
        std::ifstream in(argv[1], std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        std::string text = ss.str();
        std::string err;
        if (!t.load_json(text, &err)) { std::printf("parse failed: %s\n", err.c_str()); return 1; }
    }
    for (size_t i = 0; i < t.rows(); i++) idx.add(t.get(i, "name"));
    idx.finish();
    double load = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    malloc_trim(0);
    double kept = rss_mb() - base;
    auto s0 = std::chrono::steady_clock::now();
    size_t hits = 0;
    for (int i = 0; i < 20; i++) hits += idx.find("dark night", 300).size();
    double search = std::chrono::duration<double>(std::chrono::steady_clock::now() - s0).count() / 20 * 1000;
    std::printf("c++:    %zu rows, load %.2f s, kept %.0f MB in memory (table %.0f + search %.0f), search %.2f ms (%zu hits)\n",
                t.rows(), load, kept, t.bytes() / 1e6, idx.bytes() / 1e6, search, hits / 20);
}
