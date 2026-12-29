// SPDX-License-Identifier: GPL-3.0-or-later
//
// The plugin Access and its pages, in the windows of two friends: t_access
// SOCKET ana|bob FOLDER FILE. Part access of tests/lab2.py runs it, one in each
// PC. The network has a third friend, Cid, without the plugin: nothing may open
// for him. SHOT: a folder for pictures.
#define ELO_TEST
#include "../src/window.cpp"
#include <QtTest>
#include <cstdio>
static int bad;
// the right click of a friend or a network, and what the menu has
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
    const QString me = argv[2], dir = argv[3], id = "local.access";
    if (!PluginRun::can()) return printf("PASS access, %s: this system has no plugins\n", argv[2]), 0;
    qputenv("ELO_SOCK", argv[1]), QApplication::setQuitOnLastWindowClosed(false);
    pt = !qEnvironmentVariableIsSet("EN"), look::dress(app);
    auto ok = [&](const char *t, bool v, std::function<QString()> m = {}) { const QString more = m ? m() : QString(); printf("%s access, %s: %s  %s\n", v ? "PASS" : "FAIL", qPrintable(me), t, v ? "" : qPrintable(more)), fflush(stdout), bad += !v; };
    auto until = [](std::function<bool()> f, int ms = 8000) { QElapsedTimer t; for (t.start(); !f() && t.elapsed() < ms;) QTest::qWait(10); return f(); };
    auto mark = [&](const QString &n) { QFile f(dir + "/../" + n + "-" + me); f.open(QIODevice::WriteOnly); };
    auto seen = [&](const QString &n, int ms = 60000) { return until([&] { return QFileInfo::exists(dir + "/../" + n); }, ms); };
    auto shot = [&](QWidget *w, const char *n) { if (qEnvironmentVariableIsSet("SHOT")) QTest::qWait(250), w->grab().save(qEnvironmentVariable("SHOT") + "/" + n + ".png"); };
    Window w;
    w.show();
    auto &p = Plugins::all();
    const QString MENU = T("Access…", "Acesso…"), start = QFileInfo(Plugins::file().fileName()).path() + "/plugins.start";
    auto dialog = [&]() -> PluginPage * { PluginPage *d = nullptr; until([&] { for (auto *q : w.findChildren<QDialog *>()) if (auto *x = dynamic_cast<PluginPage *>(q)) d = x; return d && d->values.size(); }, 4000); return d; };
    auto text = [](QWidget *d) { QStringList l; for (auto *x : d->findChildren<QLabel *>()) l << x->text(); return l.join("\n"); };
    auto button = [](QWidget *d, const QString &key) { for (auto *b : d->findChildren<QAbstractButton *>()) if (b->objectName().startsWith(key)) return b; return static_cast<QAbstractButton *>(nullptr); };
    auto pick = [](QWidget *d, int n) { QList<Pick *> l; for (auto *q : d->findChildren<QFrame *>()) if (auto *x = dynamic_cast<Pick *>(q)) l << x; return l.value(n); }; // it has no name for Qt
    auto field = [](QWidget *d, const char *key) { return d->findChild<QLineEdit *>(key); };
    auto rows = [](QWidget *d) { int n = 0; for (auto *b : d->findChildren<QAbstractButton *>()) n += b->objectName().startsWith("del-"); return n; };
    auto press = [&](QWidget *d, const QString &key) { if (auto *b = button(d, key)) b->click(); };
    auto named = [&](const QString &n) { for (const auto &x : w.s->now["peers"].toArray()) if (x.toObject()["name"] == n) return x.toObject(); return QJsonObject(); };
    auto peer = [&] { return named(me == "ana" ? "Bob" : "Ana"); };
    until([&] { return peer()["up"].toBool() && named("Cid")["up"].toBool(); }, 25000);
    const QString other = peer()["id"].toString(), cid = named("Cid")["id"].toString(), net = w.s->now["nets"].toArray().at(0).toObject()["id"].toString();
    auto friend_ = [&] { auto *t = w.tree->topLevelItem(0); for (int i = 0; i < t->childCount(); i++) if (t->child(i)->data(0, Data).toJsonObject()["id"] == other) return t->child(i); return t->child(0); };

    p.accept(), p.setDeveloper(true);
    ok("the plugin is added", p.add(p.open(argv[4])), [&] { return p.open(argv[4]).wrong; });
    ok("off, there is no line in the menus and nothing to start with the PC", !click(w, friend_(), "").contains(MENU) && !QFileInfo::exists(start) && !p.waits());
    p.turn(w.u, id, true), QTest::qWait(300), ok("on, but plugins may not talk to friends: the same", !click(w, friend_(), "").contains(MENU) && !p.waits());
    p.setChannel(true), ok("on", until([&] { return p.with(id).size() == 1; }, 25000) && QFileInfo::exists(start) && p.lent.isEmpty());
    mark("on"), seen(me == "ana" ? "on-bob" : "on-ana");
    if (me == "ana") {
        ok("a line in the menu of the friend", click(w, friend_(), MENU).contains(MENU));
        auto *d = dialog();
        if (!d) return ok("the page of the friend", false), 1;
        ok("the page of the friend", text(d).contains("Bob") && text(d).contains(peer()["ip"].toString()) && d->windowTitle() == T("Access", "Acesso") && !rows(d) && d->values.keys() == QStringList{"ports", "proto", "side", "time"}, [&] { return d->values.keys().join(' '); });
        shot(d, "page");
        field(d, "ports")->setText("8000, 7000 - 7010"), press(d, "add");
        ok("ports for him", until([&] { return rows(d) == 2; }) && until([&] { return p.lent == "both/8000 " + other + " both/7000-7010 " + other; }) && field(d, "ports")->text().isEmpty(), [&] { return p.lent; });
        ok("the settings say it too", p.opened(id) == QStringList{"TCP + UDP 8000 (Bob)", "TCP + UDP 7000-7010 (Bob)"}, [&] { return p.opened(id).join(", "); });
        field(d, "ports")->setText("70000"), press(d, "add");
        ok("a bad one is explained, and stays there", until([&] { return text(d).contains("65535"); }) && field(d, "ports")->text() == "70000" && rows(d) == 2);
        d->findChild<QComboBox *>("time")->setCurrentIndex(1), pick(d, 1)->g->button(1)->click(), field(d, "ports")->setText("22"), QTest::keyClick(field(d, "ports"), Qt::Key_Return);
        ok("another for an hour, with Enter", until([&] { return rows(d) == 3 && p.lent.endsWith("tcp/22 " + other); }) && text(d).contains(T("until ", "até ")) && d->height() <= 520, [&] { return p.lent + " " + QString::number(d->height()); });
        shot(d, "ports");
        field(d, "ports")->setText("12"), field(d, "ports")->setFocus(), press(d, "del-0-3-7000");
        ok("one is taken back", until([&] { return rows(d) == 2 && !p.lent.contains("7000"); }));
        mark("open"), field(d, "ports")->setText("1234"), seen("asked-bob");
        ok("what was being typed stays when the friend asks", until([&] { return text(d).contains("5900"); }) && field(d, "ports")->text() == "1234" && p.notices.size() == 1 && p.notices[0].text == T("Bob: asks for TCP 5900", "Bob: pede TCP 5900"), [&] { return text(d); });
        shot(d, "asked"), d->reject(), QTest::qWait(100);
        QPushButton *bar = nullptr;
        for (auto *b : w.findChildren<QPushButton *>()) if (b->isVisible() && b->text().contains("5900")) bar = b;
        ok("and a line in the window", bar), shot(&w, "bar");
        if (!bar) return 1;
        bar->click(), d = dialog();
        ok("which opens the page", d && until([&] { return button(d, "yes-"); }) && p.notices.isEmpty() && !bar->isVisible());
        press(d, "yes-");
        ok("allowed", until([&] { return p.lent.contains("tcp/5900 " + other) && !button(d, "yes-") && rows(d) == 3; }));
        d->reject(), mark("allowed"), seen("asked2-bob"), ok("asked again", until([&] { return p.notices.size() == 1; }));
        d = new PluginPage(w.s, &w, id, "friend", other), w.show_dialog(d), ok("nothing opens by itself", until([&] { return button(d, "no-"); }) && !p.lent.contains("9999"));
        press(d, "no-"), ok("refused", until([&] { return !button(d, "no-"); }) && !p.lent.contains("9999")), d->reject(), mark("refused");
        seen("asked3-bob"), QTest::qWait(500), ok("and he is not heard for a while", p.notices.isEmpty());
        // somebody without the plugin
        d = new PluginPage(w.s, &w, id, "friend", cid), w.show_dialog(d), until([&] { return field(d, "ports"); });
        field(d, "ports")->setText("4000"), press(d, "add");
        ok("who does not have the plugin gets nothing, and the page says so", until([&] { return rows(d) == 1; }) && (QTest::qWait(300), !p.lent.contains("4000")) && !p.lent.contains(cid) && text(d).contains(T("does not have this plugin", "não está com este plugin")), [&] { return p.lent + text(d); });
        shot(d, "without"), press(d, "del-"), until([&] { return !rows(d); }), d->reject();
        // a network, and all of it
        ok("a line in the menu of the network", click(w, w.tree->topLevelItem(0), MENU).contains(MENU)), d = dialog();
        if (!d) return 1;
        field(d, "ports")->setText("25565"), press(d, "add");
        ok("ports for the network", until([&] { return p.lent.contains("25565 " + other); }) && p.opened(id).last() == "TCP + UDP 25565 (" + net_of(w.s, net)["name"].toString() + ")" && !p.lent.contains(cid) && !d->values.contains("side"), [&] { return p.lent; });
        shot(d, "network"), d->reject(), mark("net");
        QTest::qWait(300), ok("the service took all of it", p.trouble.contains(id) != qEnvironmentVariableIsSet("KERNEL"), [&] { return p.trouble.value(id); });
        p.trouble.clear(); // without nftables it says no
        auto *st = new Settings(w.s, w.u, &w);
        st->show(), st->tabs->setCurrentIndex(Settings::Extra), QTest::qWait(400), shot(st, "tab");
        QPushButton *all = nullptr;
        for (auto *b : st->findChildren<QPushButton *>()) if (b->text() == T("Open ports…", "Portas abertas…")) all = b;
        ok("the settings have the page of all", all && text(st).contains("25565"));
        if (!all) return 1;
        all->click();
        PluginPage *a = nullptr;
        until([&] { for (auto *q : st->findChildren<QDialog *>()) if (auto *x = dynamic_cast<PluginPage *>(q)) a = x; return a && rows(a) == 4; });
        ok("with everything", a && rows(a) == 4 && text(a).contains("25565") && text(a).contains("Bob")), a ? shot(a, "all") : void();
        delete st;
        // the network is turned off here, and on
        w.s->send("pause " + net + " 1"), ok("a network that is off here has no ports", until([&] { return p.lent.isEmpty(); }));
        w.s->send("pause " + net + " 0"), ok("and has them again", until([&] { return p.lent.contains("25565 " + other) && p.lent.contains("tcp/22 " + other); }));
        mark("again"), ok("he turned it off: closed for him too", until([&] { return p.lent.isEmpty() && p.opened(id).isEmpty(); }, 20000)), mark("closed");
        ok("and on: open again", until([&] { return p.lent.contains("25565 " + other); }, 20000));
        d = new PluginPage(w.s, &w, id, "friend", other), w.show_dialog(d), until([&] { return rows(d) == 3; });
        QPointer<PluginPage> gone = d;
        p.turn(w.u, id, false);
        ok("turned off: nothing is open, and its page closes", until([&] { return p.lent.isEmpty() && !gone; }) && !QFileInfo::exists(start) && !click(w, friend_(), "").contains(MENU));
        p.turn(w.u, id, true), ok("on again: it did not forget", until([&] { return p.opened(id).size() == 4 && p.lent.contains("25565"); }), [&] { return p.lent; });
        mark("back");
    } else {
        seen("open-ana");
        auto *d = new PluginPage(w.s, &w, id, "friend", other);
        w.show_dialog(d), until([&] { return d->values.contains("side"); });
        pick(d, 0)->g->button(1)->click();
        ok("he sees what is open for him there", until([&] { return text(d).contains("TCP + UDP 8000, TCP 22 (1 h)") && text(d).contains(peer()["ip"].toString()); }), [&] { return text(d); });
        pick(d, 1)->g->button(1)->click(), field(d, "aports")->setText("5900"), press(d, "ask");
        ok("he asks", until([&] { return button(d, "cancel"); }) && text(d).contains("5900") && d->height() <= 520), shot(d, "ask");
        mark("asked"), seen("allowed-ana");
        ok("and gets it", until([&] { return text(d).contains(T("accepted", "aceito")) && text(d).contains("TCP 5900"); }), [&] { return text(d); });
        field(d, "aports")->setText("9999"), press(d, "ask"), until([&] { return button(d, "cancel"); }), mark("asked2"), seen("refused-ana");
        ok("a no", until([&] { return text(d).contains(T("refused", "recusado")) && field(d, "aports"); })), shot(d, "no");
        field(d, "aports")->setText("9998"), press(d, "ask"), ok("and at once the next time", until([&] { return text(d).contains(T("refused", "recusado")) && !button(d, "cancel"); })), mark("asked3");
        seen("net-ana"), ok("ports of the network are seen too", until([&] { return text(d).contains("25565"); }), [&] { return text(d); });
        d->reject(), seen("again-ana"), p.turn(w.u, id, false), seen("closed-ana"), p.turn(w.u, id, true), seen("back-ana");
    }
    mark("done"), seen("done-ana"), seen("done-bob");
    p.forget(), ok("Remove all ends it", until([&] { return p.lent.isEmpty() && !p.waits(); }) && !QFileInfo::exists(start));
    return bad;
}
