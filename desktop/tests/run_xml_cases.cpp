// Reads the documents of make_xml_cases.py with parse_xml and writes the trees.
#include <fstream>
#include <sstream>
#include "../core/xml.h"
using namespace arm;
static Json tree(const XmlNode& n) {
    Json o = Json::object(), kids = Json::array();
    o.set("tag", n.tag); o.set("text", n.text ? Json(*n.text) : Json());
    for (const auto& k : n.kids) kids.push(tree(k));
    o.set("kids", kids);
    return o;
}
static std::string unhex(const std::string& h) { std::string o; for (size_t i = 0; i + 1 < h.size(); i += 2) o += static_cast<char>(std::stoi(h.substr(i, 2), nullptr, 16)); return o; }
int main(int, char** argv) {
    std::ifstream f(argv[1]);
    std::stringstream ss; ss << f.rdbuf();
    auto cases = Json::parse(ss.str());
    Json out = Json::array();
    for (const auto& c : cases->items()) {
        Json o = Json::object();
        try { o.set("ok", tree(parse_xml(unhex(c.str())))); } catch (const std::exception& e) { o.set("err", "x"); }
        out.push(o);
    }
    std::puts(out.dump(true).c_str());
    return 0;
}
