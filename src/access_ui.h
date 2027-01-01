// SPDX-License-Identifier: GPL-3.0-or-later
// What a friend, or everybody in a network, reaches on this PC. Included by
// window.cpp. The ports for everybody are in Settings; here are the ones that
// somebody has apart from them: see access.h.

static QString ports_of(QString t) // as Settings::ports_of()
{
    static const QRegularExpression dash("\\s*[-\u2013]\\s*"), gap("[\\s,;]+");
    return t.replace(dash, "-").split(gap, Qt::SkipEmptyParts).join(',');
}
// "both/3389" as people read it: "TCP + UDP   3389". What comes after a @ is when it ends
static QString port_text(const QString &whole, const QString &gap = "   ")
{
    const QString rule = whole.section('@', 0, 0);
    return (rule.startsWith("both") ? QString("TCP + UDP") : rule.section('/', 0, 0).toUpper()) + gap + rule.section('/', 1);
}
static QString port_names(const QJsonArray &rules)
{
    QStringList l;
    for (const auto &r : rules) l << port_text(r.toString(), " ");
    return l.join(", ");
}

// "2 h 5 min": how long until a port ends; empty when it does not
static QString port_left(const QString &rule)
{
    qint64 end = rule.section('@', 1).toLongLong(), n = end - QDateTime::currentSecsSinceEpoch();
    return !end ? QString() : FriendDialog::lasting(qMax<qint64>(60, n + 59)).remove(QRegularExpression(" 0 (min|h)$"));
}
// For how long a port is given: the minutes are the data
class HowLong : public Choice {
public:
    HowLong()
    {
        const QPair<int, QString> all[] = {{0, T("No time limit", "Sem prazo")}, {60, T("1 hour", "1 hora")}, {240, T("4 hours", "4 horas")}, {1440, T("1 day", "1 dia")}, {10080, T("7 days", "7 dias")}};
        for (const auto &x : all) addItem(x.second, x.first);
        setMinimumContentsLength(10), setAccessibleName(T("For how long", "Por quanto tempo")), setToolTip(accessibleName());
    }
    QString end() const { return currentData().toInt() ? "@" + currentData().toString() : QString(); }
};

// Ports to give, or to ask for: the usual ones with a click, others by hand.
class PortsCard : public Card {
public:
    HowLong *time = new HowLong;
    Pick *proto = new Pick({"TCP + UDP", "TCP", "UDP"});
    QLineEdit *port = new QLineEdit;
    QPushButton *add;
    QLabel *msg = label("", look::trouble);
    PortsCard(QLabel *title, Hint *why, const QString &verb, std::function<void(QString)> go) : add(button(verb))
    {
        auto *h = asked(title, why), *ph = new QHBoxLayout;
        h->addWidget(time), in->addLayout(h);
        in->addWidget(proto);
        ph->setSpacing(8), ph->addWidget(port, 1), ph->addWidget(add), port->setPlaceholderText("25565, 7777-7780"), port->setMaxLength(300), in->addLayout(ph), in->addWidget(msg), msg->hide();
        auto typed = [this, go] {
            QString t = ports_of(port->text());
            port->setFocus();
            if (!t.isEmpty()) go(QStringList{"both/", "tcp/", "udp/"}[proto->g->checkedId()] + t + time->end());
        };
        connect(add, &QPushButton::clicked, this, typed), connect(port, &QLineEdit::returnPressed, this, typed);
        connect(port, &QLineEdit::textEdited, this, [this] { if (msg->isVisible()) say({}); });
    }
    void say(const QString &problem) { msg->setText(problem), msg->setVisible(!problem.isEmpty()), fit_to(window()); }
    static QHBoxLayout *asked(QLabel *t, Hint *why)
    {
        auto *h = new QHBoxLayout;
        t->setWordWrap(false), h->setSpacing(5), h->addWidget(t), h->addWidget(why, 0, Qt::AlignVCenter), h->addStretch();
        return h;
    }
};

