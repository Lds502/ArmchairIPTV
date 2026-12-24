// The channel grid's and the poster grid's models for QML (model.py): QAbstractListModel on top of core/channel_model.h.
// NOT COMPILED OR TESTED YET: it needs Qt 6 and is built with the application. The logic underneath is tested (run_model_cases).
#pragma once
#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QTimer>
#include <functional>
#include "../core/channel_model.h"
#include "../core/guide_fetch.h"
#include "qjson.h"

namespace arm {

class ChannelModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles { NumRole = Qt::UserRole + 1, NameRole, IconRole, NowRole, NextRole, FavRole, BlocksRole };

    explicit ChannelModel(QObject* parent = nullptr) : QAbstractListModel(parent) {
        rows_.changed = [this](int a, int b, unsigned roles) {
            QList<int> r;
            if (roles & ChannelRows::R_NOW) r << NowRole;
            if (roles & ChannelRows::R_NEXT) r << NextRole;
            if (roles & ChannelRows::R_BLOCKS) r << BlocksRole;
            if (roles & ChannelRows::R_FAV) r << FavRole;
            emit dataChanged(index(a), index(b), r);
        };
        rows_.begin_reset = [this] { beginResetModel(); };
        rows_.end_reset = [this] { endResetModel(); };
        rows_.want_epg = [this](const Json& sid) { emit wantEpg(to_variant(sid)); };
        rows_.want_week = [this](const Json& sid) { emit wantWeek(to_variant(sid)); };
        rows_.arm_flush = [this](int ms) { QTimer::singleShot(ms, this, [this] { rows_.flush(); }); };
    }
    ChannelRows& rows() { return rows_; }
    const ChannelRows& rows() const { return rows_; }

    QHash<int, QByteArray> roleNames() const override {
        return {{NumRole, "num"},   {NameRole, "name"}, {IconRole, "icon"},    {NowRole, "now"},
                {NextRole, "next"}, {FavRole, "fav"},   {BlocksRole, "blocks"}};
    }
    int rowCount(const QModelIndex& parent = QModelIndex()) const override { return parent.isValid() ? 0 : rows_.row_count(); }
    QVariant data(const QModelIndex& ix, int role = Qt::DisplayRole) const override {
        if (!ix.isValid()) return QVariant();
        ChannelRows::Role r;
        switch (role) {
        case Qt::DisplayRole:
        case NameRole: r = ChannelRows::NAME; break;
        case NumRole: r = ChannelRows::NUM; break;
        case IconRole: r = ChannelRows::ICON; break;
        case NowRole: r = ChannelRows::NOW; break;
        case NextRole: r = ChannelRows::NEXT; break;
        case FavRole: r = ChannelRows::FAV; break;
        case BlocksRole: r = ChannelRows::BLOCKS; break;
        default: return QVariant();
        }
        // asking can ask for the guide (wantEpg / wantWeek): data() is const to Qt, the rows are not
        return to_variant(const_cast<ChannelRows&>(rows_).data(ix.row(), r));
    }

    void setRows(std::vector<Json> rows, const std::set<std::string>& favs) { rows_.set_rows(std::move(rows), favs); }
    void setEpg(const Json& sid, const Json& info) { rows_.set_epg(sid, info); }
    void setWeek(const Json& sid, const std::vector<Json>& progs) { rows_.set_week(sid, progs); }
    void setDay(int d) { rows_.set_day(d); }
    void setFav(const Json& sid, bool on) { rows_.set_fav(sid, on); }
    void clearEpg() { rows_.clear_epg(); }
    int day() const { return rows_.day; }
    void setBatchMs(int ms) { rows_.batch_ms = ms; }

signals:
    void wantEpg(const QVariant& sid);
    void wantWeek(const QVariant& sid);

private:
    ChannelRows rows_;
};

