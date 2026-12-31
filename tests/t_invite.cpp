// SPDX-License-Identifier: GPL-3.0-or-later
// The invitation that is one text, from one window to the other, with two real
// services. Arguments: the two sockets. SHOT: a folder for pictures.
#define ELO_TEST
#include "../src/window.cpp"
#include <QtTest>
#include <cstdio>
static int bad;
static void ok(const char *n, bool v) { bad += !v; printf("%s invite window: %s\n", v ? "PASS" : "FAIL", n), fflush(stdout); }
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
static QString order(Service *s, const QString &c)
{
    QString r = "?";
    s->send(c, [&r](const QString &e) { r = e; }), until([&] { return r != "?"; });
    return r;
}
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir home;
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, home.path());
    pt = qEnvironmentVariableIsSet("PT");
    look::dress(app);
    qputenv("ELO_SOCK", argv[1]);
    Window a;
    qputenv("ELO_SOCK", argv[2]);
    Window b;
    a.show(), b.show();
    ok("both services answer", until([&] { return a.s->now["ready"].toBool() && b.s->now["ready"].toBool() && !a.s->now["nets"].toArray().isEmpty(); }));
    const QString net = a.s->now["nets"].toArray()[0].toObject()["id"].toString();
    auto tickets = [&] { return net_of(a.s, net)["tickets"].toArray(); };
    auto *i = new InviteDialog(a.s, &a, net);
    auto *o = static_cast<OwnInvite *>(i->own);
    i->show();
    ok("it begins with the new invitation, for one person and one hour", o->start->isVisible() && !i->one->isVisible() && !o->open->isVisible() && !o->elo() && o->time->currentData().toInt() == 60);
    shot(i, "start");
    o->make->click();
    ok("a closed text and four words", until([&] { return o->sent->isVisible(); }, 15000) && o->spoken->isVisible() && i->three->isVisible() && !i->two->isVisible() && o->text->text().startsWith("enlace-") && o->four->text().simplified().count(' ') == 3);
    ok("and the service has the ticket", until([&] { return tickets().size() == 1 && o->end->isEnabled(); }) && !tickets()[0].toObject()["elo"].toBool());
    shot(i, "sent");
    const QString said = o->four->text().simplified();
    o->copy->click();
    auto *j = new JoinDialog(b.s, &b);
    auto *w = static_cast<OwnJoin *>(j->own);
    j->show();
    ok("Join has what was copied, and asks for the words", j->inv->text() == o->text->text() && w->words->isVisible() && !j->join->isEnabled());
    shot(j, "join");
    w->words->setText(said + "x"), j->join->click();
    ok("a word with a mistake is explained", until([&] { return j->msg->isVisible() && j->msg->text().contains("4"); }));
    w->words->setText(said.section(' ', 1, 3) + " " + said.section(' ', 0, 0)), j->join->click();
    ok("and the wrong order", until([&] { return j->msg->isVisible() && j->msg->text() == problem("wrong_words"); }, 15000));
    shot(j, "wrong");
    w->words->setText("  " + said.toUpper() + " "), j->join->click();
    ok("with the words the friend waits", until([&] { return j->three->isVisible() && !j->two->isVisible(); }, 15000));
    ok("the request comes by itself", until([&] { return i->four->isVisible() && i->name->text() == b.s->now["name"].toString(); }, 12000) && !o->sent->isVisible());
    ok("and the friend knows that it arrived", until([&] { return j->how->text() == T("Your request arrived. Now the owner of the network has to accept it.", "Seu pedido chegou. Agora o dono da rede precisa aceitar."); }));
    i->yes->click();
    ok("accepted, connected, and the invitation is used up", until([&] { return i->step == InviteDialog::Done && i->entered && tickets().isEmpty(); }, 25000));
    i->more->click();
    ok("another one begins from the start", o->start->isVisible() && !o->sent->isVisible());
    o->with->g->button(1)->click(), o->who->setCurrentIndex(1);
    ok("for Elo, for many, a day long", o->note->text().contains("Elo") && o->time->currentData().toInt() == 24 * 60);
    o->make->click();
    ok("an open text, without words", until([&] { return o->sent->isVisible(); }) && !o->spoken->isVisible() && o->text->text().startsWith("elo-") && until([&] { return tickets().size() == 1; }));
    shot(i, "elo");
    QPointer<InviteDialog> first = i;
    i->close(), i = new InviteDialog(a.s, &a, net), o = static_cast<OwnInvite *>(i->own), i->show();
    ok("later it is in the list", o->open->isVisible() && o->lines->count() == 1), shot(i, "open");
    auto in = [&](int n) { return o->lines->itemAt(0)->widget()->findChildren<QPushButton *>()[n]; };
    in(0)->click();
    ok("and can be seen again", until([&] { return o->sent->isVisible(); }) && o->text->text().startsWith("elo-"));
    o->end->click();
    ok("cancelled", until([&] { return tickets().isEmpty() && o->start->isVisible() && !o->open->isVisible(); }));
    for (int n = 0; n < 4; n++) order(a.s, "ticket new " + net + " 60 0");
    o->make->click();
    ok("a fifth one is refused, and it says why", until([&] { return i->msg->isVisible() && i->msg->text() == problem("tickets"); }) && o->make->isEnabled());
    o->code->click();
    ok("the way with the code of the friend is there", i->one->isVisible() && !o->start->isVisible() && i->code->isVisible()), shot(i, "code");
    ok("small windows", i->width() == 400 && j->width() == 400);
    printf("%s\n", bad ? "FAILED" : "all right");
    return bad != 0;
}
