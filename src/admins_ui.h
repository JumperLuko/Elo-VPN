// SPDX-License-Identifier: GPL-3.0-or-later
// Enlace: a network with several administrators, in the menus of the list. The service does the rest, see council.h.
#pragma once

// who is a manager, and what this friend may do: see src/manager.h
class ManagerDialog : public QDialog {
public:
    Switch *in = new Switch, *out = new Switch;
    ManagerDialog(QWidget *p, const QString &nm, int can, std::function<void(int)> done) : QDialog(p)
    {
        setWindowTitle(T("Manager", "Gerente"));
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(18, 18, 18, 18), v->setSpacing(14);
        auto *c = new Card;
        CodeDialog::head(c, can ? nm + T(" is a manager", " é gerente") : T("Make ", "Tornar ") + nm + T(" a manager?", " gerente?"),
                         T("A manager helps while you are away, without the key of the network. It cannot take out an administrator or another manager, and you can take this back at any time.",
                           "Um gerente ajuda quando você não está, sem receber a chave da rede. Ele não tira administradores nem outros gerentes, e você pode voltar atrás quando quiser."));
        v->addWidget(c);
        auto *d = new Card;
        auto line = [&](Switch *w, const QString &t, const QString &s, bool on) {
            auto *h = new QHBoxLayout;
            auto *l = new QVBoxLayout;
            auto *below = label(s, look::soft, .93);
            below->setWordWrap(true), l->setSpacing(2), l->addWidget(label(t, look::text, 1, true)), l->addWidget(below);
            h->setSpacing(14), h->addLayout(l, 1), h->addWidget(w, 0, Qt::AlignVCenter), d->in->addLayout(h), w->set(on), w->setAccessibleName(t);
        };
        line(in, T("Invite and accept", "Convidar e aceitar"), T("New people. Who was taken out comes back only by an administrator.", "Pessoas novas. Quem foi tirado só volta por um administrador."), !can || can & 1);
        d->in->addSpacing(6);
        line(out, T("Remove people", "Tirar pessoas"), T("Members who have no post.", "Membros sem cargo."), can & 2);
        v->addWidget(d);
        auto *h = new QHBoxLayout;
        auto *no = button(can ? T("Not a manager any more", "Deixar de ser gerente") : T("Cancel", "Cancelar")), *ok = button(can ? T("Save", "Salvar") : T("Make manager", "Tornar gerente"), true);
        h->addWidget(no, 1), h->addWidget(ok, 1), h->setSpacing(8), v->addLayout(h);
        auto fit = [this, ok] { ok->setEnabled(in->isChecked() || out->isChecked()); };
        for (auto *w : {in, out}) connect(w, &QAbstractButton::clicked, this, [w, fit] { w->set(!w->isChecked()), fit(); }); // a Switch waits for who decides
        connect(no, &QPushButton::clicked, this, [this, can, done] { if (can) done(0); reject(); });
        connect(ok, &QPushButton::clicked, this, [this, done] { done(in->isChecked() | out->isChecked() << 1), accept(); });
        resize(380, 10), fit_to(this), no->setFocus();
    }
};
// what the window adds to the lines of the network that Elo put in the menu
template <class W> static void admins_menu(W *w, QMenu &m, QTreeWidgetItem *i)
{
    const QJsonObject d = i->data(0, Data).toJsonObject();
    const QString id = d["id"].toString(), nm = d["name"].toString();
    auto find = [&m](const QString &t) -> QAction * {
        for (auto *a : m.actions()) if (a->text() == t) return a;
        return nullptr;
    };
    auto put = [&](QAction *before, const QString &t, std::function<void()> f) {
        auto *a = new QAction(t, &m);
        if (f) QObject::connect(a, &QAction::triggered, w, f);
        a->setEnabled(bool(f)), m.insertAction(before, a);
    };
    const QString give = T("To come back you will need a new invitation.", "Para voltar, você vai precisar de um novo convite.");
    if (i->data(0, Kind) == KNet && d["mine"].toBool()) {
        QAction *end = find(T("Delete network…", "Apagar rede…"));
        if (!end) return;
        if (!d["admins"].toArray().isEmpty()) { // it goes on with the others
            put(end, T("Leave network…", "Sair da rede…"), [=] {
                w->show_dialog(new SureDialog(w, T("Leave network", "Sair da rede"), T("Leave ", "Sair de ") + nm + "?", T("It goes on with the other administrators. ", "Ela continua com os outros administradores. ") + give, T("Leave", "Sair"), [=] {
                    w->s->send("leave " + id, [=](const QString &e) {
                        if (e != "alone") { if (!e.isEmpty()) w->toast->say(problem(e), true); return; }
                        w->sure(T("Leave network", "Sair da rede"), T("Leave without a word?", "Sair sem avisar?"), T("Nobody with Enlace is online in this network to hear that you left. The others may go on seeing you as an administrator, and nobody can take an administrator out. It is better to leave when one of them is online.",
                                "Ninguém com Enlace está online nesta rede para saber que você saiu. Os outros podem continuar vendo você como administrador, e ninguém consegue tirar um administrador. É melhor sair quando um deles estiver online."), T("Leave anyway", "Sair mesmo assim"), "leave " + id + " now");
                    });
                }));
            });
            m.removeAction(end);
        } else if (d["state"] == "member") {
            auto *sub = new QMenu(T("Hand over and leave", "Passar a rede e sair"), &m);
            sub->setWindowFlag(Qt::FramelessWindowHint), sub->setAttribute(Qt::WA_TranslucentBackground);
            for (const auto &x : d["members"].toArray()) if (const QJsonObject p = friend_of(w->s, x.toString()); p["council"].toBool())
                QObject::connect(sub->addAction(called(p).replace("&", "&&") + "…"), &QAction::triggered, w, [=] {
                    w->sure(T("Hand over the network", "Passar a rede"), T("Hand over ", "Passar ") + nm + T(" to ", " para ") + called(p) + "?", T("Your friend becomes the administrator, and you leave. ", "Seu amigo vira o administrador, e você sai. ") + give, T("Hand over and leave", "Passar e sair"), "admin pass " + id + " " + p["id"].toString());
                });
            if (sub->isEmpty()) delete sub;
            else m.insertMenu(end, sub);
        }
    } else if (i->data(0, Kind) == KNet && hosts(d) && !organic(d) && d["state"] == "member") { // a manager
        QAction *end = find(T("Leave network…", "Sair da rede…"));
        put(end, T("Invite friends…", "Convidar amigos…"), [=] { w->show_dialog(new InviteDialog(w->s, w, id)); });
        put(end, T("Cancel sent invitations", "Cancelar convites enviados"), [=] { w->order("reinvite " + id), w->toast->say(T("Invitations sent before no longer work", "Os convites já enviados não valem mais")); });
        m.insertSeparator(end);
    } else if (i->data(0, Kind) == KPeer && i->parent()) {
        const QJsonObject n = i->parent()->data(0, Data).toJsonObject();
        if (n["post"].toInt() & 2 && !rules(n, id) && !post_of(n, id) && !d["waits"].toBool() && d["hint"] != "barred") {
            m.addSeparator();
            put(nullptr, T("Remove from the network…", "Tirar da rede…"), [=] {
                w->sure(T("Remove member", "Tirar membro"), T("Remove ", "Tirar ") + called(d) + "?", T("Only an administrator can let this friend in again. Who has Elo sees it when an administrator is online.", "Só um administrador pode aceitar este amigo de novo. Quem usa o Elo só vê isso quando um administrador estiver online."),
                        T("Remove", "Tirar"), "kick " + n["id"].toString() + " " + id);
            });
        }
        QAction *out = n["mine"].toBool() ? find(T("Remove from the network…", "Tirar da rede…")) : nullptr;
        if (!out) return;
        if (rules(n, id)) {
            put(out, T("Administrator: only leaves alone", "Administrador: só sai por conta própria"), {});
            m.removeAction(out);
        } else if (!d["council"].toBool()) put(out, d["up"].toBool() ? T("Make administrator (needs Enlace 1.3.0 there)", "Tornar administrador (precisa do Enlace 1.3.0 lá)") : T("Make administrator (when online)", "Tornar administrador (quando estiver online)"), {});
        else put(out, T("Make administrator…", "Tornar administrador…"), [=] {
            w->sure(T("New administrator", "Novo administrador"), T("Make ", "Tornar ") + called(d) + T(" an administrator?", " administrador?"),
                    T("Your friend will invite, accept and remove people and change the name, like you, also when you are offline. This cannot be undone: no administrator can take out another one.\n\nThe program keeps this rule, but somebody could change the program. Choose who you trust.",
                      "Seu amigo vai convidar, aceitar e tirar pessoas e mudar o nome, como você, mesmo com você offline. Não dá para desfazer: um administrador não consegue tirar outro.\n\nQuem cumpre essa regra é o programa, e alguém poderia mudar o programa. Escolha quem é de confiança."),
                    T("Make administrator", "Tornar administrador"), "admin add " + n["id"].toString() + " " + id);
        });
        const int can = post_of(n, id);
        if (!rules(n, id) && (can || d["manager"].toBool())) put(out, can ? T("Manager…", "Gerente…") : T("Make manager…", "Tornar gerente…"), [=] {
            w->show_dialog(new ManagerDialog(w, called(d), can, [=](int to) { w->order("manager " + n["id"].toString() + " " + id + " " + QString::number(to)); }));
        });
    }
}