// Films or shows with the index the grid needs. A long list takes many frames to build, so a worker builds it.
struct ItemList {
    std::vector<Json> rows;
    std::unordered_map<std::string, std::vector<int>> by_icon;
    ItemList() = default;
    explicit ItemList(std::vector<Json> r) : rows(std::move(r)) {
        for (int i = 0; i < static_cast<int>(rows.size()); i++) {
            std::string icon = rows[i].get("icon").is_string() ? rows[i].get("icon").str() : "";
            if (!icon.empty()) by_icon[icon].push_back(i);
        }
    }
};

// Movies or series of one category, for the poster grid.
class ItemModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles { NameRole = Qt::UserRole + 1, IconRole, SubRole, PlotRole, KindRole, RatingRole, FavRole };

    explicit ItemModel(QObject* parent = nullptr, ArtCache* art = nullptr) : QAbstractListModel(parent), art_(art) {}
    void set_art(ArtCache* a) { art_ = a; }
    std::function<std::string(const std::string&)> namer;  // shows a title differently (prefixes off)
    std::function<std::string(const std::string&)> file_url = [](const std::string& p) { return plat::file_url(p); };

    QHash<int, QByteArray> roleNames() const override {
        return {{NameRole, "name"}, {IconRole, "icon"},     {SubRole, "sub"}, {PlotRole, "plot"},
                {KindRole, "kind"}, {RatingRole, "rating"}, {FavRole, "fav"}};
    }
    int rowCount(const QModelIndex& parent = QModelIndex()) const override {
        return parent.isValid() ? 0 : static_cast<int>(rows_.size());
    }
    const Json* row(int i) const { return i >= 0 && i < static_cast<int>(rows_.size()) ? &rows_[i] : nullptr; }

    void setFav(int i, bool on) {
        if (i < 0 || i >= static_cast<int>(rows_.size())) return;
        rows_[i].set("fav", Json(on));
        emit dataChanged(index(i), index(i), {FavRole});
    }
    QVariant data(const QModelIndex& ix, int role = Qt::DisplayRole) const override {
        if (!ix.isValid() || ix.row() < 0 || ix.row() >= static_cast<int>(rows_.size())) return QVariant();
        const Json& r = rows_[ix.row()];
        if (role == IconRole && art_) {
            std::string icon = r.get("icon").str();
            if (icon.empty()) return QString();
            std::string path = art_->local(icon, "poster");
            if (!path.empty()) return qs(file_url(path));
            art_->request(icon, "poster");  // drawn: fetch it
            return QString();
        }
        const char* key = "name";
        switch (role) {
        case IconRole: key = "icon"; break;
        case SubRole: key = "sub"; break;
        case PlotRole: key = "plot"; break;
        case KindRole: key = "kind"; break;
        case RatingRole: key = "rating"; break;
        case FavRole: key = "fav"; break;
        default: break;
        }
        if (role == NameRole && namer) return qs(namer(r.get("name").is_string() ? r.get("name").str() : ""));
        Json v = r.get(key);
        if (!r.find(key)) return role == FavRole ? QVariant(false) : QVariant(QString());
        return to_variant(v);
    }
    void refreshNames() {
        if (!rows_.empty()) emit dataChanged(index(0), index(static_cast<int>(rows_.size()) - 1), {NameRole});
    }
    // Hands back the list it replaces: freeing a long one is also work for a worker.
    ItemList setRows(ItemList list) {
        beginResetModel();
        rows_.swap(list.rows);
        by_icon_.swap(list.by_icon);
        endResetModel();
        if (art_) {  // the first screenful, first
            for (int i = std::min<int>(150, static_cast<int>(rows_.size())) - 1; i >= 0; i--) {
                std::string icon = rows_[i].get("icon").is_string() ? rows_[i].get("icon").str() : "";
                if (!icon.empty()) art_->request(icon, "poster");
            }
        }
        return list;
    }
    void artReady(const std::string& url) {
        auto it = by_icon_.find(url);
        if (it == by_icon_.end()) return;
        for (int i : it->second) emit dataChanged(index(i), index(i), {IconRole});
    }

private:
    std::vector<Json> rows_;
    std::unordered_map<std::string, std::vector<int>> by_icon_;
    ArtCache* art_ = nullptr;
};

}  // namespace arm
