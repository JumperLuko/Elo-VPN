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
    ok("it begins with the new invitation, for one person, one hour, no PIN", o->start->isVisible() && !i->one->isVisible() && !o->open->isVisible() && !o->ask->isChecked() && o->time->currentData().toInt() == 60);
    shot(i, "start");
    o->ask->click(), ok("the PIN says what it is for", o->ask->isChecked() && o->note->text().contains("PIN"));
    shot(i, "ask");
    o->make->click();
    ok("a text and four digits", until([&] { return o->sent->isVisible(); }) && o->spoken->isVisible() && i->three->isVisible() && !i->two->isVisible() && o->text->text().startsWith("enlace-") && o->pin->text().remove(' ').size() == 4);
    ok("and the service has the ticket", until([&] { return tickets().size() == 1 && o->end->isEnabled(); }) && tickets()[0].toObject()["pin"].toString() == o->pin->text().remove(' '));
    shot(i, "sent");
    const QString said = o->pin->text().remove(' '), wrong = QString::number((said.toInt() + 1) % 10000).rightJustified(4, '0');
    o->copy->click();
    auto *j = new JoinDialog(b.s, &b);
    auto *w = static_cast<OwnJoin *>(j->own);
    j->show();
    ok("Join has what was copied, and asks for the PIN", j->inv->text() == o->text->text() && w->pin->isVisible() && !j->join->isEnabled());
    shot(j, "join");
    QTest::keyClicks(w->pin, "12x"), ok("only digits, and all four", w->pin->text() == "12" && !j->join->isEnabled());
    w->pin->setText(wrong), j->join->click();
    ok("a wrong one is explained", until([&] { return w->again->isVisible() && w->why->text() == problem("pin_wrong"); }, 12000) && !j->three->isVisible() && !j->two->isVisible() && i->step == InviteDialog::Send);
    shot(j, "wrong"), QTest::qWait(1500), ok("and it stays so", w->again->isVisible() && !j->four->isVisible() && !j->approval->isVisible());
    w->other->setText(said), w->retry->click();
    ok("with the right one the friend waits", until([&] { return j->three->isVisible() && !w->again->isVisible(); }, 12000));
    ok("the request comes by itself", until([&] { return i->four->isVisible() && i->name->text() == b.s->now["name"].toString(); }, 12000) && !o->sent->isVisible());
    ok("and the friend knows that it arrived", until([&] { return j->how->text() == T("Your request arrived. Now the owner of the network has to accept it.", "Seu pedido chegou. Agora o dono da rede precisa aceitar."); }));
    i->yes->click();
    ok("accepted, connected, and the invitation is used up", until([&] { return i->step == InviteDialog::Done && i->entered && tickets().isEmpty(); }, 25000));
    i->more->click();
    ok("another one begins from the start", o->start->isVisible() && !o->sent->isVisible());
    if (o->ask->isChecked()) o->ask->click();
    o->who->setCurrentIndex(1);
    ok("without a PIN, for many, a day long", o->note->text().contains(T("name of the network", "nome da rede")) && o->time->currentData().toInt() == 24 * 60);
    o->make->click();
    ok("a text for both programs", until([&] { return o->sent->isVisible(); }) && !o->spoken->isVisible() && o->text->text().startsWith("enlace-") && until([&] { return tickets().size() == 1; }));
    shot(i, "both");
    QPointer<InviteDialog> first = i;
    i->close(), i = new InviteDialog(a.s, &a, net), o = static_cast<OwnInvite *>(i->own), i->show();
    ok("later it is in the list", o->open->isVisible() && o->lines->count() == 1), shot(i, "open");
    auto in = [&](int n) { return o->lines->itemAt(0)->widget()->findChildren<QPushButton *>()[n]; };
    in(0)->click();
    ok("and can be seen again", until([&] { return o->sent->isVisible(); }) && o->text->text().startsWith("enlace-"));
    o->end->click();
    ok("cancelled", until([&] { return tickets().isEmpty() && o->start->isVisible() && !o->open->isVisible(); }));
    for (int n = 0; n < 4; n++) order(a.s, "ticket new " + net + " 60 0");
    o->make->click();
    ok("a fifth one is refused, and it says why", until([&] { return i->msg->isVisible() && i->msg->text() == problem("tickets"); }) && o->make->isEnabled());
    o->code->click();
    ok("the way with the code of the friend is there", i->one->isVisible() && !o->start->isVisible() && i->code->isVisible()), shot(i, "code");
    // over Tor: Ana has one, that only this test calls so, and Bob does not
    for (const auto &x : tickets()) order(a.s, "ticket end " + net + " " + x.toObject()["id"].toString());
    o->code->click(), i->msg->hide(), o->hide->click();
    ok("Tor: the note says what it hides", o->hide->isChecked() && o->note->text().contains("program “tor”")), shot(i, "tor");
    o->make->click();
    ok("Tor: a text for it", until([&] { return o->sent->isVisible(); }) && o->text->text().startsWith("enlace-bu") && o->how->text().contains("Tor") && !i->three->findChild<QLineEdit *>()->isVisible() && until([&] { return tickets().size() == 1 && tickets()[0].toObject()["tor"].toBool(); })), shot(i, "tor_sent");
    j->close(), j = new JoinDialog(b.s, &b), w = static_cast<OwnJoin *>(j->own), j->show(), j->inv->setText(o->text->text());
    ok("Tor: it asks for no PIN", !w->pin->isVisible() && !w->apart->isVisible() && j->join->isEnabled()), j->join->click();
    ok("Tor: without the program it says what is missing", until([&] { return j->msg->isVisible() && j->msg->text() == tor_missing(); })), shot(j, "tor_join");
    j->inv->setText("enlace-bw"), ok("Tor: and one with a PIN asks for it", w->pin->isVisible());
    QJsonObject n{{"name", "Casa"}, {"tor", true}, {"heard", false}};
    ok("Tor: who waits has no code to send", w->stopped(n) && !j->four->isVisible() && !j->approval->isVisible() && !j->how->text().isEmpty());
    auto page = [&](Window &of) { auto *s = new Settings(of.s, of.u, &of); s->show(), s->tabs->setCurrentIndex(Settings::Direct), QTest::qWait(100); return s; };
    auto *pa = page(a), *pb = page(b);
    auto row = [](QWidget *w) { for (auto *x : w->findChildren<QWidget *>()) if (auto *r = dynamic_cast<TorRow *>(x)) return r; return (TorRow *)nullptr; };
    auto *ta = row(pa), *tb = row(pb);
    auto turn = [](TorRow *r) { r->on->click(); };
    turn(ta), ok("Tor: turned on in Settings", until([&] { return a.s->now["tor"].toObject()["on"].toBool() && ta->says->isVisible(); })), shot(pa, "tor_on");
    turn(tb), ok("Tor: or it says what to install", until([&] { return tb->says->text() == tor_missing(); }) && !tb->on->isChecked()), shot(pb, "tor_missing");
    turn(ta), ok("Tor: and off", until([&] { return !a.s->now["tor"].toObject()["on"].toBool() && !ta->says->isVisible(); }));
    ok("small windows", i->width() == 400 && j->width() == 400);
    printf("%s\n", bad ? "FAILED" : "all right");
    return bad != 0;
}