class AccessDialog : public QDialog {
public:
    Service *s;
    QString id;
    bool net; // of a network, not of a friend
    QLabel *title = label("", look::text, 1.25, true), *general = label("", look::soft, .93), *mine = label("", look::text, 1, true), *reach = label("", look::soft, .95);
    Switch *all = new Switch;
    PortsCard *give, *ask = nullptr;
    QListWidget *list = new QListWidget;
    QPushButton *del = button(T("Remove", "Remover"), false, true);
    PassButton *pass; // passage_ui.h
    Pick *side = nullptr; // this PC, or the one of the friend
    QWidget *here = new QWidget, *there = nullptr;
    QLabel *his = nullptr, *state = nullptr;
    QPushButton *stop = button(T("Cancel", "Cancelar"), false, true);
    AccessDialog(Service *sv, QWidget *p, const QString &who) : QDialog(p), s(sv), id(who), net(friend_of(sv, who).isEmpty())
    {
        setWindowTitle(T("Ports", "Portas"));
        auto *v = new QVBoxLayout(this), *hv = new QVBoxLayout(here);
        v->setContentsMargins(18, 18, 18, 18), v->setSpacing(12), hv->setContentsMargins(0, 0, 0, 0), hv->setSpacing(12);
        auto *h = new QHBoxLayout;
        auto *l = new QVBoxLayout;
        if (!net) {
            auto *a = new Avatar(40);
            a->showPeer(s, friend_of(s, id)), h->addWidget(a);
            connect(s, &Service::photoReady, a, [this, a] { a->showPeer(s, friend_of(s, id)); });
        }
        reach->setTextInteractionFlags(Qt::TextSelectableByMouse), reach->setWordWrap(false), l->setSpacing(1), l->addWidget(title), l->addWidget(reach), h->setSpacing(10), h->addLayout(l, 1), v->addLayout(h);
        auto *a = new Card;
        auto *ah = new QHBoxLayout, *lh = new QHBoxLayout;
        auto *al = new QVBoxLayout;
        al->setSpacing(2), al->addLayout(PortsCard::asked(label(T("Use the general list", "Usar a lista geral"), look::text, 1, true), new Hint(T("What is this?", "O que é isto?"), rule_text()))), al->addWidget(general);
        ah->setSpacing(14), ah->addLayout(al, 1), ah->addWidget(all, 0, Qt::AlignVCenter), a->in->addLayout(ah), all->setAccessibleName(T("Use the general list", "Usar a lista geral"));
        give = new PortsCard(mine, new Hint(T("How is it used?", "Como se usa?"), how_text()), T("Allow", "Liberar"), [this](const QString &r) { go("allow " + r, give); });
        auto *sv_ = new QVBoxLayout;
        pass = new PassButton(s, list, id), sv_->setSpacing(6), sv_->addWidget(del), sv_->addWidget(pass), sv_->addStretch();
        lh->setSpacing(8), lh->addWidget(list, 1), lh->addLayout(sv_), list->setFixedHeight(74), give->in->addLayout(lh), s->send("passage look", [](const QString &) {});
        hv->addWidget(a), hv->addWidget(give), hv->addStretch();
        if (!net) other_side(v);
        v->addWidget(here), v->addStretch();
        connect(all, &QAbstractButton::clicked, this, [this] { go(QString("everybody ") + (all->isChecked() ? "0" : "1"), give); });
        auto *key = new QAction(list);
        key->setShortcut(QKeySequence::Delete), key->setShortcutContext(Qt::WidgetShortcut), list->addAction(key);
        connect(key, &QAction::triggered, del, &QPushButton::click);
        connect(del, &QPushButton::clicked, this, [this] { if (auto *i = list->currentItem()) go("deny " + i->data(Qt::UserRole).toString().section('@', 0, 0), give); });
        connect(list, &QListWidget::itemSelectionChanged, this, [this] { del->setEnabled(!list->selectedItems().isEmpty()); });
        connect(s, &Service::changed, this, &AccessDialog::fill);
        resize(400, 10), fill(), fit_to(this), setFocusPolicy(Qt::ClickFocus), setFocus();
    }
    // what this friend lets me reach, and a way to ask for more
    void other_side(QVBoxLayout *v)
    {
        there = new QWidget, his = label("", look::soft, .95), state = label("", look::soft, .95);
        auto *tv = new QVBoxLayout(there);
        auto *c = new Card;
        QString nm = called(friend_of(s, id));
        side = new Pick({T("This PC", "Este PC"), fontMetrics().elidedText(T("PC of ", "PC de ") + nm, Qt::ElideRight, 150).replace("&", "&&")});
        CodeDialog::head(c, T("Open for you there", "Liberado para você lá"), {}), delete c->in->takeAt(1)->widget(), c->in->addWidget(his), his->setTextInteractionFlags(Qt::TextSelectableByMouse);
        ask = new PortsCard(label(T("Ask for a port", "Pedir uma porta"), look::text, 1, true), new Hint(T("How is it used?", "Como se usa?"), ask_text()), T("Ask", "Pedir"), [this](const QString &r) { go("ask " + r, ask); });
        auto *sh = new QHBoxLayout;
        sh->setSpacing(8), sh->addWidget(state, 1), sh->addWidget(stop, 0, Qt::AlignTop), ask->in->addLayout(sh);
        connect(stop, &QPushButton::clicked, this, [this] { go("unask -", ask); });
        tv->setContentsMargins(0, 0, 0, 0), tv->setSpacing(12), tv->addWidget(c), tv->addWidget(ask), tv->addStretch(), there->hide();
        v->addWidget(side), v->addWidget(there);
        connect(side->g, &QButtonGroup::idClicked, this, [this](int i) { here->setVisible(!i), there->setVisible(i), fill(), fit_to(this); });
    }
    static QString part(const QString &t, const QString &s) { return "<p style='margin:5px 3px'><b>" + t + "</b><br>" + s + "</p>"; }
    QString rule_text() const
    {
        return "<table width='350'><tr><td>" +
            part(T("On", "Ligado"), T("The ports for everybody, in Settings, Network, are open here too.", "As portas para todos, em Configurações, Rede, valem aqui também.")) +
            part(T("Off", "Desligado"), T("Only the ports below get in, also when Protect this PC is off. The games on the network do not see this PC.", "Só entram as portas de baixo, mesmo com Proteger este PC desligado. Os jogos na rede não enxergam este PC.")) +
            (net ? part(T("Who is in two networks", "Quem está em duas redes"), T("has what both allow. To hold one person back, do it on the friend: that is stronger than the network.", "tem o que as duas liberam. Para segurar uma pessoa, faça isso no amigo: vale mais que a rede."))
                 : part(T("And the network?", "E a rede?"), T("What you choose for a friend is stronger than what the network has.", "O que você escolhe para um amigo vale mais que o da rede."))) +
            part(T("Always works", "Sempre funciona"), T("Chat, calls, files and ping.", "Conversa, chamadas, arquivos e ping.")) + "</td></tr></table>";
    }
    static QString how_text()
    {
        return "<table width='350'><tr><td>" + part(T("Two things are needed", "Precisa de duas coisas"), T("The port open here, and the program that answers on it, on in this PC. The program says which port is its own.", "A porta liberada aqui e o programa que responde nela ligado neste PC. O próprio programa diz qual é a porta dele.")) +
            part(T("Time limit", "Prazo"), T("Choose it before you press Allow. When it ends, the port closes by itself.", "Escolha antes de clicar em Liberar. Quando acaba, a porta fecha sozinha.")) +
            part(T("When you remove one", "Quando você remove uma"), T("Who is using it at that moment is cut off.", "Quem estiver usando naquela hora cai.")) + "</td></tr></table>";
    }
    static QString ask_text()
    {
        return "<table width='350'><tr><td>" +
            part(T("What happens", "O que acontece"), T("Your friend sees which ports you want and for how long, and says yes or no. Nothing opens by itself.", "Seu amigo vê quais portas você quer e por quanto tempo, e aceita ou não. Nada abre sozinho.")) +
            part(T("Then", "Depois"), T("Use the address of your friend in the program.", "Use o endereço do seu amigo no programa.")) + "</td></tr></table>";
    }
    QJsonObject now() const { return net ? net_of(s, id) : friend_of(s, id); }
    void go(const QString &what, PortsCard *from)
    {
        s->send("access " + what + " " + id, [w = QPointer<AccessDialog>(this), from, what](const QString &e) {
            if (!w) return;
            from->say(e.isEmpty() ? QString() : e == "full" ? from == w->ask ? T("8 at a time at most.", "No máximo 8 por vez.") : T("16 lines at most for each one.", "No máximo 16 linhas para cada um.") : problem(e));
            if (e.isEmpty()) from->port->clear();
            if (e.isEmpty() && what.startsWith("allow ")) pass_ask(w->s, w, what.mid(6), w->id);
        });
    }
    void fill()
    {
        QJsonObject o = now(), a = o["access"].toObject();
        if (o.isEmpty()) return s->alive ? reject() : void(); // no longer a friend, or in that network
        bool open = s->now["open"].toBool(), uses = a.isEmpty() || a["everybody"].toBool();
        QString nm = net ? o["name"].toString() : called(o), l = port_names(s->now["allow"].toArray());
        const QJsonArray own = a["ports"].toArray();
        title->setText(nm), mine->setText(mine->fontMetrics().elidedText(net ? T("Only for this network", "Só para esta rede") : T("Only for ", "Só para ") + nm, Qt::ElideRight, 170)), all->set(uses);
        // of a friend the service knows the sum; of a network it is these two
        QJsonObject r = o["reach"].toObject();
        bool every = net ? uses : r.isEmpty() || r["everybody"].toBool();
        general->setText(uses && !every ? T("No network with this friend uses it.", "Nenhuma rede com este amigo usa ela.") : open ? T("Protect this PC is off, so everything is open.", "Proteger este PC está desligado, então vale tudo.") : l.isEmpty() ? T("The one in Settings, Network. It is empty now.", "A de Configurações, Rede. Está vazia agora.") : T("Now it has ", "Agora ela tem ") + l + ".");
        QStringList has;
        for (const QJsonArray &x : {net ? own : r["ports"].toArray(), every ? s->now["allow"].toArray() : QJsonArray()}) if (QString t = port_names(x); !t.isEmpty()) has << t;
        QString full = side && side->g->checkedId() ? o["ip"].toString() /* to use what is open there */ : every && open ? T("Reaches everything on this PC", "Alcança tudo neste PC") : has.isEmpty() ? T("Reaches no port on this PC", "Não alcança nenhuma porta deste PC") : T("Reaches ", "Alcança ") + has.join(", ");
        reach->setText(reach->fontMetrics().elidedText(full, Qt::ElideRight, net ? 360 : 310)), reach->setToolTip(full);
        QStringList have;
        for (const auto &x : own) have << x.toString();
        if (have != list->property("have").toStringList() || !list->property("have").isValid()) {
            list->setProperty("have", have), list->clear();
            for (const QString &x : have) (new QListWidgetItem(shown(x), list))->setData(Qt::UserRole, x);
            del->setEnabled(false);
        }
        const QJsonArray on = a["passes"].toArray();
        pass->fill(on);
        for (int i = 0; i < list->count(); i++) if (QString t = shown(have[i]) + pass_note(s, have[i], on); t != list->item(i)->text()) list->item(i)->setText(t);
        if (!net) fill_there(o, nm);
        if (QString now = general->text() + reach->text() + (net ? QString() : his->text() + state->text()); now != property("text")) setProperty("text", now), isVisible() ? fit_to(this) : void();
    }
    void fill_there(const QJsonObject &o, const QString &nm)
    {
        bool up = o["up"].toBool(), knows = up && o["opens"].toBool();
        QJsonObject l = o["given"].toObject(), q = o["asked"].toObject();
        QStringList has;
        for (const auto &x : l["ports"].toArray()) has << shown(x.toString(), " ");
        QString lines = has.size() > 6 ? port_names(l["ports"].toArray()) : has.join("\n");
        his->setText(!up ? T("This friend is not connected now.", "Este amigo não está conectado agora.") : !knows ? T("The Elo of your friend is older and does not say it.", "O Elo do seu amigo é mais antigo e não diz isso.")
            : l.isEmpty() ? T("Asking…", "Perguntando…") : l["every"].toBool() ? T("Everything.", "Tudo.") : has.isEmpty() ? T("No port yet.", "Nenhuma porta ainda.") : lines);
        bool wait = !q.isEmpty() && !q["no"].toBool(), no = q["no"].toBool();
        state->setText(wait ? T("Asked for ", "Pedido: ") + port_names(q["ports"].toArray()) + T(". Waiting for ", ". Esperando ") + nm + "."
            : no ? nm + T(" said no. You can ask again in some minutes.", " recusou. Você pode pedir de novo em alguns minutos.") : T("Your friend gets a notice and decides.", "Seu amigo recebe um aviso e decide."));
        stop->setVisible(wait);
        for (QWidget *w : QList<QWidget *>{ask->port, ask->add, ask->proto, ask->time}) w->setEnabled(knows && !no);
    }
    // "TCP 8080 for 1 h": what a friend asks for, in the list of the window
    static QString wish(const QJsonObject &w)
    {
        int n = w["minutes"].toInt();
        return port_names(w["ports"].toArray()) + (n ? T(" for ", " por ") + (n % 1440 == 0 ? QString::number(n / 1440) + (n > 1440 ? T(" days", " dias") : T(" day", " dia")) : n % 60 == 0 ? QString::number(n / 60) + " h" : QString::number(n) + " min") : QString());
    }
    static QString shown(const QString &x, const QString &gap = "   ")
    {
        QString t = port_text(x, gap), left = port_left(x);
        return left.isEmpty() ? t : t + gap + "·" + gap + left;
    }
    // everybody with something of their own, to find them again
    static QList<QPair<QString, QString>> special(const Service *s)
    {
        QList<QPair<QString, QString>> l;
        for (const char *k : {"nets", "peers"}) for (const auto &x : s->now[k].toArray()) if (QJsonObject o = x.toObject(); o.contains("access")) l << qMakePair(o["id"].toString(), called(o));
        return l;
    }
};

