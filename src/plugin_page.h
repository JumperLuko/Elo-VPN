// SPDX-License-Identifier: GPL-3.0-or-later
//
// A window of a plugin, about a friend, a network or itself. The plugin has no
// screen: it says what goes there, in lines (kit/elo_plugin.h), and Elo draws it
// with its own controls. Above it is always who and what this is about, so a
// plugin cannot pass for Elo. Included by plugins_ui.h.
class PluginPage : public QDialog {
public:
    enum { Lines = 200, Long = 1000 };
    Service *s;
    QString id, where; // the plugin, and "friend ID", "net ID" or "all"
    QScrollArea *roll = new QScrollArea;
    QMap<QString, std::function<QString()>> values; // what each control has now
    QTimer soon;
    bool answered = true; // the plugin says what the controls have; else what was typed stays
    PluginPage(Service *sv, QWidget *p, const QString &plugin, const QString &what, const QString &who = {}) : QDialog(p), s(sv), id(plugin), where(what + (who.isEmpty() ? "" : " " + who))
    {
        auto &all = Plugins::all();
        const QJsonObject f = friend_of(s, who), n = net_of(s, who);
        const bool person = what == "friend";
        const QString name = Plugins::text(all.here[id], "name"), title = person ? called(f) : what == "net" ? n["name"].toString() : name;
        setAttribute(Qt::WA_DeleteOnClose), setWindowTitle(name);
        auto *v = new QVBoxLayout(this), *l = new QVBoxLayout;
        auto *h = new QHBoxLayout;
        v->setContentsMargins(18, 18, 18, 18), v->setSpacing(12);
        if (person) {
            auto *a = new Avatar(40);
            a->showPeer(s, f), h->addWidget(a);
        }
        l->setSpacing(1), l->addWidget(label(title, look::text, 1.25, true));
        if (what != "all") l->addWidget(label(person ? f["ip"].toString() : T("Everybody in this network", "Todos desta rede"), look::soft, .95));
        h->setSpacing(10), h->addLayout(l, 1), v->addLayout(h);
        roll->setWidgetResizable(true), roll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff), roll->setFocusPolicy(Qt::NoFocus), roll->setFrameShape(QFrame::NoFrame), roll->viewport()->setAutoFillBackground(false);
        v->addWidget(roll);
        soon.setSingleShot(true), connect(&soon, &QTimer::timeout, this, &PluginPage::draw);
        connect(this, &QDialog::finished, this, [this] { Plugins::all().say(id, "closed"); });
        resize(400, 10), put(new QWidget);
        all.show(id, this, [this](bool runs) { runs ? soon.isActive() ? void() : soon.start(40) : reject(); }), all.looked(id, what == "all" ? QString() : where);
        all.say(id, "open " + where + (person ? " " + f["key"].toString() + " " + f["ip"].toString() + " " + called(f) : what == "net" ? " " + n["name"].toString() : QString()));
        setFocusPolicy(Qt::ClickFocus), setFocus();
    }
