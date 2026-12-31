// SPDX-License-Identifier: GPL-3.0-or-later
// Enlace: an invitation that is one text, and four words that open it. The first page of Invite friends, and what
// Join takes. The dialogs of Elo stay as they are and go on from there; the way with the code of the friend is one
// click away. The service has the tickets, see ticket.h, and never hears of the words, see lock.h.
#pragma once

static QString plain(const char *en, const char *por) { return QString::fromUtf8(pt ? por : en); } // here Elo is the one of the friend
static QString own_problem(const QString &e)
{
    if (e.startsWith("word ")) return T("Word ", "A palavra ") + e.mid(5) + T(" is not one of those that the program picks. See how it is written.", " não é das que o programa sorteia. Confira como ela foi escrita.");
    if (e == "words") return T("There are four words.", "São quatro palavras.");
    if (e == "wrong_words") return T("These words do not open this invitation. See if they are in the same order.", "Estas palavras não abrem este convite. Confira se estão na mesma ordem.");
    if (e == "late") return T("This invitation is over. Ask for another one.", "Este convite venceu. Peça outro.");
    if (e == "newer") return T("This invitation needs a newer Enlace.", "Este convite precisa de um Enlace mais novo.");
    if (e == "text") return T("This is not the whole invitation. Copy it again, from “enlace-” to the end.", "Isso não é o convite inteiro. Copie de novo, de “enlace-” até o fim.");
    if (e == "memory") return T("There is not enough free memory for this.", "Não há memória livre para isso.");
    if (e == "tickets") return T("This network has four open invitations already. Cancel one of them.", "Esta rede já tem quatro convites abertos. Cancele um deles.");
    return {};
}
// The words are the work of another process, that ends: see lock.h.
static void lock_run(QObject *who, const QStringList &args, const QString &in, std::function<void(const QString &, const QStringList &)> done)
{
    QString at = QCoreApplication::applicationDirPath() + "/elod";
    if (!QFileInfo(at).isExecutable()) at = QStandardPaths::findExecutable("elod");
    auto *p = new QProcess(who);
    QObject::connect(p, &QProcess::finished, who, [p, done] {
        const QStringList l = QString::fromUtf8(p->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
        p->deleteLater();
        if (l.isEmpty() || l[0].startsWith("err ")) done(l.isEmpty() ? QString("service") : l[0] == "err code" ? QString("text") : l[0].mid(4), {});
        else done({}, l);
    });
    QObject::connect(p, &QProcess::errorOccurred, who, [p, done](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) p->deleteLater(), done("service", {}); });
    p->start(at, args), p->write(in.toUtf8() + '\n'), p->closeWriteChannel();
}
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
    Pick *with = new Pick({plain("Enlace", "Enlace"), plain("Elo", "Elo")});
    Choice *who = new Choice, *time = new Choice;
    QLabel *note = label("", look::soft, .95), *how = label("", look::soft, .95), *four = label("", look::text, 1.25, true);
    QPushButton *make = button(T("Create invitation", "Criar convite"), true), *code = button(T("My friend sent me a code…", "Meu amigo me mandou um código…")),
        *copy, *copyWords = button(T("Copy words", "Copiar palavras")), *end = button(T("Cancel this invitation", "Cancelar este convite"));
    QLineEdit *text = CodeDialog::field(true);
    QVBoxLayout *lines = new QVBoxLayout;
    QString id;      // of the ticket on the screen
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
        row(T("Your friend has", "Seu amigo usa"), with), row(T("For", "Para"), who), row(T("Good for", "Vale por"), time);
        start->in->addSpacing(2), start->in->addWidget(note), start->in->addWidget(make);
        CodeDialog::head(open, T("Open invitations", "Convites abertos"), T("Who has the text can still ask to join.", "Quem tem o texto ainda pode pedir para entrar."));
        lines->setSpacing(6), open->in->addLayout(lines);
        CodeDialog::head(sent, T("1. Send this invitation", "1. Mande este convite"), T("Your friend presses Join and pastes it.", "Seu amigo clica em Entrar e cola."));
        copy = d->copier(sent, text, T("Copy invitation", "Copiar convite")), sent->in->addWidget(how), sent->in->addWidget(end);
        CodeDialog::head(spoken, T("2. Say these four words", "2. Diga estas quatro palavras"), T("In another way, as in a phone call. In the same conversation as the text they protect almost nothing.", "Por outro caminho, como uma ligação. Na mesma conversa do texto, elas quase não protegem."));
        four->setTextInteractionFlags(Qt::TextSelectableByMouse), spoken->in->addWidget(four), spoken->in->addWidget(copyWords);
        int at = 0;
        for (QWidget *c : QList<QWidget *>{start, sent, spoken, open}) d->v->insertWidget(at++, c);
        d->v->insertWidget(d->v->indexOf(d->one) + 1, code);
        connect(with->g, &QButtonGroup::idClicked, this, [this] { told(); });
        connect(who, &QComboBox::currentIndexChanged, this, [this](int i) { time->setCurrentIndex(i); });
        connect(make, &QPushButton::clicked, this, &OwnInvite::create);
        connect(code, &QPushButton::clicked, this, [this] { classic = !classic, d->msg->hide(), at_(), d->fit(); });
        connect(copyWords, &QPushButton::clicked, this, [this] { copy_text(four->text().simplified()), copyWords->setText(T("Copied", "Copiado")), QTimer::singleShot(1600, copyWords, [b = copyWords] { b->setText(T("Copy words", "Copiar palavras")); }); });
        connect(end, &QPushButton::clicked, this, [this] { stop(id); });
        connect(d->more, &QPushButton::clicked, this, [this] { if (!classic && !ticket(id).isEmpty()) d->mine->setText(text->text()), d->go(InviteDialog::Send); }); // for many: the same text
        connect(d->s, &Service::changed, this, &OwnInvite::fill);
        told(), fill();
    }
    bool elo() const { return with->g->checkedId() == 1; }
    void told()
    {
        note->setText(elo() ? plain("For the official Elo, and for Enlace too. Whoever has this text sees your IP address and the name of the network.", "Para o Elo oficial, e serve também para o Enlace. Quem tiver este texto vê o seu IP e o nome da rede.")
                            : T("Closed with four words: without them nobody reads your IP address in it. Your friend needs Enlace 1.4.0.", "Fechado com quatro palavras: sem elas, ninguém lê seu IP nele. Seu amigo precisa do Enlace 1.4.0."));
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
        show("ticket new " + d->id + " " + QString::number(minutes) + " " + QString::number(many | elo() << 1), elo(), QDateTime::currentSecsSinceEpoch() + minutes * 60, many);
    }
    // the text of a ticket, new or not. Closed again it has other words, and the ones of before go on opening the other text
    void show(const QString &order, bool plain_, qint64 until, bool many)
    {
        make->setEnabled(false);
        d->s->send(order, [this, w = QPointer<OwnInvite>(this), plain_, until, many](const QString &e) {
            if (!w) return;
            if (!e.isEmpty()) return make->setEnabled(true), explain(e);
            if (plain_) return ready(d->s->made, {}, until, many);
            lock_run(this, {"lock", pt ? "pt" : "en", QString::number(until)}, d->s->made, [this, until, many](const QString &e, const QStringList &l) {
                if (e.isEmpty() && l.size() == 2) return ready(l[0], l[1], until, many);
                make->setEnabled(true), explain(e), stop(id);
            });
        });
    }
    void ready(const QString &t, const QString &words, qint64 until, bool many)
    {
        make->setEnabled(true), d->msg->hide();
        text->setText(t), text->setCursorPosition(0), four->setText(QString(words).replace(' ', "   ")), spoken->setProperty("has", !words.isEmpty());
        how->setText((many ? T("For many people, for ", "Para várias pessoas, por ") : T("For one person, for ", "Para uma pessoa, por ")) + lasts(until) + ".");
        classic = false, d->mine->setText(t), d->go(InviteDialog::Send), at_(), d->fit(), copy->setFocus();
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
        end->setEnabled(!ticket(id).isEmpty());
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
            const bool many = k["many"].toBool(), plain_ = k["elo"].toBool();
            auto *w = new QWidget;
            auto *h = new QHBoxLayout(w);
            auto *a = button(T("Show", "Mostrar"), false, true), *b = button(T("Cancel", "Cancelar"), false, true);
            h->setContentsMargins(0, 0, 0, 0), h->setSpacing(6);
            h->addWidget(label((many ? T("Many people", "Várias pessoas") : T("One person", "Uma pessoa")) + (plain_ ? plain(", Elo", ", Elo") : QString()) + " · " + lasts(until)), 1), h->addWidget(a), h->addWidget(b), lines->addWidget(w);
            connect(a, &QPushButton::clicked, this, [=, this] { id = of, waiting = false, show("ticket text " + d->id + " " + of, plain_, until, many); });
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
        d->one->setVisible(first && classic), d->two->setVisible(d->step == InviteDialog::Send && classic);
        sent->setVisible(second), spoken->setVisible(second && spoken->property("has").toBool());
        if (d->step == InviteDialog::Send)
            retitle(d->three, second ? (spoken->property("has").toBool() ? "3. " : "2. ") + T("Wait here", "Espere aqui") : T("3. Wait for your friend here", "3. Espere seu amigo aqui"),
                    T("The request shows up by itself. If your friend gets a reply code, paste it here.", "O pedido aparece sozinho. Se aparecer um código de resposta para o seu amigo, cole aqui."));
        end->setEnabled(!ticket(id).isEmpty());
        if (first && !classic) make->setFocus();
    }
};
static void own_invite(InviteDialog *d) { d->own = new OwnInvite(d); }
static void own_invite_at(InviteDialog *d) { if (d->own) static_cast<OwnInvite *>(d->own)->at_(), d->fit(); }

