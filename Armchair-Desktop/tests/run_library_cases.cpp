// Runs the scenarios of make_library_cases.py through the C++ ResumeStore, ContinueList and ShowState.
#include <fstream>
#include <memory>
#include <sstream>
#include "../core/library.h"
using namespace arm;

static Json state_of(const MemorySettings& m) {
    Json o = Json::object();
    for (const auto& kv : m.m_) { auto j = Json::parse(kv.second); o.set(kv.first, j ? *j : Json(kv.second)); }
    return o;
}
static Json list_of(const std::vector<Json>& v) { Json a = Json::array(); for (const auto& x : v) a.push(x); return a; }

int main(int argc, char** argv) {
    std::ifstream f(argv[1]); std::stringstream ss; ss << f.rdbuf();
    auto doc = Json::parse(ss.str());
    Json out = Json::array();
    const Json cases = *doc;
    for (const auto& c : cases.items()) {
        MemorySettings m;
        std::string k = c.get("k").str();
        std::string key = k == "resume" ? "armchair/resume" : k == "continue" ? "armchair/continue_movies" : "armchair/showstate";
        if (c.get("init").is_string()) m.set(key, c.get("init").str());
        bool priv = c.get("priv").boolean();
        auto pf = [priv] { return priv; };
        std::unique_ptr<lib::ResumeStore> rs; std::unique_ptr<lib::ContinueList> cl; std::unique_ptr<lib::ShowState> sh;
        auto make = [&] {
            if (k == "resume") { rs = std::make_unique<lib::ResumeStore>(m); rs->priv = pf; }
            else if (k == "continue") { cl = std::make_unique<lib::ContinueList>(m, "movies"); cl->priv = pf; }
            else { sh = std::make_unique<lib::ShowState>(m); sh->priv = pf; }
        };
        make();
        Json res = Json::array();
        const Json ops = c.get("ops");
        for (const auto& op : ops.items()) {
            std::string name = op.at(0).str();
            std::vector<Json> a; for (size_t i = 1; i < op.size(); i++) a.push_back(op.at(i));
            Json r;
            if (name == "new") make();
            else if (k == "resume") {
                if (name == "update") r = Json(rs->update(a[0].str(), a[1].str(), a[2].str(), a[3].number(), a[4].number(), a[5].number()));
                else if (name == "get") r = rs->get(a[0].str());
                else if (name == "remove") r = Json(rs->remove(a[0].str()));
                else if (name == "items") r = list_of(rs->items());
                else r = Json(static_cast<int64_t>(rs->clear(static_cast<long long>(a[0].number()), a[1].number())));
            } else if (k == "continue") {
                if (name == "add") cl->add(a[0], a[1].number());
                else if (name == "remove") cl->remove(a[0]);
                else if (name == "items") r = list_of(cl->items());
                else r = Json(static_cast<int64_t>(cl->clear(static_cast<long long>(a[0].number()), a[1].number())));
            } else {
                if (name == "note_last") sh->note_last(a[0].str(), a[1].str(), a[2].number());
                else if (name == "last_episode") r = sh->has_last(a[0].str()) ? Json(sh->last_episode(a[0].str())) : Json();
                else if (name == "mark_seen") sh->mark_seen(a[0].str(), a[1].number());
                else if (name == "is_seen") r = Json(sh->is_seen(a[0].str()));
                else r = Json(static_cast<int64_t>(sh->clear(static_cast<long long>(a[0].number()), a[1].number())));
            }
            Json e = Json::object(); e.set("r", r); e.set("state", state_of(m));
            res.push(e);
        }
        out.push(res);
    }
    std::printf("%s\n", out.dump(true).c_str());
}
