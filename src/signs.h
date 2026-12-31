// SPDX-License-Identifier: GPL-3.0-or-later
// Enlace: the small signs in the list of friends.
#pragma once

// The same as a sign, 14 points wide around the middle of c: a house for the
// local network, the number of the protocol, or the friend in the middle.
static void draw_way(QPainter *g, const QPointF &c, const QColor &ink, const QString &via, const QFont &f)
{
    g->save(), g->translate(c), g->setPen(QPen(ink, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)), g->setBrush(Qt::NoBrush);
    if (via == "LAN") g->drawPolyline(QPolygonF{{-6, -.3}, {0, -5.4}, {6, -.3}}), g->drawPolyline(QPolygonF{{-4.2, -1.4}, {-4.2, 4.8}, {4.2, 4.8}, {4.2, -1.4}});
    else if (via == "bridge") {
        g->drawLine(QPointF(-6.3, 3), QPointF(6.3, 3)), g->drawArc(QRectF(-4.6, -3.6, 9.2, 13.2), 0, 180 * 16);
        for (double x : {-2.4, 0., 2.4}) g->drawLine(QPointF(x, x ? -2.4 : -3.4), QPointF(x, 3));
    } else {
        QFont small = f;
        small.setPixelSize(9), small.setBold(true);
        g->drawRoundedRect(QRectF(-5.5, -5.5, 11, 11), 3, 3), g->setFont(small);
        g->drawText(QRectF(-5.5, -5.5, 11, 11), Qt::AlignCenter, via.right(1) == "P" ? QString("T") : via.right(1)); // IPv6, IPv4, TCP
    }
    g->restore();
}
// what this person may do as a manager of the network, 0 for almost everybody: 1 = invite, 2 = remove. See src/manager.h
static int post_of(const QJsonObject &n, const QString &who)
{
    for (const auto &x : n["managers"].toArray()) if (x.toObject()["id"] == who) return x.toObject()["can"].toInt();
    return 0;
}
// a network that belongs to nobody, see src/organic.h: each member can invite
static bool organic(const QJsonObject &n) { return n["organic"].isObject(); }
static bool hosts(const QJsonObject &n) { return n["mine"].toBool() || n["post"].toInt() & 1 || (organic(n) && (n["state"] == "member" || n["state"] == "paused")); } // this PC can invite to it
// who owns a network, or is one of its administrators
static bool rules(const QJsonObject &n, const QString &who) { return n["admins"].isArray() ? n["admins"].toArray().contains(who) : n["owner"] == who; }
// who let this friend into it, after the line below the name
static QString let_in_by(const QJsonObject &d) { return d["by"].toString().isEmpty() ? QString() : T("  ·  invited by ", "  ·  por ") + d["by"].toString(); }
static void draw_nobody(QPainter *g, const QPointF &c) // three friends and no crown
{
    g->save(), g->translate(c), g->setPen(QPen(QColor(0x8f, 0xc0, 0x9a), 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)), g->setBrush(Qt::NoBrush);
    const QPointF at[] = {{0, -4.4}, {-4.8, 3.4}, {4.8, 3.4}};
    for (int i = 0; i < 3; i++) g->drawLine(at[i] + (at[(i + 1) % 3] - at[i]) * .3, at[i] + (at[(i + 1) % 3] - at[i]) * .7);
    g->setBrush(g->pen().color());
    for (const QPointF &p : at) g->drawEllipse(p, 1.7, 1.7);
    g->restore();
}
static void draw_crown(QPainter *g, const QPointF &c, bool full = true) // not full: a manager
{
    g->save(), g->translate(c), g->setPen(QPen(QColor(0xd8, 0xb4, 0x62), 1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)), g->setBrush(full ? QBrush(g->pen().color()) : QBrush(Qt::NoBrush));
    g->drawPolygon(QPolygonF{{-4.6, 3.8}, {-5.8, -2.6}, {-2.6, -.2}, {0, -4.4}, {2.6, -.2}, {5.8, -2.6}, {4.6, 3.8}});
    g->restore();
}
