// SPDX-License-Identifier: GPL-3.0-or-later
// Enlace: Tor in the windows. A line in Settings, P2P, for friends who lost each other; the rest is in invite_ui.h.
// The service does it, with the tor of the system: see onion.h.
#pragma once

static QString tor_install() // what installs it here
{
    if (QFile::exists("/run/ostree-booted")) return "sudo rpm-ostree install tor";
    for (auto [program, order] : {std::pair{"dnf", "sudo dnf install tor"}, {"apt", "sudo apt install tor"}, {"pacman", "sudo pacman -S tor"}, {"zypper", "sudo zypper install tor"}})
        if (!QStandardPaths::findExecutable(program).isEmpty()) return order;
    return {};
}
static QString tor_missing()
{
    const QString how = tor_install();
    return T("This needs the program “tor” of your system, and it is not installed.", "Isto precisa do programa “tor” do seu sistema, e ele não está instalado.") + (how.isEmpty() ? QString() : T(" In a terminal: ", " Num terminal: ") + how);
}
static QString tor_opening(const QJsonObject &tor) // while it is not there yet
{
    if (tor["is"] == "failed") return T("Tor does not open in this network. Trying again in a moment.", "O Tor não abre nesta rede. Tentando de novo daqui a pouco.");
    return T("Opening Tor… %1%", "Abrindo o Tor… %1%").arg(tor["pct"].toInt());
}

class TorRow : public QWidget {
public:
    Service *s;
    Switch *on = new Switch;
    QLabel *says = label("", look::soft, .93);
    std::function<void()> grew; // the text below is there now, or not any more
    TorRow(Service *sv, std::function<void()> f) : s(sv), grew(f)
    {
        auto *in = new QVBoxLayout(this);
        auto *h = new QHBoxLayout;
        const QString t = T("Find friends again over Tor", "Reencontrar amigos pelo Tor");
        auto *l = label(t, look::text, 1, true);
        l->setWordWrap(false), h->setSpacing(5), h->addWidget(l), h->addWidget(new Hint(T("What is it for?", "Para que serve?"), why()), 0, Qt::AlignVCenter), h->addStretch(), h->addWidget(on, 0, Qt::AlignVCenter);
        in->setContentsMargins(0, 2, 0, 0), in->setSpacing(4), in->addLayout(h), in->addWidget(says), on->setAccessibleName(t), says->setTextInteractionFlags(Qt::TextSelectableByMouse);
        connect(on, &QAbstractButton::clicked, this, [this] { // a Switch waits for who decides
            s->send(now()["on"].toBool() ? "tor off" : "tor on", [this](const QString &e) { wrong = e.isEmpty() ? QString() : problem(e), fill(); });
        });
        connect(s, &Service::changed, this, &TorRow::fill);
        fill();
    }

private:
    QString wrong;
    QJsonObject now() const { return s->now["tor"].toObject(); }
    void fill()
    {
        const QJsonObject d = now();
        const QString is = d["is"].toString();
        const bool set = d["on"].toBool();
        if (d["have"].toBool()) wrong.clear();
        if (on->isChecked() != set) on->set(set);
        const QString m = !wrong.isEmpty() ? wrong : !set ? QString() : !d["have"].toBool() ? tor_missing()
            : is == "ready" ? T("Open now, to find who is missing. It ends by itself.", "Aberto agora, para achar quem está faltando. Fecha sozinho.")
            : is == "off" ? T("On. It opens only when a friend who has this on too is missing.", "Ligado. Só abre quando falta um amigo que também ligou.") : tor_opening(d);
        if (says->text() == m && says->isHidden() == m.isEmpty()) return;
        says->setText(m), says->setVisible(!m.isEmpty());
        if (window()->isVisible()) grew();
    }
    static QString why()
    {
        auto part = [](const QString &t, const QString &x) { return "<p style='margin:5px 3px'><b>" + t + "</b><br>" + x + "</p>"; };
        return "<table width='350'><tr><td>" +
            part(T("What it does", "O que faz"), T("When the address of both PCs changed, neither knows where the other is. With this on in both, they tell each other their new address inside Tor and then connect directly, as always. No open port or domain is needed.",
                 "Quando o endereço dos dois PCs mudou, nenhum sabe onde o outro está. Com isto ligado nos dois, eles contam o endereço novo um ao outro por dentro do Tor e depois se conectam direto, como sempre. Não precisa de porta aberta nem de domínio.")) +
            part(T("What it costs", "Quanto custa"), T("Nothing while nobody is missing. Otherwise some 50 MB of memory: during the first hour, and then two minutes in each quarter of an hour. Your traffic never goes over Tor.",
                 "Nada enquanto ninguém falta. Se falta, uns 50 MB de memória: durante a primeira hora e, depois, dois minutos a cada quinze. O seu tráfego nunca passa pelo Tor.")) +
            part(T("Who sees it", "Quem vê"), T("Only the two friends can find that place. Your Internet provider can see that this PC uses Tor. It needs the program “tor” of your system, and Enlace 1.8.0 on both sides.",
                 "Só os dois amigos conseguem achar esse lugar. O seu provedor de internet consegue ver que este PC usa o Tor. Precisa do programa “tor” do seu sistema e do Enlace 1.8.0 dos dois lados.")) + "</td></tr></table>";
    }
};
