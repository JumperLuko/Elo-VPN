// SPDX-License-Identifier: GPL-3.0-or-later
// Enlace: a network that belongs to nobody, in the window: how it begins, who this PC connects with in it, and its
// members in the list and the menus. The service does the rest, see organic.h.
#pragma once

// ---- a new network: with an owner, or with none
static QPointer<Choice> new_kind;
static NameDialog *own_new(NameDialog *d)
{
    auto *c = d->findChild<Card *>();
    auto *kind = new Choice;
    auto *note = label("", look::soft, .95);
    kind->addItems({T("Private: it is yours", "Privada: ela é sua"), T("Organic: it is everybody's", "Orgânica: ela é de todos")}), kind->setAccessibleName(T("Type of network", "Tipo de rede"));
    c->in->insertWidget(c->in->indexOf(d->go), kind), c->in->insertWidget(c->in->indexOf(d->go), note);
    auto say = [d, note](int i) {
        note->setText(i ? T("Each member can invite, and only leaves alone. Nobody removes anybody or changes the name, not even you, and it ends when the last one leaves. For friends of friends. Everybody needs Enlace 1.5.0.",
                            "Cada membro pode convidar e só sai por conta própria. Ninguém tira ninguém nem muda o nome, nem você, e ela só acaba quando o último sair. Boa para amigos de amigos. Todos precisam do Enlace 1.5.0.")
                        : T("You invite and remove people, and can share that with others later.", "Você convida e tira pessoas, e depois pode dividir isso com outros."));
        fit_to(d);
    };
    QObject::connect(kind, &QComboBox::currentIndexChanged, d, say), say(0);
    return new_kind = kind, d;
}
static QString own_create() { return new_kind && new_kind->currentIndex() == 1 ? "organic new " : "create "; }

// ---- who this PC connects with
// a switch with a line below its name
static QHBoxLayout *switch_row(Switch *w, const QString &t, const QString &s)
{
    auto *h = new QHBoxLayout;
    auto *l = new QVBoxLayout;
    l->setSpacing(2), l->addWidget(label(t, look::text, 1, true));
    if (!s.isEmpty()) l->addWidget(label(s, look::soft, .93));
    h->setSpacing(14), h->addLayout(l, 1), h->addWidget(w, 0, Qt::AlignVCenter), w->setAccessibleName(t);
    return h;
}
static QString only_text() { return T("Only who I allow", "Só quem eu permitir"); }
static QString only_note() { return T("You connect with who invited you, and see the others in the list to allow them one by one. Whoever you connect with knows your IP address; the others do not get it.",
                                      "Você se conecta com quem convidou você e vê os outros na lista, para permitir um a um. Quem se conecta com você sabe o seu IP; os outros não recebem."); }
class ReachDialog : public QDialog {
public:
    Switch *some = new Switch;
    Card *who = new Card;
    QPushButton *save = button(T("Save", "Salvar"), true);
    QList<QPair<QString, Switch *>> each;
    ReachDialog(Service *s, QWidget *p, const QJsonObject &n, std::function<void(QString)> order) : QDialog(p)
    {
        const QString id = n["id"].toString();
        const bool was = n["organic"].toObject()["some"].toBool();
        setWindowTitle(T("Who connects with me", "Quem se conecta comigo"));
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(18, 18, 18, 18), v->setSpacing(14);
        auto *c = new Card;
        CodeDialog::head(c, T("In ", "Em ") + n["name"].toString(), T("Members can invite friends that you do not know. Each side has to want the connection.", "Os membros podem convidar amigos que você não conhece. Os dois lados precisam querer a conexão."));
        c->in->addLayout(switch_row(some, only_text(), only_note())), v->addWidget(c), some->set(was);
        CodeDialog::head(who, T("Allowed", "Permitidos"), T("Whoever knew your IP address before goes on knowing it.", "Quem já sabia o seu IP continua sabendo."));
        auto *in = new QWidget;
        auto *rows = new QVBoxLayout(in);
        rows->setContentsMargins(0, 0, 6, 0), rows->setSpacing(8);
        for (const auto &x : n["organic"].toObject()["people"].toArray()) {
            const QJsonObject o = x.toObject();
            auto *w = new Switch;
            const QString by = o["by"].toString();
            w->set(o["let"].toBool()), w->setProperty("was", w->isChecked()), each << qMakePair(o["id"].toString(), w);
            rows->addLayout(switch_row(w, called(o), by.isEmpty() ? T("Began the network", "Começou a rede") : T("Invited by ", "Convite de ") + by));
            connect(w, &QAbstractButton::clicked, w, [w] { w->set(!w->isChecked()); });
        }
        auto *area = new QScrollArea;
        area->setWidget(in), area->setWidgetResizable(true), area->setFrameShape(QFrame::NoFrame), area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        area->viewport()->setAutoFillBackground(false), in->setAutoFillBackground(false), area->setFixedHeight(qMin(230, in->sizeHint().height()));
        who->in->addWidget(area), v->addWidget(who);
        auto *h = new QHBoxLayout;
        auto *no = button(T("Cancel", "Cancelar"));
        h->addWidget(no, 1), h->addWidget(save, 1), h->setSpacing(8), v->addLayout(h);
        auto fit = [this] { who->setVisible(some->isChecked() && !each.isEmpty()), fit_to(this); };
        connect(some, &QAbstractButton::clicked, this, [this, fit] { some->set(!some->isChecked()), fit(); });
        connect(no, &QPushButton::clicked, this, &QDialog::reject);
        connect(save, &QPushButton::clicked, this, [this, id, was, order] {
            // who comes in first, and who goes last: nobody is cut for a moment
            for (int yes : {1, 0}) {
                if (some->isChecked() && yes == 0 && !was) order("organic who " + id + " 1");
                for (const auto &x : each) if (some->isChecked() && x.second->isChecked() == yes && x.second->property("was").toBool() != bool(yes)) order("organic let " + id + " " + x.first + (yes ? " 1" : " 0"));
            }
            if (was && !some->isChecked()) order("organic who " + id + " 0");
            accept();
        });
        Q_UNUSED(s);
        resize(400, 10), fit(), save->setFocus();
    }
};

