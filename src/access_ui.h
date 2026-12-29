// SPDX-License-Identifier: GPL-3.0-or-later
// What a friend, or everybody in a network, reaches on this PC. Included by
// window.cpp. The ports for everybody are in Settings; here are the ones that
// somebody has apart from them: see access.h.

// "25565 7777 - 7780; 80" as the service wants it: "25565,7777-7780,80"
static QString ports_of(QString t)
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
    return !end ? QString() : FriendDialog::lasting(qMax<qint64>(60, n + 59));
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

class AccessDialog : public QDialog {
public:
    Service *s;
    QString id;
    bool net; // of a network, not of a friend
    QLabel *title = label("", look::text, 1.25, true), *general = label("", look::soft, .93), *mine = label("", look::text, 1, true), *reach = label("", look::soft, .95), *msg = label("", look::trouble);
    Switch *all = new Switch;
    Pick *proto = new Pick({"TCP + UDP", "TCP", "UDP"});
    HowLong *time = new HowLong;
    QLineEdit *port = new QLineEdit;
    QListWidget *list = new QListWidget;
    QPushButton *add = button(T("Allow", "Liberar")), *del = button(T("Remove", "Remover"));
    AccessDialog(Service *sv, QWidget *p, const QString &who) : QDialog(p), s(sv), id(who), net(friend_of(sv, who).isEmpty())
    {
        setWindowTitle(T("Access to this PC", "Acesso a este PC"));
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(18, 18, 18, 18), v->setSpacing(12);
        auto *h = new QHBoxLayout;
        auto *l = new QVBoxLayout;
        if (!net) {
            auto *a = new Avatar(40);
            a->showPeer(s, friend_of(s, id)), h->addWidget(a);
            connect(s, &Service::photoReady, a, [this, a] { a->showPeer(s, friend_of(s, id)); });
        }
        l->setSpacing(1), l->addWidget(title), l->addWidget(reach), h->setSpacing(10), h->addLayout(l, 1), v->addLayout(h);
        auto *a = new Card, *b = new Card;
        auto *ah = new QHBoxLayout;
        auto *al = new QVBoxLayout;
        al->setSpacing(2), al->addLayout(asked(label(T("Use the general list", "Usar a lista geral"), look::text, 1, true), new Hint(T("What is this?", "O que é isto?"), rule_text()))), al->addWidget(general);
        ah->setSpacing(14), ah->addLayout(al, 1), ah->addWidget(all, 0, Qt::AlignVCenter), a->in->addLayout(ah), all->setAccessibleName(T("Use the general list", "Usar a lista geral"));
        auto *bh = asked(mine, new Hint(T("How is it used?", "Como se usa?"), how_text()));
        bh->addWidget(time), b->in->addLayout(bh);
        auto *ph = new QHBoxLayout, *lh = new QHBoxLayout;
        b->in->addWidget(proto);
        ph->setSpacing(8), ph->addWidget(port, 1), ph->addWidget(add), port->setPlaceholderText("25565, 7777-7780"), port->setMaxLength(300), b->in->addLayout(ph), b->in->addWidget(msg), msg->hide();
        lh->setSpacing(8), lh->addWidget(list, 1), lh->addWidget(del, 0, Qt::AlignTop), list->setFixedHeight(74), b->in->addLayout(lh);
        v->addWidget(a), v->addWidget(b), v->addStretch();
        connect(all, &QAbstractButton::clicked, this, [this] { go(QString("everybody ") + (all->isChecked() ? "0" : "1")); });
        auto typed = [this] {
            QString t = ports_of(port->text());
            port->setFocus();
            if (!t.isEmpty()) allow(QStringList{"both/", "tcp/", "udp/"}[proto->g->checkedId()] + t, [this] { port->clear(); });
        };
        connect(add, &QPushButton::clicked, this, typed), connect(port, &QLineEdit::returnPressed, this, typed);
        connect(port, &QLineEdit::textEdited, this, [this] { if (msg->isVisible()) msg->hide(), fit_to(this); });
        auto *key = new QAction(list);
        key->setShortcut(QKeySequence::Delete), key->setShortcutContext(Qt::WidgetShortcut), list->addAction(key);
        connect(key, &QAction::triggered, del, &QPushButton::click);
        connect(del, &QPushButton::clicked, this, [this] { if (auto *i = list->currentItem()) go("deny " + i->data(Qt::UserRole).toString().section('@', 0, 0)); });
        connect(list, &QListWidget::itemSelectionChanged, this, [this] { del->setEnabled(!list->selectedItems().isEmpty()); });
        connect(s, &Service::changed, this, &AccessDialog::fill);
        resize(400, 10), fill(), fit_to(this), setFocusPolicy(Qt::ClickFocus), setFocus();
    }
    static QHBoxLayout *asked(QLabel *t, Hint *why)
    {
        auto *h = new QHBoxLayout;
        t->setWordWrap(false), h->setSpacing(5), h->addWidget(t), h->addWidget(why, 0, Qt::AlignVCenter), h->addStretch();
        return h;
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
    QJsonObject now() const { return net ? net_of(s, id) : friend_of(s, id); }
    void allow(const QString &ports, std::function<void()> ok = {}) { go("allow " + ports + time->end(), ok); }
    void go(const QString &what, std::function<void()> ok = {})
    {
        s->send("access " + what + " " + id, [w = QPointer<AccessDialog>(this), ok](const QString &e) {
            if (!w) return;
            w->msg->setText(e.isEmpty() ? QString() : e == "full" ? T("16 lines at most for each one.", "No máximo 16 linhas para cada um.") : problem(e)), w->msg->setVisible(!e.isEmpty()), fit_to(w);
            if (e.isEmpty() && ok) ok();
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
        general->setText(open ? T("Protect this PC is off, so everything is open.", "Proteger este PC está desligado, então vale tudo.") : l.isEmpty() ? T("The one in Settings, Network. It is empty now.", "A de Configurações, Rede. Está vazia agora.") : T("Now it has ", "Agora ela tem ") + l + ".");
        // of a friend the service knows the sum; of a network it is these two
        QJsonObject r = o["reach"].toObject();
        bool every = net ? uses : r.isEmpty() || r["everybody"].toBool();
        QStringList has;
        for (const QJsonArray &x : {net ? own : r["ports"].toArray(), every ? s->now["allow"].toArray() : QJsonArray()}) if (QString t = port_names(x); !t.isEmpty()) has << t;
        reach->setText(every && open ? T("Reaches everything on this PC", "Alcança tudo neste PC") : has.isEmpty() ? T("Reaches no port on this PC", "Não alcança nenhuma porta deste PC") : T("Reaches ", "Alcança ") + has.join(", "));
        QStringList have;
        for (const auto &x : own) have << x.toString();
        if (have != list->property("have").toStringList() || !list->property("have").isValid()) {
            list->setProperty("have", have), list->clear();
            for (const QString &x : have) (new QListWidgetItem(shown(x), list))->setData(Qt::UserRole, x);
            del->setEnabled(false);
        }
        for (int i = 0; i < list->count(); i++) if (QString t = shown(have[i]); t != list->item(i)->text()) list->item(i)->setText(t);
        if (QString now = general->text() + reach->text(); now != property("text")) setProperty("text", now), isVisible() ? fit_to(this) : void();
    }
    static QString shown(const QString &x)
    {
        QString t = port_text(x), left = port_left(x);
        return left.isEmpty() ? t : t + "   ·   " + left;
    }
    // everybody with something of their own, to find them again
    static QList<QPair<QString, QString>> special(const Service *s)
    {
        QList<QPair<QString, QString>> l;
        for (const char *k : {"nets", "peers"}) for (const auto &x : s->now[k].toArray()) if (QJsonObject o = x.toObject(); o.contains("access")) l << qMakePair(o["id"].toString(), called(o));
        return l;
    }
};
