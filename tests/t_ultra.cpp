// SPDX-License-Identifier: GPL-3.0-or-later
// The mode Ultra in the windows, with a real service: turning it on, what is
// left of Settings and of the invitations, and the way back. Argument: the
// socket. SHOT: a folder for pictures.
#define ELO_TEST
#include "../src/window.cpp"
#include <QtTest>
#include <cstdio>
static int bad;
static void ok(const char *n, bool v) { bad += !v; printf("%s ultra window: %s\n", v ? "PASS" : "FAIL", n), fflush(stdout); }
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
template <class T> static T *in(QWidget *w) { for (QWidget *x : w->findChildren<QWidget *>()) if (auto *t = dynamic_cast<T *>(x)) return t; return nullptr; }
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir home;
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, home.path());
    pt = qEnvironmentVariableIsSet("PT");
    look::dress(app), qputenv("ELO_SOCK", argv[1]);
    QApplication::setQuitOnLastWindowClosed(false);
    Window w;
    w.show();
    auto ready = [&] { return w.s->now["ready"].toBool(); };
    auto *bar = in<UltraBar>(&w);
    ok("nothing of it in the common profile", until(ready) && ultra_known && !ultra_on && !bar->isVisible());
    const QString name = w.s->now["name"].toString(), ip = w.s->now["ip"].toString();
    auto *c = new Settings(w.s, w.u, &w);
    c->tabs->setCurrentIndex(Settings::Direct), c->show();
    auto *row = in<UltraRow>(c);
    ok("its row is in Settings, off, and Settings is not taller than a small notebook", row && row->isVisible() && !row->on->isChecked() && c->height() <= 560);
    printf("     %d\n", c->height()), shot(c, "settings");
    row->on->click();
    UltraDialog *d = nullptr;
    ok("it asks first, and wants a name", until([&] { return (d = in<UltraDialog>(c)) && d->isVisible(); }) && d->name->isVisible() && !d->go->isEnabled() && !row->on->isChecked());
    shot(d, "ask");
    d->name->setText("Raposa"), ok("with one it can go on", d->go->isEnabled());
    d->go->click();
    auto *g = w.findChild<QObject *>() ? [&]() -> UltraGuard * { for (QObject *o : w.children()) if (auto *x = dynamic_cast<UltraGuard *>(o)) return x; return nullptr; }() : nullptr;
    ok("the service is another profile, and the window begins again", until([&] { return ultra_on && ready(); }) && g && g->begun == 1 && w.s->now["name"] == "Raposa" && w.s->now["ip"] != ip && w.s->now["nets"].toArray().isEmpty());
    ok("the window says it", until([&] { return bar->isVisible(); }) && bar->b->text().startsWith(ultra_name()));
    w.u->first.start(), w.u->check(), ok("nothing looks for a new version", w.u->state == Updater::Idle);
    QTest::qWait(1200), ok("not by itself either", w.u->state == Updater::Idle && !w.u->first.isActive());
    delete c, shot(&w, "main");
    c = new Settings(w.s, w.u, &w), c->tabs->setCurrentIndex(Settings::Direct), c->show(), row = in<UltraRow>(c);
    ok("Settings has only what goes with it", row->isVisible() && row->on->isChecked() && !in<DomainCard>(c)->isVisible() && !c->door->isVisible() && !c->relay->isVisible() && !c->tabs->isTabVisible(Settings::Extra));
    shot(c, "settings-on"), c->tabs->setCurrentIndex(Settings::Network), ok("and no forwards, no games, no passage", !c->lan->isVisible() && !in<PassRow>(c)->isVisible() && c->guard->isVisible());
    shot(c, "network-on"), c->tabs->setCurrentIndex(Settings::General), ok("and nothing that stays written", !in<PastRow>(c)->isVisible());
    c->tabs->setCurrentIndex(Settings::About), ok("and no updates", !c->autoup->isVisible()), delete c;
    ok("a network in it", until([&] { return w.s->alive; }) && (w.s->send("create Toca", {}), until([&] { return !w.s->now["nets"].toArray().isEmpty(); })));
    auto *i = new InviteDialog(w.s, &w, w.s->now["nets"].toArray()[0].toObject()["id"].toString());
    auto *o = static_cast<OwnInvite *>(i->own);
    i->show(), ok("an invitation is over Tor without asking", o->start->isVisible() && !o->hide->isVisible() && !o->code->isVisible() && o->note->text().contains("IP") && !i->one->isVisible());
    shot(i, "invite"), o->make->click();
    ok("and its text says so", until([&] { return o->sent->isVisible(); }) && o->hidden() && o->text->text().contains(QRegularExpression("^enlace-b[yz23]")));
    shot(i, "sent");
    const QString code = o->text->text();
    delete i;
    auto *j = new JoinDialog(w.s, &w);
    j->show(), ok("Join takes a text, and shows no code of this PC", j->inv->isVisible() && !j->one->isVisible());
    shot(j, "join"), delete j;
    bar->b->click();
    SureDialog *q = nullptr;
    ok("the bar is the way out, and asks", until([&] { return (q = in<SureDialog>(&w)) && q->isVisible(); }));
    shot(q, "leave");
    for (auto *b : q->findChildren<QPushButton *>()) if (b->property("main").toBool()) { b->click(); break; }
    ok("and the common profile is back", until([&] { return !ultra_on && ready(); }) && g->begun == 2 && w.s->now["name"].toString() == name && w.s->now["ip"] == ip && !bar->isVisible());
    j = new JoinDialog(w.s, &w), j->show(), j->inv->setText(code), j->join->click();
    ok("there its invitation is not taken, and it says why", until([&] { return j->msg->isVisible(); }) && j->msg->text() == problem("ultra_only"));
    shot(j, "wrong");
    printf("%d failed\n", bad);
    return bad != 0;
}
