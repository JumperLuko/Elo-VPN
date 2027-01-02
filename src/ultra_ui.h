// SPDX-License-Identifier: GPL-3.0-or-later
// Enlace: the mode Ultra in the windows, another profile where everything goes over Tor: see ultra.h. The row that
// turns it on in Settings, General, and a bar in the window of the networks for as long as it is on.
#pragma once
#include <unistd.h>

static QString ultra_name() { return T("Ultra private", "Ultra privativo"); }
// The service is another profile now. The conversations of the one before are in the memory of this program, so it
// begins again too, as the same process: the icon goes on knowing it.
class UltraGuard : public QObject {
public:
    int begun = 0;
    UltraGuard(Service *s, QWidget *w) : QObject(w)
    {
        connect(s, &Service::changed, this, [this, s, w] {
            if (!s->alive) return;
            const bool on = s->now["ultra"].toObject()["on"].toBool(), other = ultra_known && on != ultra_on;
            ultra_on = on, ultra_known = true;
            if (other) again(w);
        });
    }

private:
    void again(QWidget *w)
    {
        begun++;
#ifndef ELO_TEST
        QByteArray self = QCoreApplication::arguments().value(0).toLocal8Bit(), hidden = "--serve";
        char *args[] = {self.data(), w->isVisible() ? nullptr : hidden.data(), nullptr};
        execv("/proc/self/exe", args);
#endif
        QApplication::quit(); // the icon opens it again
    }
};

class UltraDialog : public QDialog {
public:
    Service *s;
    QLineEdit *name = new QLineEdit;
    QLabel *msg = label("", look::trouble);
    QPushButton *go = button(T("Turn on", "Ligar"), true);
    bool first;
    UltraDialog(Service *sv, QWidget *p) : QDialog(p), s(sv), first(!sv->now["ultra"].toObject()["had"].toBool())
    {
        setWindowTitle(ultra_name());
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(18, 18, 18, 18), v->setSpacing(14);
        auto *c = new Card;
        CodeDialog::head(c, T("Turn on Ultra private?", "Ligar o Ultra privativo?"), T("Everything goes inside Tor, and your friends do not see your IP address. If Tor stops, the connection stops: nothing goes another way.",
            "Tudo passa por dentro do Tor, e os seus amigos não veem o seu IP. Se o Tor parar, a conexão para: nada vai por outro caminho."));
        for (const QString &t : {
                 T("It is another profile, with its own name, photo and networks. The common networks stay off while it is on, and come back when you leave.", "É outro perfil, com nome, foto e redes próprias. As redes comuns ficam desligadas enquanto ele está ligado, e voltam quando você sai."),
                 T("It is much slower. Good for talking, small files and ports as the one of SSH. Calls, screen sharing and remote access stay off, and conversations are not saved.", "É bem mais lento. Bom para conversar, mandar arquivos pequenos e usar portas como a do SSH. Chamada, tela e acesso remoto ficam desligados, e as conversas não são salvas."),
                 T("Who you invite needs it on too. Your provider can see that this PC uses Tor, and nobody promises anonymity: your browser and other programs still go out as always.", "Quem você convidar também precisa ligar. O seu provedor vê que este PC usa o Tor, e isto não é promessa de anonimato: o navegador e os outros programas continuam saindo como sempre.")})
            c->in->addWidget(label("•  " + t, look::soft, .95));
        v->addWidget(c);
        auto *n = new Card;
        CodeDialog::head(n, T("Your name in there", "Seu nome lá dentro"), T("Not the one of every day: with it, people would know who you are.", "Não use o de sempre: com ele, saberiam quem você é."));
        name->setMaxLength(32), name->setAccessibleName(T("Your name in there", "Seu nome lá dentro")), n->in->addWidget(name), v->addWidget(n), n->setVisible(first);
        v->addWidget(msg), msg->hide();
        auto *h = new QHBoxLayout;
        auto *no = button(T("Cancel", "Cancelar"));
        h->addWidget(no, 1), h->addWidget(go, 1), h->setSpacing(8), v->addLayout(h);
        connect(no, &QPushButton::clicked, this, &QDialog::reject);
        connect(go, &QPushButton::clicked, this, &UltraDialog::on), connect(name, &QLineEdit::returnPressed, go, &QPushButton::click);
        connect(name, &QLineEdit::textChanged, this, &UltraDialog::able);
        if (!s->now["tor"].toObject()["have"].toBool()) say(tor_missing());
        able(), resize(400, 10), fit_to(this), first ? name->setFocus() : no->setFocus();
    }

private:
    void able() { go->setEnabled(s->now["tor"].toObject()["have"].toBool() && (!first || !name->text().trimmed().isEmpty())); }
    void say(const QString &t) { msg->setText(t), msg->setVisible(!t.isEmpty()), fit_to(this); }
    void on()
    {
        go->setEnabled(false);
        s->send("ultra on" + (first ? " " + name->text().simplified() : QString()), [w = QPointer<UltraDialog>(this)](const QString &e) {
            if (!w) return;
            if (e.isEmpty() || e == "service") return w->accept(); // it began again already
            w->say(problem(e)), w->able();
        });
    }
};
static void ultra_leave(Service *s, QWidget *w)
{
    auto *q = new SureDialog(w, ultra_name(), T("Go back to the common networks?", "Voltar às redes comuns?"),
        T("The friends of this mode stop reaching this PC. Its networks stay here for the next time, and what was said in it is not kept.", "Os amigos deste modo deixam de alcançar este PC. As redes dele ficam guardadas para a próxima vez, e o que foi dito nele não fica."),
        T("Go back", "Voltar"), [s] { s->send("ultra off", {}); });
    q->setAttribute(Qt::WA_DeleteOnClose), q->setModal(true), q->open();
}

