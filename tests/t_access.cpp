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
    const QString MENU = T("Access to this PC…", "Acesso a este PC…");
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
    type(d, 1, "22");
    ok("a port", until([&] { return ports(friend_()) == "tcp/22" && d->list->count() == 1; }) && d->reach->text().contains("TCP 22") && d->list->item(0)->text().contains("22"));
    d->proto->g->button(2)->click(), d->port->setText("7777 - 7780; 9000"), QTest::keyClick(d->port, Qt::Key_Return);
    ok("ports by hand", until([&] { return ports(friend_()) == "tcp/22 udp/7777-7780 udp/9000"; }) && d->port->text().isEmpty());
    d->port->setText("70000"), d->add->click();
    ok("a bad one is explained", until([&] { return d->msg->isVisible() && d->msg->text().contains("65535"); }) && d->height() <= 500);
    shot(d, "friend");
    QTest::keyClick(d->port, Qt::Key_Backspace), ok("and the text goes away", !d->msg->isVisible());
    d->list->setCurrentRow(1), d->del->click();
    ok("one is removed", until([&] { return ports(friend_()) == "tcp/22 udp/9000"; }) && d->del->isEnabled() == false);
    d->list->setCurrentRow(1), d->list->setFocus(), QTest::keyClick(d->list, Qt::Key_Delete);
    ok("and with the keyboard", until([&] { return ports(friend_()) == "tcp/22"; }));
    d->time->setCurrentIndex(1), type(d, 1, "5900");
    ok("a port for an hour", until([&] { return ports(friend_()) == "tcp/22 tcp/5900" && d->list->count() == 2; }) && d->list->item(1)->text().contains("5900") && d->list->item(1)->text().endsWith("1 h 0 min") && d->reach->text().contains("TCP 5900"));
    shot(d, "time");
    d->time->setCurrentIndex(0), type(d, 1, "5900"), ok("and then without an end", until([&] { return d->list->count() == 2 && d->list->item(1)->text().endsWith("5900"); }));
    d->list->setCurrentRow(1), d->del->click(), until([&] { return ports(friend_()) == "tcp/22"; });
    d->all->click();
    ok("without the general list", until([&] { return !d->all->isChecked() && !friend_()["reach"].toObject()["everybody"].toBool(); }) && !d->reach->text().contains("25565") && d->reach->text().contains("TCP 22"));
    order(a.s, "open 1"), ok("also with the protection off", until([&] { return d->reach->text().contains("TCP 22"); }));
    d->all->click(), ok("and everything with it", until([&] { return d->all->isChecked() && !d->reach->text().contains("TCP 22"); })), order(a.s, "open 0");
    ok("both windows are small", d->height() <= 500 && d->width() == 400);
    d->reject(), delete d;
    ok("a line in the menu of the network", click(a, t, MENU).contains(MENU));
    d = top<AccessDialog>(&a);
    ok("the window of the network", d && d->net && d->title->text() == a.s->now["nets"].toArray()[0].toObject()["name"].toString() && ports(net_of(a.s, net)).isEmpty());
    if (!d) return 1;
    type(d, 0, "3389");
    ok("TCP and UDP", until([&] { return ports(net_of(a.s, net)) == "both/3389"; }) && until([&] { return friend_()["reach"].toObject()["ports"].toArray().size() == 2; }));
    shot(d, "network"), d->reject(), delete d;
    {
        Settings st(a.s, a.u, &a);
        st.show(), st.tabs->setCurrentIndex(Settings::Network), QCoreApplication::processEvents();
        ok("the settings say who has their own", st.apart->isVisible() && st.apart_who->text().contains("Bob") && st.height() <= 560);
        shot(&st, "settings");
        QTimer::singleShot(0, [&] {
            auto *m = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            if (m && m->actions().size() == 2) m->actions()[1]->trigger();
            if (m) m->close();
        });
        st.apart_see->click();
        auto *q = top<AccessDialog>(&st);
        ok("and open the window of each", q && q->id == bob);
    }
    printf("%s\n", bad ? "FAILED" : "all right");
    return bad != 0;
}
