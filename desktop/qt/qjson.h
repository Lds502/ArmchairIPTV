// Json <-> QVariant, for the places QML and the C++ core meet (model roles, slot arguments, signal payloads).
// NOT COMPILED OR TESTED YET: it needs Qt 6 and is built with the application.
#pragma once
#include <QString>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include "../core/json_value.h"

namespace arm {

inline QString qs(const std::string& s) {
    return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size()));
}
inline std::string ss(const QString& s) {
    return s.toUtf8().toStdString();
}

inline QVariant to_variant(const Json& j) {
    switch (j.type()) {
    case Json::Null: return QVariant();
    case Json::Bool: return QVariant(j.truthy());
    case Json::Int: return QVariant(static_cast<qlonglong>(j.integer()));
    case Json::Double: return QVariant(j.number());
    case Json::String: return QVariant(qs(j.str()));
    case Json::Array: {
        QVariantList l;
        const Json a = j;
        for (const auto& x : a.items()) l.push_back(to_variant(x));
        return l;
    }
    case Json::Object: {
        QVariantMap m;
        const Json o = j;
        for (const auto& kv : o.members()) m.insert(qs(kv.first), to_variant(kv.second));
        return m;
    }
    }
    return QVariant();
}

inline Json from_variant(const QVariant& v) {
    switch (v.typeId()) {
    case QMetaType::UnknownType:
    case QMetaType::Nullptr: return Json();
    case QMetaType::Bool: return Json(v.toBool());
    case QMetaType::Int:
    case QMetaType::LongLong:
    case QMetaType::UInt:
    case QMetaType::ULongLong:
    case QMetaType::Long:
    case QMetaType::Short: return Json(static_cast<int64_t>(v.toLongLong()));
    case QMetaType::Double:
    case QMetaType::Float: return Json(v.toDouble());
    case QMetaType::QString: return Json(ss(v.toString()));
    case QMetaType::QVariantList: {
        Json a = Json::array();
        for (const auto& x : v.toList()) a.push(from_variant(x));
        return a;
    }
    case QMetaType::QVariantMap: {
        Json o = Json::object();
        const QVariantMap m = v.toMap();
        for (auto it = m.cbegin(); it != m.cend(); ++it) o.set(ss(it.key()), from_variant(it.value()));
        return o;
    }
    case QMetaType::QStringList: {
        Json a = Json::array();
        for (const auto& x : v.toStringList()) a.push(Json(ss(x)));
        return a;
    }
    default: return Json(ss(v.toString()));
    }
}

}  // namespace arm
