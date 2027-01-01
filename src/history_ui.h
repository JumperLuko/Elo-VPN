// SPDX-License-Identifier: GPL-3.0-or-later
// The conversations that stay on this PC, see history.h: what was said before
// comes back into the chats, a switch in Settings, and how to clear one.
// Included by window.cpp.
#pragma once

// Reads what the service kept, one conversation at a time, and puts it before
// what the chats have.
class Past : public QObject {
public:
    Service *s;
    Chats *c;
    Past(Service *sv, Chats *cs) : QObject(cs), s(sv), c(cs)
    {
        connect(s, &Service::past, this, &Past::line), connect(s, &Service::changed, this, &Past::look), look();
    }
    static ItemP item(const QJsonObject &o) // as it was left: nothing of then is on its way any more
    {
        auto i = std::make_shared<Item>();
        i->net = o["net"].toString(), i->key = (i->net.isEmpty() ? QString() : o["peer"].toString()) + o["key"].toString(), i->mine = o["mine"].toBool();
        i->text = o["text"].toString(), i->file = o["file"].toString(), i->path = o["path"].toString(), i->at = qint64(o["at"].toDouble());
        i->size = qint64(qBound(0., o["size"].toDouble(), 9e15)), i->reach = o["reach"].toInt(), i->state = o["state"].toString();
        const bool group = !i->net.isEmpty(), over = i->state == "done" || i->state == "refused";
        if (group && !i->mine) i->who = o["name"].toString();
        if (i->said()) i->state = i->state == "sending" ? QString("lost") : i->state;
        else if (group && i->mine) i->state = i->state == "sending" || i->state == "lost" ? "lost" : "done";
        else if (group && !over) i->state = "gone";
        else if (i->state == "wait" || i->state == "going") i->state = "cancelled";
        return i;
    }

private:
    QSet<QString> seen;
    QStringList todo;
    QList<ItemP> got;
    bool busy = false;
    void look()
    {
        if (!s->alive) return seen.clear(), todo.clear(), got.clear(), busy = false, void(s->setProperty("past", false));
        if (!s->now.contains("history")) return;
        for (const char *k : {"peers", "nets"}) for (const auto &x : s->now[k].toArray())
            if (const QString id = x.toObject()["id"].toString(); !seen.contains(id)) seen << id, todo << id;
        next();
    }
    void next()
    {
        s->setProperty("past", !busy && todo.isEmpty());
        if (busy || todo.isEmpty()) return;
        const QString id = todo.takeFirst();
        busy = true;
        s->send("history read " + id, [w = QPointer<Past>(this), id](const QString &) {
            if (!w) return;
            w->busy = false, w->join(id, std::exchange(w->got, {})), w->next();
        });
    }
    void line(const QByteArray &l)
    {
        if (l.startsWith("cleared ")) return clear(QString::fromLatin1(l.mid(8)));
        if (const QJsonObject o = QJsonDocument::fromJson(l.mid(5)).object(); busy && o.contains("key")) got << item(o);
    }
    void join(const QString &id, QList<ItemP> old)
    {
        if (old.isEmpty()) return;
        const bool group = !old[0]->net.isEmpty();
        QList<ItemP> &l = group ? c->groups[id] : c->all[id];
        QSet<QString> has;
        for (const ItemP &i : l) has << i->key;
        old.removeIf([&](const ItemP &i) { return has.contains(i->key); });
        if (old.isEmpty()) return;
        std::stable_sort(old.begin(), old.end(), [](const ItemP &a, const ItemP &b) { return a->at < b->at; });
        if (const auto many = old.size() + l.size() - 500; many > 0) old.remove(0, qMin(many, old.size()));
        const bool first = l.isEmpty();
        l = old + l, redraw(id, group);
        if (first) emit s->changed(); // its line in the list has a chat to open now
    }
    void redraw(const QString &id, bool group)
    {
        auto again = [](auto *w, const QList<ItemP> &l) {
            if (!w) return;
            for (Bubble *b : std::as_const(w->shown)) w->lines->removeWidget(b), b->hide(), b->deleteLater();
            w->shown.clear(), w->none->setVisible(l.isEmpty());
            for (const ItemP &i : l) w->put(i);
            w->words->news = w->edge->news = 0, w->words->update(), w->edge->update();
        };
        if (group) again(static_cast<GroupWindow *>(c->rooms.value(id)), c->groups.value(id));
        else again(c->windows.value(id), c->all.value(id));
    }
    void clear(const QString &id) // "-": all of them
    {
        for (const bool group : {false, true}) {
            auto &h = group ? c->groups : c->all;
            for (const QString &k : h.keys()) if (id == "-" || id == k) {
                h[k].removeIf([](const ItemP &i) { return !i->open() && !i->offered() && !i->job && i->sends.empty() && i->state != "sending"; });
                redraw(k, group);
            }
        }
        c->sweep(), emit s->changed(); // the pictures and the voice messages of it too
    }
};

