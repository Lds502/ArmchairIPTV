// Runs the scenarios of make_logos_cases.py through core/logos.h (each in a folder made fresh).
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include "../core/logos.h"
using namespace arm;
namespace fs = std::filesystem;

static long long tick = 1700000000;
static void touch_dirs(const fs::path& root) {
    tick += 10;
    std::vector<fs::path> all{root};
    for (auto& e : fs::recursive_directory_iterator(root)) if (e.is_directory()) all.push_back(e.path());
    for (auto& d : all) { timespec ts[2] = {{static_cast<time_t>(tick), 0}, {static_cast<time_t>(tick), 0}}; utimensat(AT_FDCWD, d.c_str(), ts, 0); }
}
static void make(const fs::path& root, const std::string& spec) {
    size_t bar = spec.find('|');
    std::string d = spec.substr(0, bar), name = spec.substr(bar + 1);
    fs::path p = d.empty() ? root : root / d;
    fs::create_directories(p);
    std::ofstream(p / name) << "x";
}
static std::string rel(std::string p, const std::string& root) { size_t k; while ((k = p.find(root)) != std::string::npos) p.replace(k, root.size(), "<R>"); return p; }

int main(int, char** argv) {
    std::ifstream f(argv[1]); std::stringstream ss; ss << f.rdbuf();
    auto parsed = Json::parse(ss.str());
    if (!parsed) return 2;
    const Json top = *parsed; Json out = Json::array();
    int n = 0;
    for (const auto& c : top.items()) {
        Json res = Json::array();
        tick = 1700000000;
        fs::path root = fs::temp_directory_path() / ("lgc" + std::to_string(getpid()) + "_" + std::to_string(n++));
        fs::remove_all(root);
        fs::create_directories(root / "HOME" / "pics"); setenv("HOME", (root / "HOME").c_str(), 1);
        fs::path lib = root / "lib"; fs::create_directories(lib);
        std::string R = root.string(), L = lib.string();
        { const Json fl = c.get("files"); for (const auto& x : fl.items()) make(lib, x.str()); }
        touch_dirs(lib);
        logos::LogoFolder lf; lf.configure(L, c.get("fuzzy").truthy(), c.get("first").truthy());
        const Json ops = c.get("ops");
        for (const auto& op : ops.items()) {
            std::string k = op.at(0).str();
            Json r = Json::object(), v;
            try {
                if (k == "find") v = Json(rel(lf.find(op.at(1).str()), R));
                else if (k == "pick") v = Json(rel(lf.pick(op.at(1).str(), op.at(2).str()), R));
                else if (k == "configure") {
                    std::string a = op.at(1).str();
                    std::string folder = a == "" ? "" : a == "a" ? L + "/" : a == "~" ? "~" : a == "~/pics" ? "~/pics" : a == " a " ? "  " + L + "  " : a;
                    lf.configure(folder, op.at(2).truthy(), op.at(3).truthy()); v = Json(rel(lf.folder, R));
                }
                else if (k == "add") { make(lib, op.at(1).str()); touch_dirs(lib); }
                else if (k == "remove") {
                    std::vector<std::string> left;
                    for (auto& e : fs::recursive_directory_iterator(lib)) if (!e.is_directory()) left.push_back(e.path().string());
                    std::sort(left.begin(), left.end());
                    if (!left.empty()) fs::remove(left[0]);
                    touch_dirs(lib);
                }
                else if (k == "active") v = Json(lf.active());
                r.set("ok", v);
            } catch (const std::exception&) { r = Json::object(); r.set("err", Json("x")); }
            res.push(r);
        }
        fs::remove_all(root);
        out.push(res);
    }
    std::puts(out.dump(true).c_str());
    return 0;
}