// Join: what was copied is there already, and a closed text asks for its words.
class OwnJoin : public QObject {
public:
    JoinDialog *d;
    QLineEdit *words = new QLineEdit;
    QLabel *hint = label("", look::soft, .95);
    bool busy = false;
    explicit OwnJoin(JoinDialog *x) : QObject(x), d(x)
    {
        d->v->removeWidget(d->two), d->v->insertWidget(0, d->two);
        retitle(d->two, T("Paste the invitation", "Cole o convite"), T("The text that your friend sent, from “enlace-” or “elo-” to the end.", "O texto que seu amigo mandou, de “enlace-” ou “elo-” até o fim."));
        retitle(d->one, T("No invitation yet?", "Ainda não tem convite?"), T("If your friend asks for your code, send this one. It says nothing about you, and changes each time you open Elo.", "Se seu amigo pedir o seu código, mande este. Ele não diz nada sobre você e muda toda vez que você abre o Elo."));
        d->send->setProperty("main", false), d->inv->setPlaceholderText("enlace-…");
        words->setPlaceholderText(T("the four words", "as quatro palavras")), words->setAccessibleName(T("The four words", "As quatro palavras")), words->setMaxLength(200);
        d->two->in->insertWidget(d->two->in->indexOf(d->msg), hint), d->two->in->insertWidget(d->two->in->indexOf(d->msg), words);
        connect(d->inv, &QLineEdit::textChanged, this, &OwnJoin::fit), connect(words, &QLineEdit::textChanged, this, [this] { d->say({}, false), fit(); });
        connect(words, &QLineEdit::returnPressed, d->join, &QPushButton::click);
        d->installEventFilter(this), fit(), take();
        QTimer::singleShot(0, this, [this] { if (d->id.isEmpty()) (closed() ? words : d->inv)->setFocus(); });
    }
    bool closed() const { return d->inv->text().contains("enlace-", Qt::CaseInsensitive); }
    void fit()
    {
        const bool w = closed(), was = words->isVisibleTo(d->two);
        words->setVisible(w), hint->setVisible(!hint->text().isEmpty() && !d->inv->text().isEmpty());
        if (w) d->join->setEnabled(!busy && words->text().split(QRegularExpression("[^\\w]+", QRegularExpression::UseUnicodePropertiesOption), Qt::SkipEmptyParts).size() >= 4);
        if (w != was) d->fit(), w ? words->setFocus() : void();
    }
    // Only when this window opens, or comes to the front with nothing in it. Never the code of this PC, or a reply.
    void take()
    {
        static const QRegularExpression one("enlace-[a-z2-7]{100,}|elo-a[i-lu-x][a-z2-7]{100,}", QRegularExpression::CaseInsensitiveOption);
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
    bool unlock() // true: it needs a moment, and presses Continue again by itself
    {
        if (!closed()) return false;
        if (busy) return true;
        busy = true, fit();
        lock_run(this, {"unlock"}, d->inv->text().simplified() + "\n" + words->text().simplified(), [this](const QString &e, const QStringList &l) {
            busy = false, fit();
            if (!e.isEmpty()) return d->say(problem(e), true);
            hint->clear(), d->inv->setText(l[0]), d->join->click();
        });
        return true;
    }
};
static void own_join(JoinDialog *d) { d->own = new OwnJoin(d); }
static bool own_unlock(JoinDialog *d) { return d->own && static_cast<OwnJoin *>(d->own)->unlock(); }
