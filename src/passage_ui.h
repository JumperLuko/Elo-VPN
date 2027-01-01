// SPDX-License-Identifier: GPL-3.0-or-later
// Ports that this PC sends on to a network inside of it, as the one of
// containers, see passage.h: a button beside each list of ports, the question
// when a port that was just allowed is one of them, and the switch for all.
// Included by window.cpp, before access_ui.h.
#pragma once

static bool passes(const QJsonArray &l, const QString &rule) { return l.contains(rule.section('@', 0, 0)); }
// whether the system sends on some of these ports, as far as somebody looked
static bool sent_on(const Service *s, const QString &rules)
{
    auto ends = [](const QString &r) { const QString p = r.section('/', 1).section('@', 0, 0); return qMakePair(p.section('-', 0, 0).toInt(), p.section('-', -1).toInt()); };
    for (const QString &r : rules.split(',')) {
        const QString proto = rules.section('/', 0, 0), one = r.contains('/') ? r : proto + '/' + r;
        for (const auto &x : s->now["passage"].toObject()["sent"].toArray()) {
            const QString t = x.toString(), tp = t.section('/', 0, 0);
            const auto a = ends(one), b = ends(t);
            if ((proto == "both" || tp == "both" || tp == proto) && a.first <= b.second && b.first <= a.second) return true;
        }
    }
    return false;
}
// after the port, in a list
static QString pass_note(const Service *s, const QString &rule, const QJsonArray &l, const QString &gap = "   ")
{
    const bool open = s->now["passage"].toObject()["open"].toBool();
    return passes(l, rule) || (open && sent_on(s, rule)) ? gap + "·" + gap + T("passes on", "passa adiante") : sent_on(s, rule) ? gap + "·" + gap + T("held here", "barrada aqui") : QString();
}
static QString pass_why()
{
    return T("The system may send a port on to a network inside of this PC, as the one of containers or virtual machines. Then to allow it is not enough: it also has to pass.",
             "O sistema pode mandar uma porta para uma rede dentro deste PC, como a de contêineres ou máquinas virtuais. Aí só liberar não basta: ela também precisa passar.");
}
// Lets the port that is selected pass, or not any more. Goes below "Remove".
class PassButton : public QPushButton {
public:
    Service *s;
    QListWidget *list;
    QString who;         // empty: the ports for everybody
    QJsonArray has;      // the ones that pass
    PassButton(Service *sv, QListWidget *l, const QString &id = {}) : s(sv), list(l), who(id)
    {
        setAutoDefault(false), setCursor(Qt::PointingHandCursor), setProperty("small", true), setText(T("Let pass", "Deixar passar")), setToolTip("<qt>" + pass_why().toHtmlEscaped() + "</qt>");
        connect(this, &QPushButton::clicked, this, [this] {
            if (auto *i = list->currentItem()) { const QString r = i->data(Qt::UserRole).toString().section('@', 0, 0); order(s, r, who, !passes(has, r)); }
        });
        connect(list, &QListWidget::itemSelectionChanged, this, &PassButton::look), look();
    }
    static void order(Service *s, const QString &rules, const QString &who, bool on) { s->send(QString("passage ") + (on ? "1 " : "0 ") + rules + (who.isEmpty() ? QString() : " " + who), [](const QString &) {}); }
    void fill(const QJsonArray &l) { has = l, look(); }
    QSize sizeHint() const override { return QPushButton::sizeHint().expandedTo({fontMetrics().horizontalAdvance(T("Let pass", "Deixar passar")) + 24, 0}); } // the list beside it does not change its size
    void look()
    {
        const auto l = list->selectedItems();
        const bool open = s->now["passage"].toObject()["open"].toBool();
        setText(!l.isEmpty() && passes(has, l[0]->data(Qt::UserRole).toString()) ? T("Hold", "Barrar") : T("Let pass", "Deixar passar"));
        setEnabled(!l.isEmpty() && !open && s->now.contains("passage"));
    }
};
// These were allowed just now. When the system sends one of them on, to allow it was not enough.
static void pass_ask(Service *s, QWidget *w, const QString &rules, const QString &who)
{
    s->send("passage look", [s, w = QPointer<QWidget>(w), rules, who](const QString &e) {
        if (!w || !e.isEmpty()) return;
        QObject::connect(s, &Service::changed, w, [s, w, rules, who] {
            const QString bare = rules.section('@', 0, 0);
            if (!w->isVisible() || s->now["passage"].toObject()["open"].toBool() || !sent_on(s, bare)) return;
            auto *q = new SureDialog(w, T("Ports", "Portas"), T("Let this port pass?", "Deixar esta porta passar?"),
                T("The system sends it on to a network inside of this PC, as the one of containers or virtual machines. It is allowed, but it is held here until you let it pass.",
                  "O sistema manda esta porta para uma rede dentro deste PC, como a de contêineres ou máquinas virtuais. Ela está liberada, mas fica barrada aqui até você deixar passar."),
                T("Let pass", "Deixar passar"), [s, bare, who] { PassButton::order(s, bare, who, true); }, T("Not now", "Agora não"));
            q->setAttribute(Qt::WA_DeleteOnClose), q->setModal(true), q->open();
        }, Qt::SingleShotConnection);
    });
}
// In Settings, Network: every port that this PC sends on, for all friends.
class PassRow : public QWidget {
public:
    Switch *held = new Switch;
    PassRow(Service *s)
    {
        auto *h = new QHBoxLayout(this);
        auto *l = new QVBoxLayout;
        const QString t = T("Block passage to other networks", "Bloquear passagem para outras redes");
        l->setSpacing(2), l->addWidget(label(t, look::text, 1, true)), l->addWidget(label(T("The ones inside of this PC, as of containers.", "As de dentro deste PC, como a de contêineres."), look::soft, .93)), held->setAccessibleName(t);
        h->setContentsMargins(0, 0, 0, 0), h->setSpacing(14), h->addLayout(l, 1), h->addWidget(held, 0, Qt::AlignVCenter), held->setToolTip("<qt>" + pass_why().toHtmlEscaped() + "</qt>");
        connect(held, &QAbstractButton::clicked, this, [this, s] {
            if (!held->isChecked()) return void(s->send("passage shut", [](const QString &) {}));
            auto *q = new SureDialog(window(), t_(), T("Let all of them pass?", "Deixar todas passarem?"),
                T("Your friends will reach every port that this PC sends on to a container or a virtual machine, also the ones that are not in the list. To open only one, let it pass in the list. Who has only the ports of their own, and organic networks, stay out.",
                  "Seus amigos vão alcançar toda porta que este PC manda para um contêiner ou máquina virtual, também as que não estão na lista. Para abrir só uma, deixe ela passar na lista. Quem só tem portas próprias e as redes orgânicas ficam de fora."),
                T("Let pass", "Deixar passar"), [s] { s->send("passage open", [](const QString &) {}); });
            q->setAttribute(Qt::WA_DeleteOnClose), q->setModal(true), q->open();
        });
        auto fill = [this, s] { held->set(!s->now["passage"].toObject()["open"].toBool()), held->setEnabled(s->now.contains("passage")); };
        connect(s, &Service::changed, this, fill), fill();
    }
    static QString t_() { return T("Passage to other networks", "Passagem para outras redes"); }
};