// Chats::sweep() takes away the pasted pictures and voice messages that no chat
// has: not before the old ones were read, and not while some belong to a
// network that is turned off, or to who is blocked.
static bool past_read(const Service *s) { return !s->now.contains("history") || s->property("past").toBool(); }
static bool past_apart(const Service *s)
{
    for (const auto &x : s->now["nets"].toArray()) if (const QJsonObject n = x.toObject(); n["state"] == "paused" || !n["blocked"].toArray().isEmpty()) return true;
    return false;
}
static QString past_stays(const Service *s) // in a chat where nothing was said yet
{
    return s->now["history"].toObject()["on"].toBool() ? T("It stays on this PC, until you clear it.", "Fica neste PC, até você limpar.") : T("It is gone when Elo closes.", "Some quando o Elo fecha.");
}
static void past_ask(Service *s, QWidget *w, const QString &id, const QString &name)
{
    auto *q = new SureDialog(w, T("Clear conversation", "Limpar conversa"), T("Clear the conversation with ", "Limpar a conversa com ") + name + "?",
        T("It goes away from this PC, and there is no way back. Your friends keep their copies. The files that you saved stay where they are.", "Ela some deste PC, e não dá para desfazer. Os seus amigos ficam com a cópia deles. Os arquivos que você salvou continuam onde estão."),
        T("Clear", "Limpar"), [s, id] { s->send("history clear " + id, [](const QString &) {}); });
    q->setAttribute(Qt::WA_DeleteOnClose), q->setModal(true), q->open();
}
static QWidget *past_button(Service *s, const QString &id) // in the Properties of a friend
{
    auto *b = button(T("Clear conversation…", "Limpar conversa…"));
    QObject::connect(b, &QPushButton::clicked, b, [s, b, id] { past_ask(s, b->window(), id, called(friend_of(s, id))); });
    return b;
}
template <class W> static void past_menu(W *w, QMenu &m, QTreeWidgetItem *i) // of a network, which has no Properties
{
    const QJsonObject d = i->data(0, Data).toJsonObject();
    const QString id = d["id"].toString(), name = d["name"].toString();
    const auto l = m.actions();
    for (int k = 0; i->data(0, Kind) == KNet && d["past"].toBool() && k + 1 < l.size(); k++) if (l[k]->text() == T("Group chat…", "Conversa do grupo…")) {
        auto *a = new QAction(T("Clear conversation…", "Limpar conversa…"), &m);
        QObject::connect(a, &QAction::triggered, w, [=] { past_ask(w->s, w, id, name); }), m.insertAction(l[k + 1], a);
        return;
    }
}

