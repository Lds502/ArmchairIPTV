// Time and memory to hold an XMLTV guide, trimmed to a window.
#include <chrono>
#include <cstdio>
#include <fstream>
#include <malloc.h>
#include <sstream>
#include <unistd.h>
#include "../core/xmltv.h"
using namespace arm;
static double rss_mb() {
    long pages = 0, x;
    FILE* f = std::fopen("/proc/self/statm", "r");
    if (f) { if (std::fscanf(f, "%ld %ld", &x, &pages) != 2) pages = 0; std::fclose(f); }
    return pages * (sysconf(_SC_PAGESIZE) / 1048576.0);
}
int main(int argc, char** argv) {
    double base = rss_mb();
    Guide g;
    auto t0 = std::chrono::steady_clock::now();
    size_t kept;
    {
        std::ifstream in(argv[1], std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        std::string text = ss.str();
        kept = g.parse(text);
    }
    double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    malloc_trim(0);
    std::printf("c++:    %zu programmes, %zu channels, %.2f s, kept %.0f MB (counted %.0f MB)\n",
                kept, g.channels(), dt, rss_mb() - base, g.bytes() / 1e6);
}
