// SPDX-License-Identifier: GPL-3.0-or-later
// Enlace: how friends find this PC again, in Settings, P2P: a name of the Internet, and Tor below it. The service does it, see domain.h.
#pragma once

class DomainCard : public Card {
public:
    Service *s;
    QLineEdit *name = new QLineEdit;
    QPushButton *act = button("");
    QLabel *says = label("", look::soft, .93);
    std::function<void()> grew; // the text below is there now, or not any more
    DomainCard(Service *sv, std::function<void()> f) : s(sv), grew(f)
    {
        auto *e = new QHBoxLayout; // in one line: the page has to fit a small notebook
        const QString t = T("Domain for friends to find this PC", "Domínio para os amigos acharem este PC");
        auto *l = label(T("Domain", "Domínio"), look::text, 1, true);
        l->setWordWrap(false);
        name->setPlaceholderText("ana.duckdns.org"), name->setMaxLength(300), name->setAccessibleName(t);
        e->setSpacing(5), e->addWidget(l), e->addWidget(new Hint(T("What is it for?", "Para que serve?"), why()), 0, Qt::AlignVCenter), e->addSpacing(4), e->addWidget(name, 1), e->addSpacing(3), e->addWidget(act), in->addLayout(e), in->addWidget(says);
        in->addWidget(new TorRow(sv, f)); // onion_ui.h: the other way to find each other again
        name->setText(now()["name"].toString());
        connect(name, &QLineEdit::textChanged, this, [this] { wrong.clear(), fill(); });
        connect(name, &QLineEdit::returnPressed, this, [this] { if (act->isEnabled() && clean(name->text()) != now()["name"].toString()) go(); });
        connect(act, &QPushButton::clicked, this, &DomainCard::go);
        connect(s, &Service::changed, this, &DomainCard::fill);
        if (!name->text().isEmpty()) s->send("domain check", [](const QString &) {});
        fill();
    }
    // what people have at hand is often the address of the page
    static QString clean(QString t)
    {
        t = t.trimmed().toLower(), t.remove(QRegularExpression("^[a-z]+://")), t.remove(QRegularExpression("[/:?#].*$"));
        return t;
    }

private:
    QString wrong;
    QJsonObject now() const { return s->now["domain"].toObject(); }
    void go()
    {
        const QString t = clean(name->text()), had = now()["name"].toString();
        const bool off = t.isEmpty() || t == had;
        s->send(off ? QString("domain off") : "domain set " + t, [this, off, t](const QString &e) {
            wrong = e.isEmpty() ? QString() : problem(e);
            if (e.isEmpty()) name->setText(off ? QString() : t);
            fill();
        });
    }
    void fill()
    {
        const QJsonObject d = now();
        const QString had = d["name"].toString(), t = clean(name->text()), is = d["is"].toString(), door = s->now["router"].toObject()["door"].toString();
        const bool shut = door != "open" && door != "public" && !s->now["v6"].toBool();
        act->setText(!had.isEmpty() && (t == had || t.isEmpty()) ? T("Remove", "Tirar") : T("Save", "Salvar")), act->setEnabled(!t.isEmpty() || !had.isEmpty());
        const QString m = !wrong.isEmpty() ? wrong : had.isEmpty() || t != had ? QString()
            : is == "asking" ? T("Asking for it…", "Consultando…")
            : is == "none" ? T("It gives no address of the Internet. See whether it is written right.", "Ele não dá nenhum endereço da internet. Confira se está escrito certo.")
            : is == "other" ? T("It says %1, which is not this PC. Whatever keeps it up to date may be late, or off.", "Ele aponta para %1, que não é este PC. O que atualiza o domínio pode estar atrasado ou desligado.").arg(d["ip"].toString())
            : shut ? T("It says the address of this PC. Your router did not open a port, so some friends may still not get in by it.", "Ele aponta para este PC. O seu roteador não abriu uma porta, então alguns amigos podem não conseguir entrar por ele.")
                   : T("Right: it says the address of this PC.", "Certo: ele aponta para este PC.");
        if (says->text() == m && says->isHidden() == m.isEmpty()) return;
        says->setText(m), says->setVisible(!m.isEmpty());
        if (window()->isVisible()) grew();
    }
    static QString why()
    {
        auto part = [](const QString &t, const QString &x) { return "<p style='margin:5px 3px'><b>" + t + "</b><br>" + x + "</p>"; };
        return "<table width='350'><tr><td>" +
            part(T("What it does", "O que faz"), T("When you and a friend are away and both addresses change, neither knows where the other is. With a domain on one side, the other one asks for it and connects. It is only for friends who connected with you before.",
                 "Quando você e um amigo ficam fora e os dois endereços mudam, nenhum sabe onde o outro está. Com um domínio de um lado, o outro o consulta e conecta. Só serve para amigos que já se conectaram com você.")) +
            part(T("What it needs", "Do que precisa"), T("A domain that already follows your address, of DuckDNS or any other: your router or a program updates it, not Elo. Also a port open in the router, or IPv6. The friend needs Enlace 1.6.0.",
                 "Um domínio que já acompanha o seu endereço, do DuckDNS ou de qualquer outro: quem o atualiza é o roteador ou um programa, não o Elo. Também uma porta aberta no roteador, ou IPv6. O amigo precisa do Enlace 1.6.0.")) +
            part(T("Who sees it", "Quem vê"), T("Your friends. Whoever has the domain can see your IP address at any time, also after leaving the network. In an organic network it only goes to who invited you, who you let in and who you allowed.",
                 "Os seus amigos. Quem tem o domínio consegue ver o seu IP a qualquer hora, mesmo depois de sair da rede. Numa rede orgânica ele só vai para quem convidou você, quem você colocou e quem você permitiu.")) + "</td></tr></table>";
    }
};