// In Settings, General: one line of a card.
class PastRow : public QWidget {
public:
    Switch *on = new Switch;
    QLabel *says = label(" ", look::soft, .93);
    PastRow(Service *s)
    {
        auto *h = new QHBoxLayout(this);
        auto *l = new QVBoxLayout;
        const QString t = T("Save conversations", "Salvar as conversas");
        l->setSpacing(2), l->addWidget(label(t, look::text, 1, true)), l->addWidget(says), on->setAccessibleName(t);
        h->setContentsMargins(0, 0, 0, 0), h->setSpacing(14), h->addLayout(l, 1), h->addWidget(on, 0, Qt::AlignVCenter);
        connect(on, &QAbstractButton::clicked, this, [this, s] { on->isChecked() ? off(s, window()) : void(s->send("history on", [](const QString &) {})); });
        auto fill = [this, s] {
            const QJsonObject o = s->now["history"].toObject();
            on->set(o["on"].toBool()), on->setEnabled(!o.isEmpty());
            const QString t = o["bad"].toBool() ? T("Could not write: the disk may be full.", "Não deu para gravar: o disco pode estar cheio.") : T("Messages stay on this PC, to read later.", "As mensagens ficam neste PC, para ler depois.");
            if (t != says->text()) says->setText(t);
        };
        connect(s, &Service::changed, this, fill), fill();
    }
    // it stops at once, and then comes the question about what is there
    static void off(Service *s, QWidget *w)
    {
        s->send("history off", [](const QString &) {});
        auto *q = new SureDialog(w, T("Save conversations", "Salvar as conversas"), T("Delete what was saved too?", "Apagar também o que já foi salvo?"),
            T("From now on nothing is saved. What was said before can stay, or go away for good.", "A partir de agora nada é salvo. O que já foi dito pode ficar, ou sumir de vez."),
            T("Delete", "Apagar"), [s] { s->send("history erase", [](const QString &) {}); }, T("Keep", "Manter"));
        q->setAttribute(Qt::WA_DeleteOnClose), q->setModal(true), q->open();
    }
};

// Once, for who had Enlace when nothing was saved.
class PastNotice : public QDialog {
public:
    QPushButton *no = button(T("Turn off", "Desativar")), *yes = button("OK", true);
    PastNotice(Service *s, QWidget *p) : QDialog(p)
    {
        setWindowTitle(T("New", "Novidade"));
        auto *v = new QVBoxLayout(this);
        auto *c = new Card;
        auto *h = new QHBoxLayout;
        v->setContentsMargins(18, 18, 18, 18), v->setSpacing(14);
        CodeDialog::head(c, T("Conversations are saved on this PC now", "As conversas agora ficam salvas neste PC"),
            T("Before, they were gone when Elo closed. Now you can read them later. Nobody else gets them, and your friends choose it on their own PCs.\n\nYou can change it in Settings, General, and clear a conversation in the Properties of the friend.",
              "Antes, elas sumiam quando o Elo fechava. Agora dá para ler depois. Ninguém mais as recebe, e os seus amigos escolhem isso no PC deles.\n\nDá para mudar em Configurações, Geral, e limpar uma conversa nas Propriedades do amigo."));
        v->addWidget(c), h->setSpacing(8), h->addWidget(no, 1), h->addWidget(yes, 1), v->addLayout(h);
        connect(yes, &QPushButton::clicked, this, [this, s] { s->send("history seen", [](const QString &) {}), accept(); });
        connect(no, &QPushButton::clicked, this, [this, s, p] { accept(), PastRow::off(s, p); });
        resize(380, 10), fit_to(this), yes->setFocus();
    }
    static void maybe(Service *s, QWidget *w) // each time that this program opens, until there is an answer
    {
        static bool once;
        const QJsonObject o = s->now["history"].toObject();
        if (once || o.isEmpty() || o["told"].toBool() || !w->isVisible() || QApplication::activeModalWidget() || QApplication::activePopupWidget()) return;
        once = true;
        auto *q = new PastNotice(s, w);
        q->setAttribute(Qt::WA_DeleteOnClose), q->setModal(true), q->open();
    }
};
