// SPDX-License-Identifier: GPL-3.0-or-later
// A network that belongs to nobody, in three windows with three real services.
// Arguments: the three sockets. SHOT: a folder for pictures.
#define ELO_TEST
#include "../src/window.cpp"
#include <QtTest>
#include <cstdio>
static int bad;
static void ok(const char *n, bool v) { bad += !v; printf("%s organic window: %s\n", v ? "PASS" : "FAIL", n), fflush(stdout); }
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
template <class D> static D *dialog(QWidget *of)
{
    D *d = nullptr;
    until([&] { for (auto *x : of->findChildren<QDialog *>()) if (auto *is = dynamic_cast<D *>(x); is && is->isVisible()) d = is; return d != nullptr; }, 5000);
    return d;
}
static QJsonObject net(const Window &w) { return w.s->now["nets"].toArray().isEmpty() ? QJsonObject() : w.s->now["nets"].toArray()[0].toObject(); }
static QTreeWidgetItem *line(const Window &w, const QString &nm)
{
    auto *t = w.tree->topLevelItem(0);
    for (int i = 0; t && i < t->childCount(); i++) if (t->child(i)->data(0, Data).toJsonObject()["name"].toString() == nm) return t->child(i);
    return nullptr;
}
static QString hint(const Window &w, const QString &nm) { auto *l = line(w, nm); return l ? l->data(0, Data).toJsonObject()["hint"].toString() : "none"; }
static bool up(const Window &w, const QString &nm) { auto *l = line(w, nm); return l && l->data(0, Data).toJsonObject()["up"].toBool(); }
static QStringList texts(const QMenu &m) { QStringList l; for (auto *a : m.actions()) l << a->text(); return l; }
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
    qputenv("ELO_SOCK", argv[3]);
    Window c;
    a.show(), b.show(), c.show();
    ok("the services answer", until([&] { return a.s->now["ready"].toBool() && b.s->now["ready"].toBool() && c.s->now["ready"].toBool(); }));

    a.new_net();
    auto *n = dialog<NameDialog>(&a);
    ok("a new network is private when nothing is said", n && new_kind && own_create() == "create "), shot(n, "new");
    new_kind->setCurrentIndex(1), n->e->setText("Praia");
    ok("or of everybody", own_create() == "organic new "), shot(n, "new_organic");
    n->go->click();
    auto *i = dialog<InviteDialog>(&a);
    ok("it goes on to the invitation", i && organic(net(a)) && !net(a)["mine"].toBool() && hosts(net(a)));
    auto *o = static_cast<OwnInvite *>(i->own);
    ok("which says that it is not for Elo", o->note->text().contains("1.5.0") && !o->note->text().contains(plain("with Elo", "para o Elo"))), shot(i, "invite");
    o->make->click(), ok("one text", until([&] { return o->sent->isVisible(); }) && o->text->text().startsWith("enlace-b") && !o->spoken->isVisible());
    o->copy->click();

    auto *j = new JoinDialog(b.s, &b);
    auto *w = static_cast<OwnJoin *>(j->own);
    j->show();
    ok("Join has it, says what it is, and asks who connects", j->inv->text() == o->text->text() && w->apart->isVisible() && !w->pin->isVisible() && !w->some->isChecked() && j->join->isEnabled()), shot(j, "join");
    j->join->click();
    ok("it waits for who invited, not for an owner", until([&] { return j->three->isVisible() && j->how->text() == T("Your request arrived. Now who invited you has to accept it.", "Seu pedido chegou. Agora quem convidou você precisa aceitar."); }, 12000)), shot(j, "wait");
    ok("the request comes", until([&] { return i->four->isVisible(); }, 12000)), i->yes->click();
    ok("in, and connected", until([&] { return i->step == InviteDialog::Done && i->entered && up(b, "Ana"); }, 25000) && !i->confirmCode->isVisible()), i->close();
    ok("the list says who invited whom", until([&] { return line(a, "Bob") && line(a, "Bob")->data(0, Data).toJsonObject()["by"].toString() == "Ana"; }));

    // the one that came by the invitation invites too, with a PIN; and the third is careful
    auto *plus = b.tree->itemWidget(b.tree->topLevelItem(0), 0);
    ok("Bob has the plus", plus && !plus->findChildren<QAbstractButton *>().isEmpty()), plus->findChildren<QAbstractButton *>()[0]->click();
    i = dialog<InviteDialog>(&b), o = static_cast<OwnInvite *>(i->own), o->ask->click(), o->make->click();
    ok("with a PIN", until([&] { return o->spoken->isVisible(); }) && o->text->text().startsWith("enlace-b"));
    auto *k = new JoinDialog(c.s, &c);
    w = static_cast<OwnJoin *>(k->own), k->show(), k->inv->setText(o->text->text());
    ok("Join asks for both", w->apart->isVisible() && w->pin->isVisible() && !k->join->isEnabled());
    w->some->click(), w->pin->setText(o->pin->text().remove(' ')), ok("only who I allow", w->some->isChecked() && k->join->isEnabled()), shot(k, "join_pin"), k->join->click();
    ok("the request comes to Bob", until([&] { return i->four->isVisible(); }, 12000)), i->yes->click();
    ok("Cid is in", until([&] { return up(c, "Bob") && line(c, "Ana") && line(a, "Cid"); }, 25000)), i->close();
    ok("Ana is in his list, not connected, with a button", line(c, "Ana")->data(0, Kind) == KAsk && c.tree->itemWidget(line(c, "Ana"), 0) && c.tree->topLevelItem(0)->data(0, Data).toJsonObject()["count"] == "2/3");
    ok("and she sees that he may not want it", until([&] { return hint(a, "Cid") == "dark"; }, 14000)), shot(&a, "list_a"), shot(&c, "list_c");
    QMenu m1, m2, m3, m4;
    m1.addAction(T("Leave network…", "Sair da rede…")), organic_menu(&c, m1, c.tree->topLevelItem(0));
    ok("the menu of the network", texts(m1).contains(T("Who connects with me…", "Quem se conecta comigo…")) && texts(m1).contains(T("Invite friends…", "Convidar amigos…")) && texts(m1).count(T("Leave network…", "Sair da rede…")) == 1);
    organic_menu(&c, m2, line(c, "Bob")), organic_menu(&a, m3, line(a, "Bob")), ok("and of a friend", texts(m2).contains(T("Do not allow any more", "Não permitir mais")) && texts(m3).isEmpty());

    auto *r = new ReachDialog(c.s, &c, net_of(c.s, net(c)["id"].toString()), [&](const QString &t) { c.order(t); });
    r->show();
    ok("who connects with me", r->some->isChecked() && r->who->isVisible() && r->each.size() == 2 && r->each[0].second->isChecked() != r->each[1].second->isChecked()), shot(r, "reach");
    for (auto &x : r->each) if (!x.second->isChecked()) x.second->click();
    r->save->click(), ok("allowed: connected, in both windows", until([&] { return up(c, "Ana") && up(a, "Cid"); }, 30000)), shot(&c, "list_all");
    r = new ReachDialog(c.s, &c, net_of(c.s, net(c)["id"].toString()), [&](const QString &t) { c.order(t); }), r->show(), r->some->click(), ok("everybody", !r->who->isVisible()), r->save->click();
    ok("and it is so", until([&] { return !net(c)["organic"].toObject()["some"].toBool(); }) && up(c, "Ana"));
    r->close();

    for (auto *x : m1.actions()) if (x->text() == T("Leave network…", "Sair da rede…")) x->trigger();
    auto *q = dialog<SureDialog>(&c);
    ok("leaving is asked first", q != nullptr), shot(q, "leave");
    for (auto *x : q->findChildren<QPushButton *>()) if (x->text() == T("Leave", "Sair")) x->click();
    ok("Cid left, and the others go on", until([&] { return net(c).isEmpty() && !line(a, "Cid") && !line(b, "Cid"); }, 12000) && up(a, "Bob") && until([&] { return c.tree->topLevelItemCount() == 0; }));
    printf("%s\n", bad ? "FAILED" : "all right");
    return bad != 0;
}