// In Settings, Network: who has something of their own. Only there when somebody has.
class ApartCard : public Card {
public:
    QLabel *apart_who = label("", look::soft, .93);
    QPushButton *apart_see = button(T("See…", "Ver…"));
    ApartCard()
    {
        auto *h = new QHBoxLayout;
        auto *l = new QVBoxLayout;
        l->setSpacing(2), l->addWidget(label(T("With ports of their own", "Com portas próprias"), look::text, 1, true)), l->addWidget(apart_who);
        h->setSpacing(14), h->addLayout(l, 1), h->addWidget(apart_see, 0, Qt::AlignVCenter), in->addLayout(h), hide();
        connect(apart_see, &QPushButton::clicked, this, [this] {
            const auto own = AccessDialog::special(s);
            auto open = [this](const QString &id) { auto *q = new AccessDialog(s, window(), id); q->setAttribute(Qt::WA_DeleteOnClose), q->setModal(true), q->open(); };
            if (own.size() == 1) return open(own[0].first);
            QMenu m;
            m.setWindowFlag(Qt::FramelessWindowHint), m.setAttribute(Qt::WA_TranslucentBackground);
            for (const auto &x : own) connect(m.addAction(QString(x.second).replace("&", "&&") + "…"), &QAction::triggered, this, [open, id = x.first] { open(id); });
            m.exec(apart_see->mapToGlobal(QPoint(0, apart_see->height() + 4)));
        });
    }
    bool fill(Service *sv) // whether it changed
    {
        s = sv;
        QStringList who;
        for (const auto &x : AccessDialog::special(s)) who << x.second;
        QString t = who.join(", ");
        if (t == apart_who->text() && who.isEmpty() == isHidden()) return false;
        return apart_who->setText(t), setHidden(who.isEmpty()), true;
    }
private:
    Service *s = nullptr;
};

