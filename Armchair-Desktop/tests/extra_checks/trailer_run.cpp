#include <fstream>
#include <sstream>
#include <iostream>
#include "../../core/trailer.h"
using namespace arm;
int main(int, char** argv) {
    std::ifstream f(argv[1]); std::stringstream ss; ss << f.rdbuf(); auto cs = Json::parse(ss.str()); Json out = Json::array(); const Json c = *cs;
    for (const auto& x : c.items()) { if (x.get("t").str() == "r") out.push(Json(trailer::reason(x.get("text").str(), x.get("login").str()))); else out.push(Json(trailer::streams(x.get("text").str()))); }
    std::cout << out.dump(true);
}
