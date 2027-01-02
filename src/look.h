// SPDX-License-Identifier: GPL-3.0-or-later
// Enlace: how the windows look, dark or light. Every colour is in this table and nowhere else, by what it is for. Drawn
// with look::text and the others; written in a style sheet as @text. Included by window.cpp.
//
// The desktop says whether it is light or dark, and its accent colour: see SystemLook in window.cpp. There are two
// manners, as the programs of GNOME and as the ones of Plasma, and the person can choose each in Settings, General.
//
// What shows a screen, a picture or a video stays dark also in the light look: see night().
#pragma once

namespace look {
#define LOOK_COLOURS \
    X(back, 0xff18191c, 0xfff2f2f5) /* the window */ \
    X(card, 0xff212327, 0xffffffff) /* a group of things on it */ \
    X(over, 0xff292b30, 0xfff0f0f4) /* under the pointer */ \
    X(raised, 0xff2f3238, 0xffe6e6eb) /* a button, and what is chosen in a list */ \
    X(raised_hot, 0xff383b42, 0xffdcdce2) \
    X(sunk, 0xff292b30, 0xffd2d2d9) /* held down */ \
    X(line, 0xff2c2e34, 0xffdcdde2) /* between two parts */ \
    X(text, 0xfff0f0f2, 0xff1e1f24) \
    X(soft, 0xffa6a8b0, 0xff5a5d67) \
    X(faint, 0xff747780, 0xff6b6e78) \
    X(trouble, 0xffe59a9a, 0xffb4323a) \
    X(online, 0xff4ad27d, 0xff1f9e57) \
    X(relayed, 0xfff5c242, 0xffc98a00) \
    X(bright, 0xffffffff, 0xff000000) /* more than text */ \
    X(strong, 0xffececef, 0xff2a6fd0) /* the button that matters, and what is on */ \
    X(on_strong, 0xff18191c, 0xffffffff) /* written on it */ \
    X(strong_hot, 0xffffffff, 0xff3a7de0) \
    X(strong_down, 0xffcfd0d5, 0xff215bb0) \
    X(strong_off, 0xff33363c, 0xffc9d6ec) \
    X(strong_none, 0xff7d8088, 0xff71809b) \
    X(off, 0xff25272b, 0xffededf1) /* what cannot be used */ \
    X(off_text, 0xff6a6d75, 0xffa1a3ac) \
    X(field, 0xff131416, 0xffffffff) /* where one writes */ \
    X(field_off, 0xff1c1d21, 0xfff0f0f3) \
    X(edge, 0xff2f3238, 0xffcfd0d7) /* around it */ \
    X(edge_hot, 0xff4a4e57, 0xffb2b4be) \
    X(focus, 0xff747780, 0xff2a6fd0) \
    X(select, 0xff4a4e57, 0xffbcd4f8) \
    X(chosen, 0xff33363c, 0xffdee8f8) \
    X(held, 0xff3a3d45, 0xffe3e4ea) \
    X(pick, 0xff131416, 0xffe6e6eb) /* a row of choices, and the one that is taken */ \
    X(pick_edge, 0xff2f3238, 0xffdcdde2) \
    X(pick_on, 0xff3a3d45, 0xffffffff) \
    X(pick_off, 0xff5b5e66, 0xffaeb0b9) \
    X(groove, 0xff131416, 0xffdfe0e6) \
    X(pop, 0xff292b30, 0xffffffff) /* menus and tips */ \
    X(pop_edge, 0xff3a3d45, 0xffd0d1d8) \
    X(scroll, 0xff3a3d45, 0xffc6c7cf) \
    X(scroll_hot, 0xff565a64, 0xffa5a7b1) \
    X(track, 0xff383b43, 0xffc8c9d1) /* a switch that is off */ \
    X(track_hot, 0xff42464f, 0xffb9bbc4) \
    X(knob, 0xffa6a8b0, 0xffffffff) \
    X(knob_on, 0xff18191c, 0xffffffff) \
    X(note, 0xffececef, 0xff2b2d33) /* a word at the bottom that goes away */ \
    X(on_note, 0xff18191c, 0xfff6f6f8) \
    X(note_bad, 0xff4a2f31, 0xfffbdfe1) \
    X(on_note_bad, 0xfff6dcdc, 0xff7c1d25) \
    X(mine, 0xff363941, 0xffd8e6fc) /* what I said */ \
    X(mine_up, 0xff4a4e58, 0xffb4cff5) \
    X(face, 0xff4a4e58, 0xffcfd8e8) /* who has no photo */ \
    X(dash, 0xff4a4e57, 0xffb2b4be) \
    X(rail, 0x3cffffff, 0x30000000) /* what has not played yet */ \
    X(rail_up, 0x48ffffff, 0x3c000000) \
    X(end, 0xff4e2c32, 0xfffbdfe1) /* to end a call */ \
    X(end_hot, 0xff67343c, 0xfff6ccd0) \
    X(on_end, 0xffffb7b8, 0xffa3222c) \
    X(spoke, 0xff386551, 0xffb2e0c6) \
    X(live, 0xffff6b6b, 0xffdd353b) /* somebody is in this PC */ \
    X(relay, 0xff8fc09a, 0xff3c8a55) \
    X(crown, 0xffd8b462, 0xffa87a10)

enum Role {
#define X(n, d, l) R_##n,
    LOOK_COLOURS
#undef X
    Roles
};
static const struct { const char *name; QRgb dark, light; } table[Roles] = {
#define X(n, d, l) {#n, d, l},
    LOOK_COLOURS
#undef X
};
static bool light;                                            // the windows, see wear()
static QColor hue[Roles];                                     // as it is now; what is being painted may be a dark one
static bool plasma;                                            // the manner; else the one of GNOME
static QColor accent;                                         // of the desktop; not valid: it says none
static QRgb scheme[2][Roles];                                 // [1] is dark, see colours()
static QColor of(Role r, bool dark) { return QColor::fromRgba(scheme[dark][r]); }

static QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * t), float(a.greenF() + (b.greenF() - a.greenF()) * t), float(a.blueF() + (b.blueF() - a.blueF()) * t));
}
static double luminance(const QColor &c)
{
    auto f = [](double x) { return x <= .04045 ? x / 12.92 : std::pow((x + .055) / 1.055, 2.4); };
    return .2126 * f(c.redF()) + .7152 * f(c.greenF()) + .0722 * f(c.blueF());
}
// The dark greys of the programs of GNOME. In the light the ones of the table are near enough
static void gnome(bool dark)
{
    static constexpr struct { Role r; QRgb c; } greys[] = {
        {R_back, 0xff222226}, {R_card, 0xff303035}, {R_over, 0xff3a3a3f}, {R_raised, 0xff434348}, {R_raised_hot, 0xff4d4d53}, {R_sunk, 0xff3a3a3f}, {R_line, 0xff3b3b40},
        {R_text, 0xfff7f7f8}, {R_soft, 0xffb9b9bf}, {R_faint, 0xff8e8e96}, {R_off, 0xff37373c}, {R_off_text, 0xff7a7a82}, {R_field, 0xff1d1d20}, {R_field_off, 0xff262629}, {R_edge, 0xff47474d}, {R_edge_hot, 0xff5f5f67},
        {R_select, 0xff56565e}, {R_chosen, 0xff434348}, {R_held, 0xff4a4a50}, {R_pick, 0xff1d1d20}, {R_pick_edge, 0xff3b3b40}, {R_pick_on, 0xff4a4a50}, {R_pick_off, 0xff66666e}, {R_groove, 0xff1d1d20},
        {R_pop, 0xff36363a}, {R_pop_edge, 0xff4a4a50}, {R_scroll, 0xff4e4e55}, {R_scroll_hot, 0xff6a6a72}, {R_track, 0xff4e4e55}, {R_track_hot, 0xff5a5a62}, {R_knob, 0xffd6d6da}, {R_mine, 0xff45454c}, {R_mine_up, 0xff5a5a62}, {R_face, 0xff5a5a62}, {R_dash, 0xff5a5a62}};
    if (dark) for (auto &g : greys) scheme[1][g.r] = g.c;
}
// A colour of the theme that the person chose in Plasma; not valid: Plasma did not write it
static QColor plasma_says(const char *key)
{
    const QStringList l = QSettings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/kdeglobals", QSettings::IniFormat).value(key).toStringList();
    return l.size() < 3 ? QColor() : QColor(l[0].toInt(), l[1].toInt(), l[2].toInt());
}
// Those of Plasma come from four of its theme, and without them from Breeze
static void breeze(bool dark)
{
    QColor B = dark ? 0x202326 : 0xeff0f1, V = dark ? 0x141618 : 0xffffff, T = dark ? 0xfcfcfc : 0x232629;
    const QColor A = accent, b = plasma_says("Colors:Window/BackgroundNormal"), v = plasma_says("Colors:View/BackgroundNormal"), t = plasma_says("Colors:Window/ForegroundNormal");
    if (b.isValid() && v.isValid() && t.isValid() && (luminance(b) < luminance(t)) == dark) B = b, V = v, T = t; // the theme can be dark while this window is light
    const QColor C = dark ? mix(B, Qt::white, .045) : mix(B, V, .75); // what lies on the window
    auto put = [dark](Role r, const QColor &c) { scheme[dark][r] = c.rgba(); };
    auto on = [&](const QColor &under, double k) { return mix(under, T, k); };
    put(R_back, B), put(R_card, C), put(R_over, on(C, .06)), put(R_raised, on(C, .07)), put(R_raised_hot, on(C, .12)), put(R_sunk, on(C, .17)), put(R_line, on(B, .15));
    put(R_text, T), put(R_soft, mix(T, B, .28)), put(R_faint, mix(T, B, .44)), put(R_off, on(C, .03)), put(R_off_text, mix(T, B, .6));
    put(R_field, V), put(R_field_off, mix(V, B, .6)), put(R_edge, on(C, .24)), put(R_edge_hot, mix(A, C, .2)), put(R_chosen, mix(V, A, .3)), put(R_select, mix(V, A, .5)), put(R_held, on(C, .1));
    put(R_pick, on(B, .05)), put(R_pick_edge, on(C, .2)), put(R_pick_on, dark ? on(C, .16) : V), put(R_pick_off, mix(T, B, .65)), put(R_groove, on(B, .14));
    put(R_pop, C), put(R_pop_edge, on(C, .22)), put(R_scroll, on(B, .28)), put(R_scroll_hot, on(B, .42)), put(R_track, on(B, .24)), put(R_track_hot, on(B, .31)), put(R_knob, dark ? QColor(0xd8dadc) : QColor(Qt::white));
    put(R_mine, mix(C, A, .2)), put(R_mine_up, mix(C, A, .38)), put(R_face, mix(C, A, .26)), put(R_dash, on(B, .3));
}
// All the colours, for the manner and the accent of now
static void colours()
{
    for (int i = 0; i < Roles; i++) scheme[0][i] = table[i].light, scheme[1][i] = table[i].dark;
    if (plasma && !accent.isValid()) accent = plasma_says("General/AccentColor"); // its portal did not always say it
    if (plasma && !accent.isValid()) accent = plasma_says("Colors:Selection/BackgroundNormal");
    if (plasma && !accent.isValid()) accent = QColor(0x3daee9);
    for (bool dark : {false, true}) {
        plasma ? breeze(dark) : gnome(dark);
        const QColor A = accent, C = of(R_card, dark);
        if (!A.isValid()) continue;
        auto put = [dark](Role r, const QColor &c) { scheme[dark][r] = c.rgba(); };
        const bool ink = 1.05 / (luminance(A) + .05) < 2.4; // white would not be read on it
        const QColor W = ink ? QColor(0x18, 0x19, 0x1c) : QColor(Qt::white);
        put(R_strong, A), put(R_on_strong, W), put(R_knob_on, W), put(R_strong_hot, mix(A, Qt::white, .13)), put(R_strong_down, mix(A, Qt::black, .16)), put(R_focus, A);
        put(R_strong_off, mix(C, A, .3)), put(R_strong_none, mix(of(R_text, dark), mix(C, A, .3), .45));
        if (!dark && !plasma) put(R_select, mix(C, A, .33)), put(R_chosen, mix(C, A, .16)), put(R_mine, mix(C, A, .18)), put(R_mine_up, mix(C, A, .36)), put(R_face, mix(C, A, .22));
    }
}
static bool load(bool dark) { if (!scheme[1][0]) colours(); for (int i = 0; i < Roles; i++) hue[i] = of(Role(i), dark); return dark; }
static bool dim = load(true);                                 // these are the dark ones
#define X(n, d, l) [[maybe_unused]] static const QColor &n = hue[R_##n];
LOOK_COLOURS
#undef X
static QColor day(Role r) { return of(r, !light); }           // the colour of the window, whoever is painted

