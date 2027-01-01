// SPDX-License-Identifier: GPL-3.0-or-later
// The window that says what a friend or a network reaches on this PC, with two
// real services. Arguments: the two sockets. SHOT: a folder for pictures.
#define ELO_TEST
#include "../src/window.cpp"
#include <QtTest>
#include <cstdio>
static int bad;
static void ok(const char *n, bool v) { bad += !v; printf("%s access window: %s\n", v ? "PASS" : "FAIL", n), fflush(stdout); }
static bool until(std::function<bool()> f, int ms = 8000)
{
    QElapsedTimer t;
    for (t.start(); t.elapsed() < ms;) {
        if (f()) return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 30), QThread::msleep(5);
    }
    return f();
}
static void shot(QWidget *w, const char *n) { if (qEnvironmentVariableIsSet("SHOT")) QTest::qWait(250), w->grab().save(qEnvironmentVariable("SHOT") + "/" + n + ".png"); }
template <class D> static D *top(QWidget *w)
{
    D *d = nullptr;
    until([&] { for (auto *q : w->findChildren<QDialog *>()) if (auto *x = dynamic_cast<D *>(q)) d = x; return d != nullptr; }, 3000);
    return d;
}
static QString order(Service *s, const QString &c)
{
    QString r = "?";
    s->send(c, [&r](const QString &e) { r = e; }), until([&] { return r != "?"; });
    return r;
}
// the right click of the friend, or of the network, and what the menu has
static QStringList click(Window &w, QTreeWidgetItem *i, const QString &what)
{
    QStringList l;
    QTimer::singleShot(0, [&] {
        auto *m = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        for (auto *a : m->actions()) if (l << a->text(); a->text() == what) a->trigger();
        m->close();
    });
    w.menu(w.tree->visualItemRect(i).center()), QCoreApplication::processEvents();
    return l;
}
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir home;
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, home.path());
    pt = qEnvironmentVariableIsSet("PT");
    const QString MENU = T("Ports for this friend…", "Portas para este amigo…"), NET = T("Ports for this network…", "Portas para esta rede…");
    auto type = [](auto *c, int proto, const char *port) { c->proto->g->button(proto)->click(), c->port->setText(port), c->add->click(); }; // 0 both, 1 TCP, 2 UDP
    look::dress(app);
    qputenv("ELO_SOCK", argv[1]);
    Window a;
    qputenv("ELO_SOCK", argv[2]);
    Window b;
    a.show(), b.show();
    ok("two friends", until([&] { return a.s->now["peers"].toArray().size() == 1 && b.s->now["peers"].toArray().size() == 1 && a.s->now["peers"].toArray()[0].toObject()["up"].toBool(); }, 25000));
    const QString bob = a.s->now["peers"].toArray()[0].toObject()["id"].toString(), net = a.s->now["nets"].toArray()[0].toObject()["id"].toString();
    auto friend_ = [&] { return friend_of(a.s, bob); };
    auto ports = [&](const QJsonObject &o) { QStringList l; for (const auto &x : o["access"].toObject()["ports"].toArray()) l << x.toString().section('@', 0, 0); return l.join(' '); };
    auto *t = a.tree->topLevelItem(0);
    { // they are put in the menu of Elo by their neighbours: if a text of these changes there, they go to the end
        const QStringList one = click(a, t->child(0), "-"), all = click(a, t, "-");
        const auto at = one.indexOf(MENU), of = all.indexOf(NET);
        ok("the menus have access and block where they belong", at > 0 && one.mid(at, 3) == QStringList{MENU, T("Properties…", "Propriedades…"), T("Block…", "Bloquear…")}
           && of > 0 && all[of - 1] == T("Turn off notices", "Desligar avisos") && of + 1 < all.size());
    }
    {
        Settings st(a.s, a.u, &a);
        st.show(), st.tabs->setCurrentIndex(Settings::Network), QCoreApplication::processEvents();
        ok("the settings are as before while nobody has anything", st.apart->isHidden());
        order(a.s, "allow 25565");
    }
    ok("a line in the menu of the friend", click(a, t->child(0), MENU).contains(MENU));
    auto *d = top<AccessDialog>(&a);
    ok("the window of the friend", d && !d->net && d->title->text() == "Bob" && d->all->isChecked() && d->list->count() == 0 && until([&] { return d->general->text().contains("25565") && d->reach->text().contains("25565"); }));
    if (!d) return 1;
    type(d->give, 1, "22");
    ok("a port", until([&] { return ports(friend_()) == "tcp/22" && d->list->count() == 1; }) && d->reach->text().contains("TCP 22") && d->list->item(0)->text().contains("22"));
    d->give->proto->g->button(2)->click(), d->give->port->setText("7777 - 7780; 9000"), QTest::keyClick(d->give->port, Qt::Key_Return);
    ok("ports by hand", until([&] { return ports(friend_()) == "tcp/22 udp/7777-7780 udp/9000"; }) && d->give->port->text().isEmpty());
    d->give->port->setText("70000"), d->give->add->click();
    ok("a bad one is explained", until([&] { return d->give->msg->isVisible() && d->give->msg->text().contains("65535"); }) && d->height() <= 520);
    shot(d, "friend");
    QTest::keyClick(d->give->port, Qt::Key_Backspace), ok("and the text goes away", !d->give->msg->isVisible());
    d->list->setCurrentRow(1), d->del->click();
    ok("one is removed", until([&] { return ports(friend_()) == "tcp/22 udp/9000"; }) && d->del->isEnabled() == false);
    d->list->setCurrentRow(1), d->list->setFocus(), QTest::keyClick(d->list, Qt::Key_Delete);
    ok("and with the keyboard", until([&] { return ports(friend_()) == "tcp/22"; }));
    d->give->time->setCurrentIndex(1), type(d->give, 1, "5900");
    ok("a port for an hour", until([&] { return ports(friend_()) == "tcp/22 tcp/5900" && d->list->count() == 2; }) && d->list->item(1)->text().contains("5900") && d->list->item(1)->text().endsWith("1 h") && d->reach->text().contains("TCP 5900"));
    shot(d, "time");
    d->give->time->setCurrentIndex(0), type(d->give, 1, "5900"), ok("and then without an end", until([&] { return d->list->count() == 2 && d->list->item(1)->text().endsWith("5900"); }));
    d->list->setCurrentRow(1), d->del->click(), until([&] { return ports(friend_()) == "tcp/22"; });
    d->all->click();
    ok("without the general list", until([&] { return !d->all->isChecked() && !friend_()["reach"].toObject()["everybody"].toBool(); }) && !d->reach->text().contains("25565") && d->reach->text().contains("TCP 22"));
    order(a.s, "open 1"), ok("also with the protection off", until([&] { return d->reach->text().contains("TCP 22"); }));
    d->all->click(), ok("and everything with it", until([&] { return d->all->isChecked() && !d->reach->text().contains("TCP 22"); })), order(a.s, "open 0");
    ok("both windows are small", d->height() <= 500 && d->width() == 400);
    d->reject(), delete d;
    ok("a line in the menu of the network", click(a, t, NET).contains(NET));
    d = top<AccessDialog>(&a);
    ok("the window of the network", d && d->net && d->title->text() == a.s->now["nets"].toArray()[0].toObject()["name"].toString() && ports(net_of(a.s, net)).isEmpty());
    if (!d) return 1;
    type(d->give, 0, "3389");
    ok("TCP and UDP", until([&] { return ports(net_of(a.s, net)) == "both/3389"; }) && until([&] { return friend_()["reach"].toObject()["ports"].toArray().size() == 2; }));
    ok("a network has no other side", !d->side), shot(d, "network"), d->reject(), delete d;
    // the other PC: what it hears, and what it asks for
    const QString ana = b.s->now["peers"].toArray()[0].toObject()["id"].toString();
    auto *u = b.tree->topLevelItem(0);
    click(b, u->child(0), MENU);
    auto *e = top<AccessDialog>(&b);
    if (!e || !e->side) return 1;
    e->side->g->button(1)->click();
    ok("the friend sees what is open there", !e->here->isVisible() && e->there->isVisible() && until([&] { return e->his->text().contains("3389") && e->his->text().contains("TCP 22") && e->his->text().contains("25565") && e->reach->text() == friend_of(b.s, ana)["ip"].toString(); }) && e->height() <= 500);
    e->ask->time->setCurrentIndex(1), type(e->ask, 1, "5900");
    ok("and asks for more", until([&] { return e->stop->isVisible() && e->state->text().contains("5900"); }) && e->height() <= 500);
    shot(e, "other");
    auto row = [&] { auto *i = a.tree->topLevelItem(0)->child(0); return i && i->data(0, Kind) == KAsk ? i : nullptr; };
    ok("it shows up in the list", until([&] { return row(); }) && row()->data(0, Data).toJsonObject()["text"] == T("Bob wants TCP 5900 for 1 h", "Bob quer TCP 5900 por 1 h") && a.tree->topLevelItem(0)->childCount() == 2);
    shot(&a, "asks");
    auto press = [&](int which) { a.tree->itemWidget(row(), 0)->findChildren<QAbstractButton *>()[which]->click(); };
    press(0);
    ok("allowed with one click", until([&] { return ports(friend_()).contains("tcp/5900") && !row(); }) && until([&] { return e->his->text().contains("5900") && !e->stop->isVisible(); }));
    e->ask->port->setText("8080"), e->ask->add->click();
    ok("another one", until([&] { return row(); }) && row()->data(0, Data).toJsonObject()["text"].toString().contains("8080"));
    e->stop->click(), ok("given up", until([&] { return !row() && !e->stop->isVisible(); }));
    e->ask->port->setText("1000-2000, 3000-4000"), e->ask->add->click(), until([&] { return row(); }), press(0);
    auto *all = top<SureDialog>(&a);
    ok("what does not fit in the line is shown before the yes", all && [&] { for (auto *l : all->findChildren<QLabel *>()) if (l->text().contains("1000-2000") && l->text().contains("3000-4000")) return true; return false; }() && row());
    shot(&a, "long");
    if (all) shot(all, "sure"), all->reject(), delete all;
    press(1);
    ok("and refused", until([&] { return !row() && !e->ask->add->isEnabled() && e->state->text().contains(T("said no", "recusou")); }) && !e->stop->isVisible());
    e->side->g->button(0)->click(), ok("back to this PC", e->here->isVisible() && !e->there->isVisible()), e->reject(), delete e;
    // blocked, and back
    ok("the menu can block", click(a, a.tree->topLevelItem(0)->child(0), T("Block…", "Bloquear…")).contains(T("Block…", "Bloquear…")));
    auto *q = top<SureDialog>(&a);
    if (!q) return 1;
    shot(q, "block"), q->findChildren<QPushButton *>().last()->click();
    ok("blocked: he stays in the list, to undo it", until([&] { auto *i = a.tree->topLevelItem(0)->child(0); return i && i->data(0, Data).toJsonObject()["hint"] == "barred"; }) && a.s->now["peers"].toArray().isEmpty() && a.tree->topLevelItem(0)->childCount() == 1);
    ok("and she is offline for him", until([&] { return !friend_of(b.s, ana)["up"].toBool(); }));
    shot(&a, "blocked"), emit a.tree->itemDoubleClicked(a.tree->topLevelItem(0)->child(0), 0), ok("no chat with him", a.chats->windows.isEmpty());
    ok("the menu has one line", click(a, a.tree->topLevelItem(0)->child(0), T("Unblock", "Desbloquear")).size() == 1);
    ok("unblocked, and together again without ports", until([&] { return friend_()["up"].toBool(); }, 25000) && ports(friend_()).isEmpty());
    order(a.s, "access allow tcp/22 " + bob), until([&] { return !ports(friend_()).isEmpty(); });
    {
        Settings st(a.s, a.u, &a);
        st.show(), st.tabs->setCurrentIndex(Settings::Network), QCoreApplication::processEvents();
        ok("the settings say who has their own", st.apart->isVisible() && st.apart->apart_who->text().contains("Bob") && st.height() <= 560);
        shot(&st, "settings");
        QTimer::singleShot(0, [&] {
            auto *m = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            if (m && m->actions().size() == 2) m->actions()[1]->trigger();
            if (m) m->close();
        });
        st.apart->apart_see->click();
        auto *q = top<AccessDialog>(&st);
        ok("and open the window of each", q && q->id == bob);
        if (q) q->reject(), delete q;
    }
    { // ports that the system sends on, see passage_ui.h. This service has none of them: the window is told of one
        auto told = [&](Service *s, const char *port) { QJsonObject p = s->now["passage"].toObject(); p["sent"] = QJsonArray{port}, s->now["passage"] = p; };
        ok("passage: which ports are sent on", (told(a.s, "tcp/8000-8010"), sent_on(a.s, "both/8005") && sent_on(a.s, "tcp/1,8010") && sent_on(a.s, "tcp/7000-9000") && !sent_on(a.s, "udp/8005") && !sent_on(a.s, "tcp/80")));
        Settings st(a.s, a.u, &a);
        st.show(), st.tabs->setCurrentIndex(Settings::Network), QCoreApplication::processEvents();
        st.port->setText("8080"), st.proto->g->button(1)->click();
        auto c = QObject::connect(a.s, &Service::changed, &st, [&] { if (!a.s->now["passage"].toObject()["sent"].toArray().contains("tcp/8080")) told(a.s, "tcp/8080"); });
        st.add->click();
        SureDialog *q = nullptr;
        until([&] { for (auto *d : st.findChildren<SureDialog *>()) q = d; if (!q) emit a.s->changed(); return q != nullptr; });
        ok("passage: a port that was allowed and is sent on is asked about", q != nullptr);
        if (!q) return 1;
        QCoreApplication::processEvents(), shot(&st, "passage_held"), shot(q, "passage_ask"), q->findChildren<QPushButton *>().last()->click();
        ok("passage: it passes", until([&] { return a.s->now["passage"].toObject()["ports"].toArray() == QJsonArray{"tcp/8080"}; }));
        st.list->setCurrentRow(st.list->count() - 1), ok("passage: and the list says so", until([&] { return st.list->currentItem()->text().endsWith(T("passes on", "passa adiante")) && st.pass->text() == T("Hold", "Barrar"); })), shot(&st, "passage"), printf("sizes %d %d\n", st.height(), st.pages[Settings::Network]->minimumHeight());
        st.pass->click(), ok("passage: held again", until([&] { return a.s->now["passage"].toObject()["ports"].toArray().isEmpty() && st.pass->text() == T("Let pass", "Deixar passar"); }));
        auto *r = [&] { for (auto *x : st.findChildren<QWidget *>()) if (auto *is = dynamic_cast<PassRow *>(x)) return is; return static_cast<PassRow *>(nullptr); }();
        ok("passage: shut for the rest", r && r->held->isChecked()), r->held->click(), q = nullptr, until([&] { for (auto *d : st.findChildren<SureDialog *>()) if (d->isVisible()) q = d; return q != nullptr; });
        ok("passage: to open all of it is asked about", q && !a.s->now["passage"].toObject()["open"].toBool());
        if (q) shot(q, "passage_all"), q->findChildren<QPushButton *>().last()->click();
        ok("passage: open", until([&] { return a.s->now["passage"].toObject()["open"].toBool() && !r->held->isChecked() && !st.pass->isEnabled(); })), r->held->click(), ok("passage: and shut, with no question", until([&] { return !a.s->now["passage"].toObject()["open"].toBool(); }));
        QObject::disconnect(c), order(a.s, "deny tcp/8080");
        AccessDialog d(a.s, &a, bob);
        d.show(), order(a.s, "access allow tcp/8081 " + bob), until([&] { return d.list->count() == 2; }), d.list->setCurrentRow(1), d.pass->click();
        ok("passage: for one friend", until([&] { return friend_()["access"].toObject()["passes"].toArray() == QJsonArray{"tcp/8081"} && d.list->item(1)->text().endsWith(T("passes on", "passa adiante")); }) && d.height() <= 500), shot(&d, "passage_friend"), order(a.s, "access deny tcp/8081 " + bob);
    }
    { // the conversation of before, see history_ui.h: the service wrote it in an earlier run
        auto texts = [](const QList<ItemP> &l) { QStringList t; for (const ItemP &i : l) t << (i->file.isEmpty() ? i->text : i->file) + ":" + i->state; return t.join("|"); };
        ok("history: the old messages are there", until([&] { return texts(a.chats->all.value(bob)) == "ontem:sent|perdida:lost|foto.png:cancelled|hoje:sent"; }));
        ok("history: and the ones of the group", until([&] { return texts(a.chats->groups.value(net)) == "grupo:sent|lista.txt:gone"; }) && a.chats->groups.value(net)[0]->who == "Bob");
        QFile voice(Chats::own_folder() + "/old.opus"), lone(Chats::own_folder() + "/lone.opus");
        for (QFile *f : {&voice, &lone}) ok("history: a file", f->open(QIODevice::WriteOnly) && f->setFileTime(QDateTime::currentDateTime().addDays(-1), QFileDevice::FileModificationTime)), f->close();
        a.chats->all[bob][2]->path = voice.fileName(), order(a.s, "pause " + net + " 1"), until([&] { return past_apart(a.s); }), a.chats->sweep();
        ok("history: a network that is off keeps its voice messages", voice.exists() && lone.exists());
        order(a.s, "pause " + net + " 0"), ok("history: and the sweep spares what a chat has", until([&] { return !past_apart(a.s) && past_read(a.s); }, 20000) && (a.chats->sweep(), voice.exists()) && !lone.exists());
        a.chats->show(bob);
        auto *w = a.chats->windows.value(bob);
        until([&] { return friend_()["chat"].toBool(); }), order(a.s, "say " + bob + " agora");
        ok("history: a chat with both, in order", w && until([&] { return texts(a.chats->all.value(bob)).endsWith("hoje:sent|agora:sent"); }) && w->shown.size() == 5 && w->none->isHidden());
        auto *old = dynamic_cast<TextBubble *>(w->shown.value(a.chats->all.value(bob)[0]->key)), *now = dynamic_cast<TextBubble *>(w->shown.value(a.chats->all.value(bob)[4]->key));
        ok("history: with the day, when it is not today", old && now && old->foot->text().contains("/") && !now->foot->text().contains("/")), shot(w, "history");
        ok("history: the chat is there with a friend that is away", Lines::talks({{"up", false}, {"past", true}}) && a.tree->topLevelItem(0)->child(0)->data(0, Data).toJsonObject()["past"].toBool());
        ok("history: clear, in the menu of the network", click(a, a.tree->topLevelItem(0), T("Clear conversation…", "Limpar conversa…")).contains(T("Clear conversation…", "Limpar conversa…")));
        auto *q = top<SureDialog>(&a);
        if (!q) return 1;
        shot(q, "history_clear"), q->findChildren<QPushButton *>().last()->click();
        ok("history: cleared, only that one", until([&] { return a.chats->groups.value(net).isEmpty(); }) && a.chats->all.value(bob).size() == 5);
        auto *p = new FriendDialog(a.s, &a, bob);
        p->show(), p->tabs->setCurrentIndex(p->tabs->count() - 1), shot(p, "history_properties");
        for (auto *b : p->findChildren<QPushButton *>()) if (b->text() == T("Clear conversation…", "Limpar conversa…")) b->click();
        q = top<SureDialog>(p);
        ok("history: and in the Properties of the friend", q != nullptr);
        if (q) q->findChildren<QPushButton *>().last()->click();
        ok("history: the open chat is empty too", until([&] { return a.chats->all.value(bob).isEmpty() && w->shown.isEmpty() && !w->none->isHidden(); }) && w->none->text().contains(T("stays", "Fica"))), shot(w, "history_empty");
        p->reject(), delete p, w->close();
        Settings st(a.s, a.u, &a);
        st.show();
        auto *r = [&] { for (auto *x : st.findChildren<QWidget *>()) if (auto *is = dynamic_cast<PastRow *>(x)) return is; return static_cast<PastRow *>(nullptr); }();
        ok("history: a switch in the settings", r && r->on->isChecked() && st.height() <= 560), shot(&st, "history_settings");
        r->on->click(), q = top<SureDialog>(&st), ok("history: off at once, and it asks about the rest", q && until([&] { return !a.s->now["history"].toObject()["on"].toBool() && !r->on->isChecked(); }));
        if (q) shot(q, "history_off"), q->findChildren<QPushButton *>().last()->click(), q->hide(), delete q;
        r->on->click(), ok("history: and on again", until([&] { return a.s->now["history"].toObject()["on"].toBool(); }));
        PastNotice n(a.s, &a);
        n.show(), shot(&n, "history_notice"), n.no->click(), q = top<SureDialog>(&a);
        ok("history: the notice turns it off too", q && until([&] { return !a.s->now["history"].toObject()["on"].toBool(); }));
        if (q) q->reject(), delete q;
        order(a.s, "history on");
    }
    { // ports that go on to another PC, see forward_ui.h
        const int f = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in at{};
        at.sin_family = AF_INET, at.sin_port = htons(8123), at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        ok("forward: a program that only this PC reaches", !bind(f, reinterpret_cast<sockaddr *>(&at), sizeof at) && !listen(f, 1));
        Settings st(a.s, a.u, &a);
        ForwardCard *k = nullptr;
        for (auto *w : st.findChildren<QWidget *>()) if (auto *is = dynamic_cast<ForwardCard *>(w)) k = is;
        st.show(), st.tabs->setCurrentIndex(Settings::Network), QCoreApplication::processEvents();
        ok("forward: in the settings", k && k->says->text() == T("None.", "Nenhuma.") && st.height() <= 600);
        k->open->click();
        auto *q = top<ForwardDialog>(&st);
        if (!q) return 1;
        auto pick = [](Choice *c, const QString &t) { for (int i = 0; i < c->count(); i++) if (c->itemText(i).contains(t)) return c->setCurrentIndex(i), true; return false; };
        auto all = [&] { return a.s->now["forwards"].toArray(); };
        ok("forward: empty, and small", q->list->parentWidget()->isHidden() && q->height() <= 560), shot(q, "forward_new");
        ok("forward: the ports of this PC are there to choose", pick(q->to, "TCP 8123 (t_access)") && q->here->text() == "8124" && q->address->isHidden() && q->there->isHidden() && q->proto->g->checkedId() == 1);
        pick(q->who, "Bob"), q->time->setCurrentIndex(1), q->add->click();
        auto *sure = top<SureDialog>(q);
        ok("forward: a port that only this PC reaches is asked about", sure && all().isEmpty());
        if (!sure) return 1;
        shot(sure, "forward_sure"), sure->findChildren<QPushButton *>().last()->click();
        ok("forward: it is on", until([&] { return all().size() == 1 && all()[0].toObject()["state"] == "run" && q->list->count() == 1 && q->list->item(0)->text().contains(T("this PC:8123", "este PC:8123")); }) && all()[0].toObject()["who"] == bob && all()[0].toObject()["until"].toInteger() > 0 && q->more->text().contains(":8124"));
        QCoreApplication::processEvents(), ok("forward: there and back from off", (q->flip->click(), until([&] { return all()[0].toObject()["state"] == "off"; })) && (q->flip->click(), until([&] { return all()[0].toObject()["state"] == "run" && all()[0].toObject()["until"].toInteger() > 0; })));
        pick(q->to, T("Address of a PC", "Endereço de um PC")), q->here->setText("80"), q->address->setText("192.168.0.20:8080"), pick(q->who, T("All friends", "Todos os amigos")), q->add->click();
        ok("forward: a number of the system is refused, and it says why", until([&] { return q->msg->isVisible() && q->msg->text().contains("1024"); }) && all().size() == 1);
        q->here->setText("7777 - 7780"), q->address->setText("192.168.0.20"), q->there->setText("27015"), q->time->setCurrentIndex(0), q->add->click();
        ok("forward: four in a row", until([&] { return all().size() == 2 && q->list->count() == 2 && q->list->currentRow() == 1; }) && all()[1].toObject()["ports"].toString().endsWith("/7777-7780") && all()[1].toObject()["port"] == 27015 && q->msg->isHidden() && q->height() <= 620);
        printf("sizes %d %d\n", q->height(), st.height()), shot(q, "forward"), ok("forward: the line in the settings", until([&] { return k->says->text().startsWith("2 "); })), shot(&st, "forward_settings");
        q->del->click(), ok("forward: removed", until([&] { return all().size() == 1 && q->list->count() == 1; })), q->del->click(), until([&] { return all().isEmpty(); }), ok("forward: and nothing is left", until([&] { return q->list->parentWidget()->isHidden(); }));
        q->reject(), delete q, ::close(f);
    }
    { // the domain of this PC, see domain_ui.h
        Settings st(a.s, a.u, &a);
        DomainCard *k = nullptr;
        for (auto *w : st.findChildren<QWidget *>()) if (auto *is = dynamic_cast<DomainCard *>(w)) k = is;
        st.show(), st.tabs->setCurrentIndex(Settings::Direct), QCoreApplication::processEvents();
        ok("a domain: there is none, and nothing to press", k && !k->act->isEnabled() && k->says->isHidden() && st.height() <= 560), shot(&st, "domain_none");
        k->name->setText("ana"), k->act->click();
        ok("half a name is refused, and it says why", until([&] { return k->says->text().contains("ana.duckdns.org"); }));
        k->name->setText(" https://Nobody.Example.invalid/update?x "), k->act->click();
        ok("the address of a page is good enough", until([&] { return a.s->now["domain"].toObject()["name"] == "nobody.example.invalid" && k->name->text() == "nobody.example.invalid"; }) && k->act->text() == T("Remove", "Tirar"));
        ok("and it says that nobody answers there", until([&] { return a.s->now["domain"].toObject()["is"] == "none" && k->says->isVisible() && !k->says->text().isEmpty(); }, 30000)), shot(&st, "domain");
        ok("the friend has it", until([&] { return friend_of(b.s, ana)["domain"] == "nobody.example.invalid"; }));
        k->act->click(), ok("and not any more", until([&] { return !friend_of(b.s, ana).contains("domain") && k->name->text().isEmpty() && k->says->isHidden(); }));
    }
    // Bob becomes an administrator too, and Ana leaves the network to him: see admins_ui.h
    t = a.tree->topLevelItem(0);
    const QString MAKE = T("Make administrator…", "Tornar administrador…"), OUT = T("Remove from the network…", "Tirar da rede…"), END = T("Delete network…", "Apagar rede…"), LEAVE = T("Leave network…", "Sair da rede…");
    until([&] { return friend_()["council"].toBool(); });
    // first a manager, and back: see ManagerDialog
    const QString POST = T("Make manager…", "Tornar gerente…"), INVITE = T("Invite friends…", "Convidar amigos…");
    auto plus = [](Window &w) { return w.tree->itemWidget(w.tree->topLevelItem(0), 0) != nullptr; };
    until([&] { return friend_()["manager"].toBool(); });
    ok("a friend can be made a manager", click(a, t->child(0), POST).contains(POST) && !plus(b) && !click(b, b.tree->topLevelItem(0), "-").contains(INVITE));
    auto *g = top<ManagerDialog>(&a);
    if (!g) return 1;
    ok("that invites, and removes nobody", g->in->isChecked() && !g->out->isChecked()), shot(g, "manager"), g->findChildren<QPushButton *>().last()->click();
    ok("he is one, and can invite", until([&] { return net_of(b.s, net)["post"].toInt() == 1 && a.tree->topLevelItem(0)->child(0)->data(0, Data).toJsonObject()["manages"].toBool(); }, 10000) && plus(b) && click(b, b.tree->topLevelItem(0), "-").contains(INVITE));
    shot(&b, "manages");
    click(a, a.tree->topLevelItem(0)->child(0), T("Manager…", "Gerente…")), g = nullptr;
    for (auto *x : a.findChildren<ManagerDialog *>()) if (x->isVisible()) g = x;
    if (!g) return 1;
    g->out->click(), g->findChildren<QPushButton *>().last()->click();
    ok("now he removes too, but not her", until([&] { return net_of(b.s, net)["post"].toInt() == 3; }, 10000) && !click(b, b.tree->topLevelItem(0)->child(0), "-").contains(OUT));
    click(a, a.tree->topLevelItem(0)->child(0), T("Manager…", "Gerente…")), g = nullptr;
    for (auto *x : a.findChildren<ManagerDialog *>()) if (x->isVisible()) g = x;
    if (!g) return 1;
    g->findChildren<QPushButton *>().first()->click();
    ok("and is none any more", until([&] { return net_of(b.s, net)["post"].toInt() == 0; }, 10000) && !plus(b)), t = a.tree->topLevelItem(0);
    const QStringList one = click(a, t->child(0), MAKE), all_ = click(a, t, "-");
    ok("a friend can be made an administrator", one.contains(OUT) && one.indexOf(MAKE) == one.indexOf(OUT) - 2 && all_.contains(T("Hand over and leave", "Passar a rede e sair")) && all_.contains(END) && !all_.contains(LEAVE));
    ok("not by who is a member", !click(b, b.tree->topLevelItem(0)->child(0), "-").contains(MAKE));
    q = top<SureDialog>(&a);
    if (!q) return 1;
    shot(q, "admin"), q->findChildren<QPushButton *>().last()->click();
    auto crown = [](Window &w) { auto *i = w.tree->topLevelItem(0)->child(0); return i && i->data(0, Data).toJsonObject()["owner"].toBool(); };
    ok("now both are, and have the crown", until([&] { return net_of(b.s, net)["mine"].toBool() && net_of(a.s, net)["heirs"].toInt() == 1 && crown(a) && crown(b); }, 10000));
    ok("and the button to invite is there at once", b.tree->itemWidget(b.tree->topLevelItem(0), 0));
    shot(&a, "admins");
    const QStringList now_ = click(a, a.tree->topLevelItem(0)->child(0), "-"), his = click(b, b.tree->topLevelItem(0)->child(0), "-");
    ok("none can take out the other", !now_.contains(OUT) && !now_.contains(MAKE) && !his.contains(OUT) && his.contains(T("Administrator: only leaves alone", "Administrador: só sai por conta própria")));
    ok("and she can leave without ending it", click(a, a.tree->topLevelItem(0), LEAVE).contains(LEAVE) && !click(a, a.tree->topLevelItem(0), "-").contains(END));
    q = top<SureDialog>(&a);
    if (!q) return 1;
    shot(q, "leave"), q->findChildren<QPushButton *>().last()->click();
    ok("it is his now", until([&] { return a.s->now["nets"].toArray().isEmpty() && net_of(b.s, net)["members"].toArray().isEmpty(); }, 10000) && net_of(b.s, net)["mine"].toBool() && net_of(b.s, net)["state"] == "member");
    printf("%s\n", bad ? "FAILED" : "all right");
    return bad != 0;
}