// In Settings, General: in one line, as the page has to fit a small notebook
class UltraRow : public QWidget {
public:
    Switch *on = new Switch;
    UltraRow(Service *s)
    {
        auto *h = new QHBoxLayout(this);
        auto *l = label(ultra_name(), look::text, 1, true);
        l->setWordWrap(false), on->setAccessibleName(ultra_name()), h->setContentsMargins(0, 2, 0, 0), h->setSpacing(5), h->addWidget(l);
        h->addWidget(new Hint(T("What is it?", "O que é?"), "<table width='350'><tr><td>" + T("Another profile, with its own name, photo and networks, where everything goes inside Tor. Your friends do not see your IP address. It is slower, and has no calls and no screen. The common networks wait, and come back as they were.",
            "Outro perfil, com nome, foto e redes próprias, em que tudo passa por dentro do Tor. Os seus amigos não veem o seu IP. É mais lento, sem chamada e sem tela. As redes comuns esperam, e voltam como estavam.") + "</td></tr></table>"), 0, Qt::AlignVCenter);
        h->addStretch(), h->addWidget(on, 0, Qt::AlignVCenter);
        connect(on, &QAbstractButton::clicked, this, [this, s] { // a Switch waits for who decides
            if (on->isChecked()) return ultra_leave(s, window());
            auto *d = new UltraDialog(s, window());
            d->setAttribute(Qt::WA_DeleteOnClose), d->setModal(true), d->open();
        });
        auto fill = [this, s] { on->set(s->now["ultra"].toObject()["on"].toBool()), on->setEnabled(s->now.contains("ultra")); };
        connect(s, &Service::changed, this, fill), fill();
    }
};
// What does not go with it is not in Settings
static void ultra_settings(QWidget *settings, std::initializer_list<QWidget *> off)
{
    if (!ultra_on) return;
    for (QWidget *w : off) w->hide();
    for (QWidget *w : settings->findChildren<QWidget *>()) if (dynamic_cast<DomainCard *>(w) || dynamic_cast<PassRow *>(w) || dynamic_cast<PassButton *>(w) || dynamic_cast<PastRow *>(w)) w->hide();
}

// In the window of the networks: that it is on, how Tor goes, and the way out
class UltraBar : public QWidget {
public:
    QPushButton *b = button("", false, true);
    UltraBar(Service *s)
    {
        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(14, 0, 14, 6), h->addWidget(b), b->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred), b->setObjectName("sharing"), hide();
        b->setToolTip(T("Another profile, where everything goes inside Tor. Click to go back to the common networks.", "Outro perfil, em que tudo passa por dentro do Tor. Clique para voltar às redes comuns."));
        connect(b, &QAbstractButton::clicked, this, [this, s] { ultra_leave(s, window()); });
        connect(s, &Service::changed, this, [this, s] {
            const bool on = s->now["ultra"].toObject()["on"].toBool();
            setVisible(on);
            if (!on) return;
            const QJsonObject tor = s->now["tor"].toObject();
            const QString how = !tor["have"].toBool() ? T("“tor” is not installed", "falta o programa “tor”") : !s->now["on"].toBool() ? T("disconnected", "desconectado")
                : tor["is"] == "ready" ? T("all inside Tor", "tudo pelo Tor") : tor["is"] == "failed" ? T("Tor does not open", "o Tor não abre") : T("opening Tor… %1%", "abrindo o Tor… %1%").arg(tor["pct"].toInt());
            if (const QString t = ultra_name() + "  ·  " + how; t != b->text()) b->setText(t);
        });
    }
};
