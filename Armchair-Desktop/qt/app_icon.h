// The window and taskbar icon in the colour of the theme (appicon.py's make_icon and refresh_installed): a glowing A with a play
// button in it, on a dark tile tinted with the colour. Drawn with QPainter, so no SVG module is needed. NOT COMPILED OR TESTED
// YET: it needs Qt 6 and is built with the application.
#pragma once
#include <QColor>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QRadialGradient>
#include <string>
#include "../core/appicon.h"

namespace arm {

inline QIcon make_app_icon(const std::string& name) {
    const appicon::Palette p = appicon::palette(name);
    QColor accent(QString::fromStdString(p.accent)), hi(QString::fromStdString(p.hi));
    QIcon icon;
    for (int sz : {16, 24, 32, 48, 64, 128, 256}) {
        QPixmap pm(sz, sz);
        pm.fill(Qt::transparent);
        QPainter q(&pm);
        q.setRenderHint(QPainter::Antialiasing);
        const double k = sz / 100.0;
        const QRectF tile(0, 0, sz, sz);
        QLinearGradient g(0, 0, sz, sz);
        g.setColorAt(0, QColor(QString::fromStdString(p.bg1)));
        g.setColorAt(1, QColor(QString::fromStdString(p.bg2)));
        q.setBrush(QBrush(g));
        q.setPen(Qt::NoPen);
        q.drawRoundedRect(tile, 23 * k, 23 * k);
        QRadialGradient rg(QPointF(sz * 0.28, sz * 0.18), sz * 0.9);
        QColor c0 = accent;
        c0.setAlphaF(0.5);
        QColor c1 = accent;
        c1.setAlphaF(0.0);
        rg.setColorAt(0, c0);
        rg.setColorAt(1, c1);
        q.setBrush(QBrush(rg));
        q.drawRoundedRect(tile, 23 * k, 23 * k);
        q.translate(6 * k, 3 * k);
        q.scale(0.88 * k, 0.88 * k);
        QPainterPath a(QPointF(22, 85));
        a.lineTo(50, 19);
        a.lineTo(78, 85);
        QPainterPath t(QPointF(43.5, 59));
        t.lineTo(43.5, 77);
        t.lineTo(59, 68);
        t.closeSubpath();
        if (sz >= 32) {  // the glow
            QColor halo = accent;
            halo.setAlphaF(0.28);
            q.setBrush(Qt::NoBrush);
            q.setPen(QPen(halo, 20, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            q.drawPath(a);
        }
        QLinearGradient lg(35, 19, 65, 85);
        lg.setColorAt(0, hi);
        lg.setColorAt(1, accent);
        q.setBrush(Qt::NoBrush);
        q.setPen(QPen(QBrush(lg), 13, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        q.drawPath(a);
        q.setBrush(hi);
        q.setPen(QPen(hi, 3.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        q.drawPath(t);
        q.end();
        icon.addPixmap(pm);
    }
    return icon;
}

// KDE and GNOME on Wayland take the taskbar icon from the installed icon files, not from the running window: replace the ones
// already there (put by the installer or the AppImage's desktop integration) with the new colour.
inline void refresh_installed_icon(const QIcon& icon) {
#ifdef __linux__
    const QString root = QDir::homePath() + "/.local/share/icons/hicolor";
    for (int sz : {48, 64, 128, 256}) {
        const QString f = root + "/" + QString::number(sz) + "x" + QString::number(sz) + "/apps/armchairiptv.png";
        if (QFile::exists(f)) icon.pixmap(sz, sz).save(f, "PNG");
    }
#else
    (void)icon;
#endif
}

}  // namespace arm