// The menu of a line of the list, made by Window::menu() as in Elo: here come
// the access and the block, beside what they belong to.
template <class W> static void access_menu(W *w, QMenu &m, QTreeWidgetItem *i)
{
    const QJsonObject d = i->data(0, Data).toJsonObject();
    const QString id = d["id"].toString();
    auto after = [&m](const QStringList &texts) -> QAction * { // what comes after the first of these; nothing = the end
        const auto l = m.actions();
        for (int k = 0; k + 1 < l.size(); k++) if (texts.contains(l[k]->text())) return l[k + 1];
        return nullptr;
    };
    auto put = [&](QAction *before, const QString &t, std::function<void()> f) {
        auto *a = new QAction(t, &m);
        QObject::connect(a, &QAction::triggered, w, f), m.insertAction(before, a);
        return a;
    };
    const QString ports = i->data(0, Kind) == KNet ? T("Ports for this network…", "Portas para esta rede…") : T("Ports for this friend…", "Portas para este amigo…");
    auto open = [=] { w->show_dialog(new AccessDialog(w->s, w, id)); };
    if (i->data(0, Kind) == KNet && d["state"] == "member")
        put(after({T("Turn on notices", "Ligar avisos"), T("Turn off notices", "Desligar avisos")}), ports, open);
    else if (i->data(0, Kind) == KPeer && d["hint"] == "barred")
        m.clear(), put(nullptr, T("Unblock", "Desbloquear"), [=] { w->order("access block 0 " + id); });
    else if (i->data(0, Kind) == KPeer) {
        auto *block = put(after({T("Properties…", "Propriedades…")}), T("Block…", "Bloquear…"), [=] {
            w->sure(T("Block", "Bloquear"), T("Block ", "Bloquear ") + called(d) + "?", T("On this PC only: no messages, calls, files, ping or ports, and this friend sees you as offline. The others in the network notice nothing. To undo it, right click the name in the list.",
                    "Só neste PC: sem mensagens, chamadas, arquivos, ping ou portas, e esse amigo vê você offline. Os outros da rede não percebem nada. Para desfazer, clique com o botão direito no nome na lista."), T("Block", "Bloquear"), "access block 1 " + id);
        });
        const auto l = m.actions();
        const auto at = l.indexOf(block);
        put(at > 0 && l[at - 1]->text() == T("Properties…", "Propriedades…") ? l[at - 1] : block, ports, open);
    }
    admins_menu(w, m, i), organic_menu(w, m, i);
}
