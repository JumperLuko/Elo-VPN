// SPDX-License-Identifier: GPL-3.0-or-later
// Enlace: an invitation that is one text, with a PIN when it is asked for. The first page of Invite friends, and what
// Join takes. The dialogs of Elo stay as they are and go on from there; the way with the code of the friend is one
// click away. The service has the tickets, and looks at the PIN: see ticket.h.
#pragma once

static QString own_problem(const QString &e)
{
    if (e == "pin") return T("The PIN has four digits.", "O PIN tem quatro números.");
    if (e == "pin_wrong") return T("This PIN is not right. Ask your friend for it, and try again.", "Este PIN não está certo. Confira com seu amigo e tente de novo.");
    if (e == "pin_shut") return T("The PIN was wrong too many times, and this invitation no longer works. Ask for another one.", "O PIN foi errado vezes demais, e este convite não vale mais. Peça outro.");
    if (e == "text") return T("This is not the whole invitation. Copy it again, from “enlace-” to the end.", "Isso não é o convite inteiro. Copie de novo, de “enlace-” até o fim.");
    if (e == "organic") return T("This network belongs to nobody: each member only leaves alone, and the name stays.", "Esta rede não tem dono: cada um só sai por conta própria, e o nome não muda.");
    if (e == "fwd_low") return T("Ports below 1024 belong to the system. Choose another one for this PC; there it can be any.", "Portas abaixo de 1024 são do sistema. Escolha outra para este PC; lá pode ser qualquer uma.");
    if (e == "fwd_full") return T("16 at a time at most. Remove one that is no longer needed.", "No máximo 16. Remova uma que não é mais necessária.");
    if (e == "fwd_many") return T("64 ports in a row at most.", "No máximo 64 portas seguidas.");
    if (e == "fwd_place") return T("This address cannot be used here.", "Este endereço não pode ser usado aqui.");
    if (e == "fwd_busy") return T("Another program uses this port on this PC. Choose another one: who connects uses the new number.", "Outro programa usa esta porta neste PC. Escolha outra: quem conecta usa o número novo.");
    if (e == "domain") return T("Write the whole name, as in ana.duckdns.org.", "Escreva o nome inteiro, como ana.duckdns.org.");
    if (e == "yours") return T("You let 32 people into this network already. Another member can invite.", "Você já colocou 32 pessoas nesta rede. Outro membro pode convidar.");
    if (e == "tor") return tor_missing();
    if (e == "ultra") return T("This is off in Ultra private: in there voice and picture come late, and nothing may go another way.", "Isto fica desligado no Ultra privativo: lá a voz e a imagem chegam atrasadas, e nada pode ir por outro caminho.");
    if (e == "ultra_only") return T("This invitation is of Ultra private. Turn that on in Settings, General, and paste it again.", "Este convite é do Ultra privativo. Ligue ele em Configurações, Geral, e cole de novo.");
    if (e == "ultra_plain") return T("This invitation is of the common networks. Go back to them to use it, or ask for one made in Ultra private.", "Este convite é das redes comuns. Volte para elas para usar, ou peça um feito no Ultra privativo.");
    if (e == "tickets") return T("This network has four open invitations already. Cancel one of them.", "Esta rede já tem quatro convites abertos. Cancele um deles.");
    return {};
}
static QString tor_missing(), tor_opening(const QJsonObject &); // onion_ui.h
static void retitle(Card *c, const QString &t, const QString &sub)
{
    const auto l = c->findChildren<QLabel *>(QString(), Qt::FindDirectChildrenOnly);
    if (l.size() > 1) l[0]->setText(t), l[1]->setText(sub);
}
static QString lasts(qint64 until)
{
    const qint64 m = qMax<qint64>(1, (until - QDateTime::currentSecsSinceEpoch() + 59) / 60);
    return m < 60 ? QString::number(m) + " min" : m < 48 * 60 ? QString::number((m + 30) / 60) + " h" : QString::number((m + 720) / 1440) + T(" days", " dias");
}

