#include <iostream>
#include "../../core/gpumon.h"
using namespace arm::gpu;
int main(int, char** argv) {
    std::string dev = argv[1];
    auto r = amd_reading(dev);
    if (!r) { std::cout << "none\n"; } else for (auto& l : LABELS) std::cout << l << "=" << (*r)[l] << "\n";
    auto p = parse("P8, 210 MHz, 3105 MHz, 405 MHz, 12.50 W, 3 %, 41, 0x0000000000000000"); 
    if (p) std::cout << describe(*p, 1.234) << "\n"; 
    std::cout << (parse("junk") ? "bad" : "null") << "\n";
    GpuMonitor g(""); g.feed("P2, 1200 MHz, 3105 MHz, 405 MHz, 62.10 W, 40 %, 55, 0x0000000000000004"); std::cout << g.summary() << "\n";
    GpuMonitor n; bool st = n.start(); std::cout << "start=" << st << "\n"; n.stop();
}
