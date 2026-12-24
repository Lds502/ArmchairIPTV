// Category rows
// Part of class Backend (qt/backend.h): this file is included inside the class body, so it holds members, not a class of its own.

// ---- category rows ----
std::vector<Json> pins() const {
    std::vector<Json> v;
    std::string s = ss_get("armchair/pinned", "");
    size_t a = 0;
    while (a <= s.size()) {
        size_t b = s.find(',', a);
        if (b == std::string::npos) b = s.size();
        if (b > a) v.push_back(Json(s.substr(a, b - a)));
        a = b + 1;
    }
    return v;
}
std::vector<std::string> pin_names() const {
    std::vector<std::string> o;
    for (const auto& p : pins()) o.push_back(p.str());
    return o;
}
std::vector<Json> shown(const std::vector<Json>& cats_in) {
    std::vector<Json> cats = cats_in;
    if (!recentRow()) {
        cats.erase(std::remove_if(cats.begin(), cats.end(), [](const Json& c) { return py_str(c.get("id")) == RECENT_ID; }),
                   cats.end());
    }
    if (section_ == "tv" && !favRow())
        cats.erase(std::remove_if(cats.begin(), cats.end(), [](const Json& c) { return py_str(c.get("id")) == FAV_ID; }), cats.end());
    auto is_head = [](const Json& c) {
        std::string i = py_str(c.get("id"));
        return i == ALL_ID || i == FAV_ID || i == CONT_ID || i == REC_ID;
    };
    if (section_ == "movies" || section_ == "shows") {
        std::vector<Json> head, tail;
        for (const auto& c : cats) (is_head(c) ? head : tail).push_back(c);
        tail = order_vod_cats(tail, pref("vodgroups"));
        head.insert(head.end(), tail.begin(), tail.end());
        return head;
    }
    if (section_ == "tv" && ss(groupBy()) == "off" && ss(groupOrder()) != "provider") {
        std::vector<Json> head, tail;
        for (const auto& c : cats) {
            std::string i = py_str(c.get("id"));
            ((i == FAV_ID || i == RECENT_ID || i == ALL_ID || is_fav_id(c.get("id"))) ? head : tail).push_back(c);
        }
        std::stable_sort(tail.begin(), tail.end(), [](const Json& a, const Json& b) {
            return py_lower(py_str(or_(a.get("name"), Json("")))) < py_lower(py_str(or_(b.get("name"), Json(""))));
        });
        head.insert(head.end(), tail.begin(), tail.end());
        return head;
    }
    return cats;
}
// asked many times a second while a list is used: the answer only changes with these inputs
struct RowsKey {
    size_t n = 0;
    std::string open, order, by, vod;
    bool grouped = false, recent = false, favs = true;
    std::vector<std::string> pins;
    const void* cats = nullptr;
    bool operator==(const RowsKey& o) const {
        return n == o.n && open == o.open && order == o.order && by == o.by && vod == o.vod && grouped == o.grouped &&
               recent == o.recent && favs == o.favs && pins == o.pins && cats == o.cats;
    }
};
RowsKey rows_key_;
std::vector<Json> rows_hit_;
bool rows_have_ = false;
std::vector<Json> rows() {
    RowsKey k;
    k.n = cats_.size();
    k.open = open_[section_];
    k.by = ss(groupBy());
    k.grouped = k.by != "off" && section_ == "tv";
    k.recent = recentRow();
    k.favs = favRow();
    k.order = ss(groupOrder());
    k.pins = pin_names();
    k.vod = pref("vodgroups");
    k.cats = cats_.data();
    if (rows_have_ && rows_key_ == k) return rows_hit_;
    rows_hit_ = category_rows(shown(cats_), k.open, k.grouped, {FAV_ID, RECENT_ID, ALL_ID}, k.order, k.pins, k.by);
    rows_key_ = k;
    rows_have_ = true;
    return rows_hit_;
}
std::vector<Json> group_contents(const std::string& code) {
    for (const auto& e :
         group_categories(shown(cats_), {FAV_ID, RECENT_ID, ALL_ID}, ss(groupOrder()), pin_names(), ss(groupBy()))) {
        if (!(e.get("group") == Json(code))) continue;
        std::vector<Json> kids;
        {
            const Json ch = e.get("children");
            for (const auto& c : ch.items()) kids.push_back(c);
        }
        if (ss(groupOrder()) != "provider")
            std::stable_sort(kids.begin(), kids.end(), [](const Json& a, const Json& b) {
                return py_lower(py_str(a.get("name"))) < py_lower(py_str(b.get("name")));
            });
        std::vector<Json> out;
        for (const auto& c : kids) {
            Json o = Json::object();
            std::string id = py_str(c.get("id"));
            o.set("id", id);
            o.set("name", py_str(c.get("name")));
            auto it = counts_.find(id);
            o.set("count", static_cast<int64_t>(it == counts_.end() ? 0 : it->second));
            out.push_back(o);
        }
        return out;
    }
    return {};
}