static const char *const sheet = R"(
QPushButton { background: @raised; color: @text; border: 1px solid transparent; border-radius: 9px; padding: 8px 16px; font-weight: 600; }
QPushButton:hover { background: @raised_hot; } QPushButton:pressed { background: @sunk; } QPushButton:focus { border-color: @focus; }
QPushButton:disabled { background: @off; color: @off_text; }
QPushButton[main="true"] { background: @strong; color: @on_strong; }
QPushButton[main="true"]:hover { background: @strong_hot; } QPushButton[main="true"]:pressed { background: @strong_down; }
QPushButton[main="true"]:disabled { background: @strong_off; color: @strong_none; }
QPushButton[small="true"] { padding: 4px 12px; border-radius: 7px; }
QLineEdit, QListWidget { background: @field; color: @text; border: 1px solid @edge; border-radius: 9px; padding: 8px 10px; selection-background-color: @select; }
QLineEdit:focus, QListWidget:focus { border-color: @focus; }
QListWidget { padding: 4px; outline: 0; } QListWidget::item { padding: 6px 8px; border-radius: 6px; } QListWidget::item:selected { background: @chosen; color: @text; }
#pick { background: @pick; border: 1px solid @pick_edge; border-radius: 9px; }
QPushButton[pick="true"] { background: transparent; color: @soft; border-radius: 7px; padding: 6px 4px; }
QPushButton[pick="true"]:hover { color: @text; } QPushButton[pick="true"]:checked { background: @pick_on; color: @text; }
QPushButton[pick="true"]:disabled { color: @pick_off; } QPushButton[pick="true"]:checked:disabled { background: @off; color: @off_text; }
QTextEdit#said { background: transparent; border: 0; }
QPlainTextEdit#pen { color: @text; padding: 5px 6px; } QPlainTextEdit#pen:focus { border-color: @focus; } QPlainTextEdit#pen:disabled { background: @field_off; }
QToolButton { background: transparent; border: 0; border-radius: 7px; } QToolButton:hover { background: @held; }
QPlainTextEdit { background: @field; color: @soft; border: 1px solid @edge; border-radius: 9px; padding: 6px 8px; }
QProgressBar { background: @groove; border: 0; border-radius: 3px; max-height: 6px; } QProgressBar::chunk { background: @strong; border-radius: 3px; }
QTabWidget::pane { border: 0; border-top: 1px solid @line; } QTabWidget::tab-bar { left: 10px; }
QTabBar { background: transparent; } QTabBar::tab { background: transparent; color: @soft; border: 0; border-bottom: 2px solid transparent; border-top-left-radius: 7px; border-top-right-radius: 7px; padding: 11px 10px 9px 10px; margin-right: 6px; font-weight: 600; }
QTabBar::tab:hover { color: @text; } QTabBar::tab:selected { color: @text; border-bottom-color: @strong; } QTabBar::tab:selected:focus { background: @off; }
QScrollArea, QTreeWidget { background: transparent; border: 0; outline: 0; }
QScrollBar:vertical { background: transparent; width: 9px; margin: 2px; } QScrollBar::handle:vertical { background: @scroll; border-radius: 2px; min-height: 28px; }
QScrollBar::handle:vertical:hover { background: @scroll_hot; } QScrollBar::add-line, QScrollBar::sub-line { height: 0; } QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QComboBox { combobox-popup: 0; background: @field; color: @text; border: 1px solid @edge; border-radius: 9px; padding: 7px 10px; } QComboBox:hover { border-color: @edge_hot; } QComboBox:focus { border-color: @focus; }
QComboBox::drop-down { border: 0; width: 28px; } QComboBox QAbstractItemView { background: @pop; color: @text; border: 1px solid @pop_edge; selection-background-color: @held; selection-color: @text; outline: 0; padding: 4px; } QComboBox QAbstractItemView::item { min-height: 26px; padding: 0 8px; border: 0; border-radius: 6px; } QComboBox QAbstractItemView::item:selected { background: @held; color: @text; } QComboBox QAbstractItemView::item:disabled { color: @off_text; }
QMenu { background: @pop; color: @text; border: 1px solid @pop_edge; border-radius: 10px; padding: 5px; }
QMenu::item { padding: 7px 18px 7px 12px; border-radius: 6px; } QMenu::item:selected { background: @held; } QMenu::item:disabled { color: @faint; background: transparent; } QMenu::separator { height: 1px; background: @pop_edge; margin: 5px 8px; }
QToolTip { background: @pop; color: @text; border: 1px solid @pop_edge; padding: 5px; }
)";
// Plasma has straighter corners, and things closer to each other
static double round(double r) { return plasma ? r > 5 ? std::ceil(r / 2) : r : r; }
static QString corners(const QString &t)
{
    if (!plasma) return t;
    static const QRegularExpression corner("radius: ([0-9]+)px");
    QString o;
    qsizetype at = 0;
    for (auto i = corner.globalMatch(t); i.hasNext();) { const auto m = i.next(); o += t.mid(at, m.capturedStart(1) - at) + QString::number(int(round(m.captured(1).toInt()))), at = m.capturedEnd(1); }
    return o + t.mid(at);
}
static QString whole() // the sheet of everything
{
    QString t = corners(sheet);
    if (!plasma) return t;
    t.replace("border: 1px solid transparent; border-radius: 5px; padding: 8px 16px", "border: 1px solid @edge; border-radius: 5px; padding: 6px 14px").replace("QPushButton:hover { background: @raised_hot; }", "QPushButton:hover { background: @raised_hot; border-color: @focus; }");
    return t + "QPushButton[main=\"true\"] { border-color: @strong_down; } QPushButton[main=\"true\"]:disabled { border-color: transparent; } QPushButton[pick=\"true\"] { border-color: transparent; }";
}
// a style sheet or a text with @names, in colours
static QString css(const QString &t, bool dark)
{
    static const QRegularExpression name("@([a-z_]+)");
    QString o;
    qsizetype at = 0;
    for (auto i = name.globalMatch(t); i.hasNext();) {
        const auto m = i.next();
        int r = 0;
        while (r < Roles && m.captured(1) != QLatin1String(table[r].name)) r++;
        o += t.mid(at, m.capturedStart() - at), at = m.capturedEnd();
        if (r < Roles) { const QColor c = of(Role(r), dark); o += c.alpha() == 255 ? c.name() : QString("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha()); }
    }
    return o + t.mid(at);
}
static bool dark(const QWidget *w) // this one
{
    for (; light && w; w = w->isWindow() ? nullptr : w->parentWidget()) if (w->property("night").toBool()) return true;
    return !light;
}
static QPalette palette(bool dark)
{
    auto c = [dark](Role r) { return of(r, dark); };
    QPalette p(c(R_raised), c(R_back));
    for (auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText, QPalette::BrightText}) p.setColor(r, c(R_text)), p.setColor(QPalette::Disabled, r, c(R_faint));
    p.setColor(QPalette::Base, c(R_field)), p.setColor(QPalette::AlternateBase, c(R_card)), p.setColor(QPalette::ToolTipBase, c(R_pop));
    p.setColor(QPalette::Highlight, c(R_select)), p.setColor(QPalette::HighlightedText, c(R_text)), p.setColor(QPalette::PlaceholderText, c(R_faint));
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    p.setColor(QPalette::Accent, c(dark ? R_soft : R_strong));
#endif
    p.setColor(QPalette::Link, c(R_text));
    return p;
}
// What a widget has of its own is kept by name, so that it can change with the rest
static void again(QWidget *w)
{
    const bool d = dark(w);
    if (w->property("night").toBool()) w->setPalette(d && light ? palette(true) : QPalette()), w->setStyleSheet(light ? css(whole(), true) : QString());
    if (const QVariant v = w->property("css"); v.isValid()) w->setStyleSheet(css(corners(v.toString()), d));
    if (const QVariant v = w->property("html"); v.isValid()) static_cast<QLabel *>(w)->setText(css(v.toString(), d));
    if (const QVariant v = w->property("hue"); v.isValid()) { QPalette q = w->palette(); q.setColor(QPalette::WindowText, of(Role(v.toInt()), d)), w->setPalette(q); }
}
static void style(QWidget *w, const QString &t) { w->setProperty("css", t), again(w); }
static void html(QLabel *w, const QString &t) { w->setProperty("html", t), again(w); }
static void tint(QWidget *w, const QColor &c)
{
    for (int i = 0; i < Roles; i++) if (hue[i] == c) return w->setProperty("hue", i), again(w);
    QPalette q = w->palette();
    q.setColor(QPalette::WindowText, c), w->setPalette(q);
}
// This one and what is in it stay dark
static void night(QWidget *w)
{
    w->setProperty("night", true);
    if (!light) return;
    again(w);
    for (QWidget *x : w->findChildren<QWidget *>()) again(x);
}
// In Plasma the button that does it comes before the one that gives up. Here all are written the other way round
static void order(const QWidget *w)
{
    for (auto *h : w->findChildren<QHBoxLayout *>()) {
        if (h->count() != 2) continue;
        auto *no = qobject_cast<QPushButton *>(h->itemAt(0)->widget()), *yes = qobject_cast<QPushButton *>(h->itemAt(1)->widget());
        if (!no || !yes || no->property("main").toBool() || !yes->property("main").toBool()) continue;
        const int a = h->stretch(0), b = h->stretch(1);
        h->removeWidget(no), h->addWidget(no), h->setStretch(0, b), h->setStretch(1, a), QWidget::setTabOrder(yes, no);
        if (w->layout()) w->layout()->activate(); // before it is seen
    }
}
// Lines between the rows of a card, as GNOME has them. A row begins with a name in bold
static bool heads(const QLayoutItem *i)
{
    const QWidget *w = const_cast<QLayoutItem *>(i)->widget();
    const QLabel *l = w ? w->isHidden() ? nullptr : qobject_cast<const QLabel *>(w) : nullptr;
    if (w && !l && !w->isHidden() && w->layout()) return heads(w->layout());
    if (const QLayout *k = const_cast<QLayoutItem *>(i)->layout()) return k->count() && heads(k->itemAt(0));
    return l && l->font().bold();
}
static void lines(QPainter &g, const QVBoxLayout *in, const QRect &r)
{
    if (plasma) return;
    int above = -1; // where the one before ends
    g.setPen(QPen(line, 1));
    for (int i = 0; i < in->count(); i++) {
        const QLayoutItem *k = in->itemAt(i);
        if (k->isEmpty() || (!const_cast<QLayoutItem *>(k)->widget() && !const_cast<QLayoutItem *>(k)->layout())) continue;
        if (above >= 0 && heads(k)) g.drawLine(QPointF(r.left() + 16, (above + k->geometry().top()) / 2 + .5), QPointF(r.right() - 15, (above + k->geometry().top()) / 2 + .5));
        above = k->geometry().bottom();
    }
}
// Once there was a light look, or the one of Plasma: each one is painted in the colours that it has
class Painter : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (!o->isWidgetType()) return false;
        auto *w = static_cast<QWidget *>(o);
        if (e->type() == QEvent::Show && plasma && w->isWindow() && qobject_cast<QDialog *>(w)) order(w);
        if (e->type() != QEvent::Paint) return false;
        const bool d = dark(w);
        if (d != dim) dim = load(d);
        // a style sheet that changes above it gives a label the colour of before
        if (const QVariant v = w->property("hue"); v.isValid() && w->palette().color(QPalette::WindowText) != of(Role(v.toInt()), d)) again(w);
        return false;
    }
};
#ifdef Q_OS_WIN
// the title bar of every window in the colour of what is below it; Windows 10
// only knows light and dark
class Caption : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override
    {
        auto *w = e->type() == QEvent::Show && o->isWidgetType() ? static_cast<QWidget *>(o) : nullptr;
        if (w && w->isWindow() && (w->windowType() == Qt::Window || w->windowType() == Qt::Dialog)) {
            COLORREF c = RGB(back.red(), back.green(), back.blue());
            DwmSetWindowAttribute(reinterpret_cast<HWND>(w->winId()), 35 /* DWMWA_CAPTION_COLOR */, &c, sizeof c);
        }
        return false;
    }
};
#endif
static QSettings &file() { static QSettings f("enlace", "enlace"); return f; }
static struct { bool light = false; QColor accent; } desktop; // what it said the last time
// The look of every window, also of the ones that are open
static void wear()
{
    static Painter *painter;
    const QByteArray asked = qgetenv("ENLACE_LOOK"); // tests: "light", "dark plasma #ff8800"
    const QStringList a = QString::fromLatin1(asked).split(' ', Qt::SkipEmptyParts);
    const QString theme = a.isEmpty() ? file().value("look/theme").toString() : a.contains("light") ? "light" : "dark", manner = a.isEmpty() ? file().value("look/manner").toString() : a.contains("plasma") ? "plasma" : "gnome";
    light = theme == "light" || (theme != "dark" && desktop.light), accent = a.isEmpty() ? desktop.accent : a.last().startsWith('#') ? QColor(a.last()) : QColor();
    plasma = manner == "plasma" || (manner != "gnome" && qgetenv("XDG_CURRENT_DESKTOP").split(':').contains("KDE"));
    colours(), dim = load(!light);
    if ((light || plasma) && !painter) qApp->installEventFilter(painter = new Painter(qApp));
#ifdef Q_OS_WIN
    qApp->styleHints()->setColorScheme(light ? Qt::ColorScheme::Light : Qt::ColorScheme::Dark);
#endif
    qApp->setPalette(palette(!light)), qApp->setStyleSheet(css(whole(), !light));
    for (QWidget *w : QApplication::allWidgets()) again(w), w->update();
}
static void dress(QApplication &a)
{
#ifdef Q_OS_WIN
    a.installEventFilter(new Caption(&a));
#endif
    const QStringList was = file().value("look/desktop").toString().split(' '); // until it answers, as the last time
    desktop.light = was.value(0) == "light", desktop.accent = QColor(was.value(1));
    a.setStyle("Fusion"), wear();
}
}
using look::tint;