private:
    static bool good(const QString &key) { static const QRegularExpression k("\\A[a-z][a-z0-9-]{0,39}\\z"); return k.match(key).hasMatch(); }
    static QString plain(const QString &t)
    {
        QString o = t.simplified().left(Long);
        return o.removeIf([](QChar c) { return !c.isPrint(); });
    }
    void press(const QString &key)
    {
        auto &all = Plugins::all();
        for (auto it = values.cbegin(); it != values.cend(); ++it) all.say(id, "value " + it.key() + " " + it.value()());
        answered = true;
        if (!all.say(id, "press " + key)) reject();
    }
    void put(QWidget *w)
    {
        w->setAutoFillBackground(false), delete roll->takeWidget(), roll->setWidget(w);
        const int wide = width() - 36, h = w->layout() ? w->layout()->totalHeightForWidth(wide) : 0;
        roll->setFixedHeight(qMin(qMax(h, 60), fits(this, 580) - 90)), fit_to(this);
    }
    void draw()
    {
        auto &all = Plugins::all();
        QStringList l = QString::fromUtf8(all.page(id)).split('\n');
        if (l.takeFirst() != where) return; // of the page before this one
        QMap<QString, QString> typed;
        for (auto it = values.cbegin(); it != values.cend() && !answered; ++it) typed[it.key()] = it.value()();
        const auto *had = focusWidget();
        const QString focus = had ? had->objectName() : QString();
        const int at = roll->verticalScrollBar()->value();
        values.clear(), answered = false;

        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        Card *c = nullptr;
        QHBoxLayout *beside = nullptr; // where the next button goes
        QLineEdit *enter = nullptr;    // which presses the next button
        QHBoxLayout *head = nullptr;
        v->setContentsMargins(0, 0, 0, 0), v->setSpacing(12);
        auto card = [&] { if (!c) c = new Card, v->addWidget(c); return c->in; };
        auto have = [&](const QString &key, const QString &told) { return typed.value(key, told); };
        for (const QString &x : l.mid(0, Lines)) {
            const QString what = x.section(' ', 0, 0);
            const bool named = what == "row" || what == "switch" || what == "tabs" || what == "pick" || what == "field" || what == "button" || what == "main";
            const QString key = named ? x.section(' ', 1, 1) : QString(), rest = plain(x.section(' ', named ? 2 : 1));
            if (named && (!good(key) || (values.contains(key) && what != "button" && what != "main"))) continue;
            if (what != "button" && what != "main") beside = nullptr, enter = nullptr;
            if (what == "card") {
                c = nullptr, head = nullptr, card();
                if (rest.isEmpty()) continue;
                auto *t = label(rest, look::text, 1, true);
                t->setWordWrap(false), t->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
                head = new QHBoxLayout, head->setSpacing(5), head->addWidget(t, 1), card()->addLayout(head);
            } else if (what == "hint" && head) head->addWidget(new Hint(T("What is this?", "O que é isto?"), rest.toHtmlEscaped()), 0, Qt::AlignVCenter), head = nullptr;
            else if (what == "text" || what == "error") {
                auto *t = label(rest, what == "text" ? look::soft : look::trouble, .95);
                t->setTextInteractionFlags(Qt::TextSelectableByMouse), card()->addWidget(t);
            } else if (what == "row") {
                const qint64 until = rest.section(' ', 0, 0).toLongLong();
                auto *h = new QHBoxLayout;
                auto *del = new Glyph(Glyph::Close, T("Remove", "Remover"));
                del->setObjectName(key), h->setSpacing(8), h->addWidget(label(rest.section(' ', 1)), 1);
                if (until > 0) {
                    const QDateTime end = QDateTime::fromSecsSinceEpoch(until);
                    auto *t = label(T("until ", "até ") + (end.date() == QDate::currentDate() ? QString() : QLocale(pt ? "pt_BR" : "en_US").toString(end.date(), "d MMM") + " ") + QLocale().toString(end.time(), QLocale::ShortFormat), look::soft, .93);
                    t->setWordWrap(false), h->addWidget(t);
                }
                h->addWidget(del), card()->addLayout(h), connect(del, &QAbstractButton::clicked, this, [this, key] { press(key); });
            } else if (what == "switch") {
                auto *h = new QHBoxLayout;
                auto *sw = new Switch;
                sw->set(have(key, rest.section(' ', 0, 0)) == "1"), sw->setObjectName(key), sw->setAccessibleName(rest.section(' ', 1));
                h->setSpacing(14), h->addWidget(label(rest.section(' ', 1)), 1), h->addWidget(sw), card()->addLayout(h);
                values[key] = [sw] { return QString(sw->isChecked() ? "1" : "0"); };
                connect(sw, &QAbstractButton::clicked, this, [this, sw, key] { sw->set(!sw->isChecked()), press(key); });
            } else if (what == "pick" || what == "tabs") {
                const QStringList names = rest.section(' ', 1).split('|');
                const int n = qBound(0, have(key, rest.section(' ', 0, 0)).toInt(), int(names.size()) - 1);
                if (names.size() < 2) continue;
                if (what == "tabs") c = nullptr;
                if (names.size() < 4) {
                    auto *p = new Pick(QStringList(names).replaceInStrings("&", "&&"));
                    what == "tabs" ? v->addWidget(p) : card()->addWidget(p);
                    if (what == "tabs") connect(p->g, &QButtonGroup::idClicked, this, [this, key] { press(key); });
                    p->g->button(n)->setChecked(true), values[key] = [p] { return QString::number(p->g->checkedId()); };
                } else {
                    auto *p = new Choice;
                    p->addItems(names), p->setCurrentIndex(n), p->setObjectName(key), card()->addWidget(p), values[key] = [p] { return QString::number(p->currentIndex()); };
                }
            } else if (what == "field") {
                enter = new QLineEdit(have(key, rest.section('|', 1))), beside = new QHBoxLayout;
                enter->setPlaceholderText(rest.section('|', 0, 0)), enter->setAccessibleName(enter->placeholderText()), enter->setMaxLength(300), enter->setObjectName(key);
                beside->setSpacing(8), beside->addWidget(enter, 1), card()->addLayout(beside), values[key] = [enter] { return plain(enter->text()); };
            } else if (named) {
                auto *b = button(QString(rest).replace("&", "&&"), what == "main");
                b->setObjectName(key);
                if (!beside) beside = new QHBoxLayout, beside->setSpacing(8), card()->addLayout(beside);
                beside->addWidget(b, enter ? 0 : 1), connect(b, &QPushButton::clicked, this, [this, key] { press(key); });
                if (enter) connect(enter, &QLineEdit::returnPressed, b, &QPushButton::click);
                enter = nullptr;
            }
        }
        put(w), roll->verticalScrollBar()->setValue(at);
        if (auto *f = focus.isEmpty() ? nullptr : w->findChild<QWidget *>(focus)) f->setFocus();
        else setFocus();
    }
};
