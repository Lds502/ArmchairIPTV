#include <fstream>
#include <sstream>
#include <iostream>
#include "../../core/json_value.h"
#include "../../core/appicon.h"
using namespace arm;
int main(int, char** argv) {
    std::ifstream f(argv[1]); std::stringstream ss; ss << f.rdbuf(); auto cs = Json::parse(ss.str()); Json out = Json::array(); const Json c = *cs;
    for (const auto& x : c.items()) {
        std::string t = x.get("t").str(), a = x.get("a").str();
        if (t == "n") out.push(Json(appicon::nearest(a)));
        else { auto p = appicon::palette(a); Json o = Json::array(); o.push(Json(p.accent)); o.push(Json(p.hi)); o.push(Json(p.bg1)); o.push(Json(p.bg2)); out.push(o); }
    }
    std::cout << out.dump(true);
}