// ---- in the list
static QList<QJsonObject> strangers(const QJsonObject &n) // members that are no friends of this PC, by its own choice
{
    QList<QJsonObject> l;
    QSet<QString> there;
    for (const auto &x : n["members"].toArray()) there << x.toString(); // a friend by another network
    for (const auto &x : n["blocked"].toArray()) there << x.toObject()["id"].toString();
    for (const auto &x : n["organic"].toObject()["people"].toArray()) if (const QJsonObject p = x.toObject(); p["far"].toBool() && !there.contains(p["id"].toString())) l << p;
    std::stable_sort(l.begin(), l.end(), [](const QJsonObject &a, const QJsonObject &b) { return a["name"].toString().localeAwareCompare(b["name"].toString()) < 0; });
    return l;
}
static void own_person(const QJsonObject &n, QJsonObject &p) // what the network says of a friend
{
    for (const auto &x : n["organic"].toObject()["people"].toArray()) if (const QJsonObject o = x.toObject(); o["id"] == p["id"]) {
        p["by"] = o["by"];
        if (o["dark"].toBool() && p["hint"] != "off") p["hint"] = "dark";
    }
}
template <class W> static void organic_menu(W *w, QMenu &m, QTreeWidgetItem *i)
{
    const QJsonObject d = i->data(0, Data).toJsonObject();
    const QString id = d["id"].toString(), nm = d["name"].toString();
    auto put = [&](QAction *before, const QString &t, std::function<void()> f) {
        auto *a = new QAction(t, &m);
        QObject::connect(a, &QAction::triggered, w, f), m.insertAction(before, a);
    };
    if (i->data(0, Kind) == KNet && organic(d) && d["state"] != "joining" && d["state"] != "out") {
        QAction *end = nullptr;
        for (auto *a : m.actions()) if (a->text() == T("Leave network…", "Sair da rede…")) end = a;
        if (!end) return;
        if (d["state"] == "member") {
            put(end, T("Invite friends…", "Convidar amigos…"), [=] { w->show_dialog(new InviteDialog(w->s, w, id)); });
            put(end, T("Who connects with me…", "Quem se conecta comigo…"), [=] { w->show_dialog(new ReachDialog(w->s, w, net_of(w->s, id), [w](const QString &c) { w->order(c); })); });
            put(end, T("Cancel sent invitations", "Cancelar convites enviados"), [=] { w->order("reinvite " + id), w->toast->say(T("Invitations sent before no longer work", "Os convites já enviados não valem mais")); });
            m.insertSeparator(end);
        }
        const bool last = d["organic"].toObject()["people"].toArray().isEmpty() && d["state"] == "member";
        put(end, T("Leave network…", "Sair da rede…"), [=] {
            w->show_dialog(new SureDialog(w, T("Leave network", "Sair da rede"), T("Leave ", "Sair de ") + nm + "?", last ? T("You are the last one, so it ends.", "Você é o último, então ela acaba.") : T("It goes on with the others. To come back you will need an invitation of any member.", "Ela continua com os outros. Para voltar, você vai precisar do convite de qualquer membro."), T("Leave", "Sair"), [=] {
                w->s->send("leave " + id, [=](const QString &e) {
                    if (e != "alone") { if (!e.isEmpty()) w->toast->say(problem(e), true); return; }
                    w->sure(T("Leave network", "Sair da rede"), T("Leave without a word?", "Sair sem avisar?"), T("Nobody of this network is connected to hear that you left. The others will go on seeing you in the list, and nobody can take you out of it. It is better to leave when one of them is online.",
                            "Ninguém desta rede está conectado para saber que você saiu. Os outros vão continuar vendo você na lista, e ninguém consegue tirar. É melhor sair quando um deles estiver online."), T("Leave anyway", "Sair mesmo assim"), "leave " + id + " now");
                });
            }));
        });
        m.removeAction(end);
    } else if (i->data(0, Kind) == KPeer && i->parent()) {
        const QJsonObject n = i->parent()->data(0, Data).toJsonObject(), o = n["organic"].toObject();
        if (!o["some"].toBool() || d["hint"] == "barred") return;
        bool far = false;
        for (const auto &x : o["people"].toArray()) far |= x.toObject()["id"] == id && x.toObject()["far"].toBool();
        m.addSeparator(), put(nullptr, far ? T("Allow in this network", "Permitir nesta rede") : T("Do not allow any more", "Não permitir mais"), [=] { w->order("organic let " + n["id"].toString() + " " + id + (far ? " 1" : " 0")); });
    }
}