class OwnInvite : public QObject {
public:
    InviteDialog *d;
    Card *start = new Card, *sent = new Card, *spoken = new Card, *open = new Card;
    Switch *ask = new Switch, *hide = new Switch;
    Choice *who = new Choice, *time = new Choice;
    QLabel *note = label("", look::soft, .95), *how = label("", look::soft, .95), *pin = label("", look::text, 1.9, true);
    QPushButton *make = button(T("Create invitation", "Criar convite"), true), *code = button(T("My friend sent me a code…", "Meu amigo me mandou um código…")),
        *copy, *copyPin = button(T("Copy PIN", "Copiar PIN")), *end = button(T("Cancel this invitation", "Cancelar este convite"));
    QLineEdit *text = CodeDialog::field(true);
    QVBoxLayout *lines = new QVBoxLayout;
    QString id, about; // of the ticket on the screen
    QStringList had; // the ones before it was asked for
    QJsonArray seen;
    bool classic = false, waiting = false;
    explicit OwnInvite(InviteDialog *x) : QObject(x), d(x)
    {
        CodeDialog::head(start, T("Send an invitation", "Mande um convite"), T("One text, in any conversation. Who has it asks to join, and you say yes or no.", "Um texto só, por qualquer conversa. Quem tiver pede para entrar, e você aceita ou não."));
        auto row = [this](const QString &t, QWidget *w) {
            auto *h = new QHBoxLayout;
            h->setSpacing(10), h->addWidget(label(t, look::soft), 1), h->addWidget(w, 2), start->in->addLayout(h), w->setAccessibleName(t);
        };
        who->addItems({T("One person", "Uma pessoa"), T("Many people", "Várias pessoas")});
        for (int h : {1, 24, 24 * 7}) time->addItem(h == 1 ? T("1 hour", "1 hora") : h == 24 ? T("24 hours", "24 horas") : T("7 days", "7 dias"), h * 60);
        row(T("For", "Para"), who), row(T("Good for", "Vale por"), time);
        auto *h = new QHBoxLayout;
        h->addWidget(label(T("Ask for a PIN", "Pedir um PIN"), look::soft), 1), h->addWidget(ask, 0, Qt::AlignVCenter), start->in->addLayout(h), ask->setAccessibleName(T("Ask for a PIN", "Pedir um PIN"));
        h = new QHBoxLayout;
        h->addWidget(label(T("Hide my IP address (Tor)", "Esconder o meu IP (Tor)"), look::soft), 1), h->addWidget(hide, 0, Qt::AlignVCenter), start->in->addLayout(h), hide->setAccessibleName(T("Hide my IP address (Tor)", "Esconder o meu IP (Tor)"));
        if (ultra_on) hide->set(true), hide->hide(), h->itemAt(0)->widget()->hide(); // all of them go over Tor
        start->in->addSpacing(2), start->in->addWidget(note), start->in->addWidget(make);
        CodeDialog::head(open, T("Open invitations", "Convites abertos"), T("Who has the text can still ask to join.", "Quem tem o texto ainda pode pedir para entrar."));
        lines->setSpacing(6), open->in->addLayout(lines);
        CodeDialog::head(sent, T("1. Send this invitation", "1. Mande este convite"), T("Your friend presses Join and pastes it.", "Seu amigo clica em Entrar e cola."));
        copy = d->copier(sent, text, T("Copy invitation", "Copiar convite")), sent->in->addWidget(how), sent->in->addWidget(end);
        CodeDialog::head(spoken, T("2. Say this PIN", "2. Diga este PIN"), T("In another way than the text, as in a phone call. After some wrong ones the invitation stops working.", "Por outro caminho que não o do texto, como uma ligação. Depois de alguns erros, o convite deixa de valer."));
        pin->setTextInteractionFlags(Qt::TextSelectableByMouse), pin->setAlignment(Qt::AlignCenter), spoken->in->addWidget(pin), spoken->in->addWidget(copyPin);
        int at = 0;
        for (QWidget *c : QList<QWidget *>{start, sent, spoken, open}) d->v->insertWidget(at++, c);
        d->v->insertWidget(d->v->indexOf(d->one) + 1, code);
        connect(ask, &QAbstractButton::clicked, this, [this] { ask->set(!ask->isChecked()), told(); }); // a Switch waits for who decides
        connect(hide, &QAbstractButton::clicked, this, [this] {
            if (!hide->isChecked() && !d->s->now["tor"].toObject()["have"].toBool()) return explain("tor");
            d->msg->hide(), hide->set(!hide->isChecked()), told();
        });
        connect(who, &QComboBox::currentIndexChanged, this, [this](int i) { time->setCurrentIndex(i); });
        connect(make, &QPushButton::clicked, this, &OwnInvite::create);
        connect(code, &QPushButton::clicked, this, [this] { classic = !classic, d->msg->hide(), at_(), d->fit(); });
        connect(copyPin, &QPushButton::clicked, this, [this] { copy_text(pin->text().remove(' ')), copyPin->setText(T("Copied", "Copiado")), QTimer::singleShot(1600, copyPin, [b = copyPin] { b->setText(T("Copy PIN", "Copiar PIN")); }); });
        connect(end, &QPushButton::clicked, this, [this] { stop(id); });
        connect(d->more, &QPushButton::clicked, this, [this] { if (!classic && !ticket(id).isEmpty()) d->mine->setText(text->text()), d->go(InviteDialog::Send); }); // for many: the same text
        connect(d->s, &Service::changed, this, &OwnInvite::fill);
        if (organic(d->net(d->id))) d->still->setText(T("Your friend is in, and the two PCs did not connect yet. Keep Elo open on both.", "Seu amigo já está na rede, e os dois PCs ainda não se conectaram. Deixem o Elo aberto nos dois."));
        told(), fill();
    }
    void told()
    {
        if (ultra_on) note->setText((ask->isChecked() ? T("Only who knows its four digits can ask to join. ", "Só pede para entrar quem souber os quatro números. ") : QString()) + T("The text has no IP address. Your friend needs Ultra private on too, and the request can take a minute.", "O texto não leva o seu IP. Seu amigo também precisa ligar o Ultra privativo, e o pedido pode levar um minuto."));
        else if (hide->isChecked())
            note->setText((ask->isChecked() ? T("Only who knows its four digits can ask to join. ", "Só pede para entrar quem souber os quatro números. ") : QString()) + T("The text has no IP address. Only after you accept do the two PCs tell theirs, inside Tor, and connect directly. Your friend needs the program “tor” too, and the request can take a minute.",
                "O texto não leva o seu IP. Só depois que você aceita os dois PCs contam o deles, por dentro do Tor, e se conectam direto. Seu amigo também precisa do programa “tor”, e o pedido pode levar um minuto."));
        else note->setText(ask->isChecked() ? T("Only who knows its four digits can ask to join. The PIN does not hide your IP address, which is in the text.", "Só pede para entrar quem souber os quatro números. O PIN não esconde o seu IP, que vai no texto.")
                                       : T("Your IP address and the name of the network are in the text, so send it only to who will join.", "Seu IP e o nome da rede vão no texto, então mande só para quem vai entrar."));
        d->fit();
    }
    QJsonObject ticket(const QString &of) const
    {
        for (const auto &x : d->net(d->id)["tickets"].toArray()) if (x.toObject()["id"].toString() == of) return x.toObject();
        return {};
    }
    void explain(const QString &e) { d->msg->hide(), start->in->insertWidget(start->in->indexOf(make), d->msg), d->say(problem(e), true); }
    void create()
    {
        had.clear();
        for (const auto &x : d->net(d->id)["tickets"].toArray()) had << x.toObject()["id"].toString();
        id.clear(), waiting = true;
        const bool many = who->currentIndex() == 1;
        const int minutes = time->currentData().toInt();
        show("ticket new " + d->id + " " + QString::number(minutes) + " " + QString::number(many | ask->isChecked() << 1 | hide->isChecked() << 4), QDateTime::currentSecsSinceEpoch() + minutes * 60, many);
    }
    // the text of a ticket, new or not, and its PIN after it
    void show(const QString &order, qint64 until, bool many)
    {
        make->setEnabled(false);
        d->s->send(order, [this, w = QPointer<OwnInvite>(this), until, many](const QString &e) {
            if (!w) return;
            make->setEnabled(true);
            if (!e.isEmpty()) return explain(e);
            d->msg->hide(), text->setText(d->s->made.section(' ', 0, 0)), text->setCursorPosition(0);
            pin->setText(d->s->made.section(' ', 1, 1).split("", Qt::SkipEmptyParts).join("  ")), spoken->setProperty("has", !pin->text().isEmpty());
            how->setText((many ? T("For many people, for ", "Para várias pessoas, por ") : T("For one person, for ", "Para uma pessoa, por ")) + lasts(until) + "."), about = how->text(), tor();
            classic = false, d->mine->setText(text->text()), d->go(InviteDialog::Send), at_(), d->fit(), copy->setFocus();
        });
    }
    bool hidden() const { static const QRegularExpression x("^enlace-b[u-z23]"); return text->text().contains(x); }
    void tor() // it takes a moment to open. Until then a friend who asks waits
    {
        const QJsonObject now = d->s->now["tor"].toObject();
        const QString t = !hidden() ? about : about + " " + (now["is"] == "ready" ? T("Over Tor: keep this PC on.", "Pelo Tor: deixe este PC ligado.") : tor_opening(now));
        if (how->text() != t) how->setText(t), d->fit();
    }
    void stop(const QString &of)
    {
        if (!of.isEmpty()) d->s->send("ticket end " + d->id + " " + of, {});
        if (of == id) id.clear(), waiting = false, d->mine->clear(), d->go(InviteDialog::Code);
    }
    void fill()
    {
        const QJsonArray now = d->net(d->id)["tickets"].toArray();
        for (const auto &x : now) if (waiting && !had.contains(x.toObject()["id"].toString())) id = x.toObject()["id"].toString(), waiting = false;
        end->setEnabled(!ticket(id).isEmpty()), tor();
        if (now == seen) return;
        seen = now;
        while (auto *i = lines->takeAt(0)) {
            if (auto *w = i->widget()) w->hide(), w->deleteLater();
            delete i;
        }
        for (const auto &x : now) {
            const QJsonObject k = x.toObject();
            const QString of = k["id"].toString();
            const qint64 until = k["until"].toInteger();
            const bool many = k["many"].toBool(), shut = k["shut"].toBool();
            auto *w = new QWidget;
            auto *h = new QHBoxLayout(w);
            auto *a = button(T("Show", "Mostrar"), false, true), *b = button(T("Cancel", "Cancelar"), false, true);
            h->setContentsMargins(0, 0, 0, 0), h->setSpacing(6);
            h->addWidget(label((many ? T("Many people", "Várias pessoas") : T("One person", "Uma pessoa")) + (shut ? T(". Closed: too many wrong PINs", ". Fechado: PIN errado demais") : (k.contains("pin") ? QString(", PIN") : QString()) + (k["tor"].toBool() ? QString(", Tor") : QString()) + " · " + lasts(until))), 1), h->addWidget(a), h->addWidget(b), lines->addWidget(w), a->setVisible(!shut);
            connect(a, &QPushButton::clicked, this, [=, this] { id = of, waiting = false, show("ticket text " + d->id + " " + of, until, many); });
            connect(b, &QPushButton::clicked, this, [=, this] { stop(of); });
        }
        at_(), d->fit();
    }
    // which cards go with the page that Elo shows
    void at_()
    {
        const bool first = d->step == InviteDialog::Code, second = d->step == InviteDialog::Send && !classic;
        start->setVisible(first && !classic), open->setVisible(first && !classic && !seen.isEmpty()), code->setVisible(first);
        code->setText(classic ? T("Back", "Voltar") : T("My friend sent me a code…", "Meu amigo me mandou um código…"));
        code->setVisible(first && !ultra_on), d->one->setVisible(first && classic), d->two->setVisible(d->step == InviteDialog::Send && classic);
        sent->setVisible(second), spoken->setVisible(second && spoken->property("has").toBool());
        const bool none = second && hidden(); // over Tor there is no reply code
        for (auto *w : d->three->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) if (qobject_cast<QLineEdit *>(w) || qobject_cast<QPushButton *>(w)) w->setVisible(!none);
        if (d->step == InviteDialog::Send)
            retitle(d->three, second ? (spoken->property("has").toBool() ? "3. " : "2. ") + T("Wait here", "Espere aqui") : T("3. Wait for your friend here", "3. Espere seu amigo aqui"),
                    none ? T("The request shows up by itself, up to a minute after your friend pastes the text.", "O pedido aparece sozinho, até um minuto depois que seu amigo cola o texto.") : T("The request shows up by itself. If your friend gets a reply code, paste it here.", "O pedido aparece sozinho. Se aparecer um código de resposta para o seu amigo, cole aqui."));
        end->setEnabled(!ticket(id).isEmpty());
        if (first && !classic) make->setFocus();
    }
};
static void own_invite(InviteDialog *d) { d->own = new OwnInvite(d); }
static void own_invite_at(InviteDialog *d) { if (d->own) static_cast<OwnInvite *>(d->own)->at_(), d->fit(); }

// Join: what was copied is there already, and an invitation with a PIN asks for it.
class OwnJoin : public QObject {
public:
    JoinDialog *d;
    QLineEdit *pin = field(), *other = field();
    QLabel *hint = label("", look::soft, .95), *why = label("", look::trouble);
    Card *again = new Card;
    QPushButton *retry = button(T("Try again", "Tentar de novo"), true);
    QWidget *apart = new QWidget; // of an organic network: who this PC connects with
    Switch *some = new Switch;
    static QLineEdit *field()
    {
        auto *e = new QLineEdit;
        e->setMaxLength(4), e->setValidator(new QRegularExpressionValidator(QRegularExpression("[0-9]{4}"), e)), e->setInputMethodHints(Qt::ImhDigitsOnly);
        e->setPlaceholderText(T("the PIN, four digits", "o PIN, quatro números")), e->setAccessibleName("PIN");
        return e;
    }
    explicit OwnJoin(JoinDialog *x) : QObject(x), d(x)
    {
        d->v->removeWidget(d->two), d->v->insertWidget(0, d->two);
        retitle(d->two, T("Paste the invitation", "Cole o convite"), T("The text that your friend sent, from “enlace-” to the end.", "O texto que seu amigo mandou, de “enlace-” até o fim."));
        retitle(d->one, T("No invitation yet?", "Ainda não tem convite?"), T("If your friend asks for your code, send this one. It says nothing about you, and changes each time you open Elo.", "Se seu amigo pedir o seu código, mande este. Ele não diz nada sobre você e muda toda vez que você abre o Elo."));
        d->send->setProperty("main", false), ultra_on ? d->one->hide() : void(); // nobody is invited by a code in there
        d->two->in->insertWidget(d->two->in->indexOf(d->msg), hint), d->two->in->insertWidget(d->two->in->indexOf(d->msg), pin);
        auto *a = new QVBoxLayout(apart);
        a->setContentsMargins(0, 6, 0, 6), a->setSpacing(8);
        a->addWidget(label(T("This network is organic: any member lets others in, and nobody removes anybody. You will be in it with people that you may not know, and who connects with you knows your IP address.", "Esta rede é orgânica: qualquer membro coloca outros, e ninguém tira ninguém. Você vai estar com pessoas que talvez não conheça, e quem se conecta com você sabe o seu IP."), look::text, .95));
        a->addLayout(switch_row(some, only_text(), only_note())), d->two->in->insertWidget(d->two->in->indexOf(d->msg), apart), apart->hide();
        connect(some, &QAbstractButton::clicked, this, [this] { some->set(!some->isChecked()); });
        CodeDialog::head(again, T("The PIN", "O PIN"), T("Your friend has it next to the invitation.", "Seu amigo tem ele ao lado do convite."));
        for (QWidget *w : QList<QWidget *>{why, other, retry}) again->in->addWidget(w);
        d->v->insertWidget(d->v->indexOf(d->three), again), again->hide();
        connect(d->inv, &QLineEdit::textChanged, this, &OwnJoin::fit), connect(pin, &QLineEdit::textChanged, this, [this] { d->say({}, false), fit(); });
        connect(pin, &QLineEdit::returnPressed, d->join, &QPushButton::click), connect(other, &QLineEdit::returnPressed, retry, &QPushButton::click);
        connect(other, &QLineEdit::textChanged, this, [this] { retry->setEnabled(other->hasAcceptableInput()); });
        connect(retry, &QPushButton::clicked, this, [this] { d->s->send("ticket pin " + d->id + " " + other->text(), {}), other->clear(); });
        d->installEventFilter(this), fit(), take();
        QTimer::singleShot(0, this, [this] { if (d->id.isEmpty()) (closed() ? pin : d->inv)->setFocus(); });
    }
    // the first letters say what it is: src/ticket.h
    bool is(const char *what) const { return d->inv->text().contains(QRegularExpression(what, QRegularExpression::CaseInsensitiveOption)); }
    bool closed() const { return is("enlace-(a[m-p]|b[m-pwx23])"); }
    bool nobodys() const { return is("enlace-b[i-tvxz3]"); }
    void fit()
    {
        const bool w = closed(), was = pin->isVisibleTo(d->two), o = nobodys(), had = apart->isVisibleTo(d->two);
        pin->setVisible(w), hint->setVisible(!hint->text().isEmpty() && !d->inv->text().isEmpty());
        apart->setVisible(o), d->join->setEnabled(w ? pin->hasAcceptableInput() : is("enlace-"));
        if (w != was || o != had) d->fit(), w ? pin->setFocus() : void();
    }
    // Only when this window opens, or comes to the front with nothing in it. Never the code of this PC, or a reply.
    void take()
    {
        static const QRegularExpression one("enlace-(a[i-pu-x]|b[i-z23])[a-z2-7]{100,}", QRegularExpression::CaseInsensitiveOption);
        if (!d->id.isEmpty() || !d->inv->text().isEmpty()) return;
        const auto m = one.match(QGuiApplication::clipboard()->text().left(8000));
        if (!m.hasMatch()) return;
        hint->setText(T("This is what you had copied.", "É o que você tinha copiado.")), d->inv->setText(m.captured()), d->inv->setCursorPosition(0), fit(), d->fit();
    }
    bool eventFilter(QObject *, QEvent *e) override
    {
        if (e->type() == QEvent::WindowActivate) take();
        return false;
    }
    bool use() // what Continue does with an invitation that Elo does not know
    {
        if (!closed() && !nobodys()) return false;
        QSet<QString> had;
        for (const auto &x : d->s->now["nets"].toArray()) if (x.toObject()["state"] == "joining") had << x.toObject()["id"].toString();
        d->s->send((nobodys() ? QString("organic join ") + (some->isChecked() ? "1 " : "0 ") + (closed() ? pin->text() : QString("-")) : "ticket use " + pin->text()) + " " + d->inv->text().simplified().left(3000), [w = QPointer<JoinDialog>(d), had](const QString &e) {
            if (!w) return;
            if (!e.isEmpty()) return w->say(problem(e), true);
            w->before = had, w->waiting = true; // the next news has the network
        });
        return true;
    }
    // the page of who waits, as in Elo. There is no owner who accepts, and no confirmation code
    void wait(const QJsonObject &n)
    {
        const bool heard = n["heard"].toBool(), late = !heard && d->asked + d->since.elapsed() / 1000 >= HelpAfter;
        const QString t = T("Asking to join ", "Pedindo para entrar em ") + n["name"].toString(), h = heard ? T("Your request arrived. Now who invited you has to accept it.", "Seu pedido chegou. Agora quem convidou você precisa aceitar.")
                              : late ? T("Still trying.", "Ainda tentando.") : T("Looking for the PC of who invited you…", "Procurando o PC de quem convidou você…");
        d->put(d->rep, d->copy, n["code"].toString()), d->approval->hide();
        if (d->asking->text() == t && d->how->text() == h && d->four->isHidden() == !late) return;
        d->asking->setText(t), d->how->setText(h), d->four->setVisible(late), d->fit();
    }
    // The same over Tor. There is no code to send by hand: it would have no address
    void over_tor(const QJsonObject &n)
    {
        const QJsonObject tor = d->s->now["tor"].toObject();
        const QString t = T("Asking to join ", "Pedindo para entrar em ") + n["name"].toString(), h = n["heard"].toBool() ? T("Your request arrived. Now who invited you has to accept it.", "Seu pedido chegou. Agora quem convidou você precisa aceitar.")
                              : !tor["have"].toBool() ? tor_missing() : tor["is"] != "ready" ? tor_opening(tor) : T("Looking for the PC of who invited you over Tor. It can take a minute.", "Procurando pelo Tor o PC de quem convidou você. Pode levar um minuto.");
        if (d->asking->text() == t && d->how->text() == h && d->four->isHidden() && d->approval->isHidden()) return;
        d->asking->setText(t), d->how->setText(h), d->four->hide(), d->approval->hide(), d->fit();
    }
    bool stopped(const QJsonObject &n) // the other PC says that the PIN is wrong: this page, in place of the waiting
    {
        const QString p = n["pin"].toString();
        const bool was = again->isVisibleTo(d);
        if (p.isEmpty()) {
            if (was) again->hide(), d->three->show(), d->since.start(), d->asked = 0, d->fit();
            return n["tor"].toBool() ? (over_tor(n), true) : organic(n) && (wait(n), true);
        }
        const QString t = problem("pin_" + p);
        if (was && why->text() == t) return true;
        why->setText(t), other->setVisible(p == "wrong"), retry->setVisible(p == "wrong"), retry->setEnabled(other->hasAcceptableInput());
        d->three->hide(), d->four->hide(), d->approval->hide(), again->show(), d->fit(), other->setFocus();
        return true;
    }
};
static void own_join(JoinDialog *d) { d->own = new OwnJoin(d); }
static bool own_use(JoinDialog *d) { return d->own && static_cast<OwnJoin *>(d->own)->use(); }
static bool own_stopped(JoinDialog *d, const QJsonObject &n) { return d->own && static_cast<OwnJoin *>(d->own)->stopped(n); }
