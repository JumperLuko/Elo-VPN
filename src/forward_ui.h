// SPDX-License-Identifier: GPL-3.0-or-later
// Ports of this PC that go on to another one, in Settings, Network. Included by window.cpp; the service does it, see forward.h.
#pragma once
#include <ifaddrs.h>
#include <net/if.h>
#include <arpa/inet.h>

// What answers on this PC, so that nobody has to know the numbers: a container, a server of a game, anything.
static QString dotted(quint32 a) { return QString("%1.%2.%3.%4").arg(a >> 24).arg(a >> 16 & 255).arg(a >> 8 & 255).arg(a & 255); }
struct Heard { QString ip, proto, program; int port; };
static QHash<QString, QString> programs() // socket: program. Only what this user may see
{
    QHash<QString, QString> l;
    for (const QString &p : QDir("/proc").entryList({"[0-9]*"}, QDir::Dirs)) {
        QString name;
        for (const QFileInfo &f : QDir("/proc/" + p + "/fd").entryInfoList(QDir::Files | QDir::System | QDir::NoDotAndDotDot)) {
            char to[64];
            const ssize_t n = readlink(QFile::encodeName(f.filePath()).constData(), to, sizeof to);
            if (n < 9 || n >= (ssize_t)sizeof to || memcmp(to, "socket:[", 8)) continue;
            if (name.isNull()) { QFile c("/proc/" + p + "/comm"); name = c.open(QIODevice::ReadOnly) ? QString::fromUtf8(c.readAll()).trimmed() : QString(""); }
            l[QString::fromLatin1(to + 8, n - 9)] = name;
        }
    }
    return l;
}
static QList<Heard> heard(const QStringList &not_these) // ADDRESS:PORT of Enlace itself
{
    QMap<QPair<int, QString>, Heard> all;
    const auto names = programs();
    for (const QString &file : {"tcp", "tcp6", "udp", "udp6"}) {
        QFile f("/proc/net/" + file);
        if (!f.open(QIODevice::ReadOnly)) continue;
        const auto lines = f.readAll().split('\n');
        for (int i = 1; i < lines.size(); i++) {
            const QStringList w = QString::fromLatin1(lines[i]).simplified().split(' ');
            const bool udp = file[0] == 'u', six = file.endsWith('6');
            if (w.size() < 10 || w[3] != (udp ? "07" : "0A")) continue;
            const QString a = w[1].section(':', 0, 0);
            const int port = w[1].section(':', 1).toInt(nullptr, 16);
            if (udp && port >= 32768) continue; // what a program opened to ask something
            if (six && a.count('0') != 32) continue;
            const quint32 ip = six ? 0 : ntohl(a.toUInt(nullptr, 16)); // as the kernel writes it
            const QString at = !ip || ip >> 24 == 127 ? QString("127.0.0.1") : dotted(ip);
            if (not_these.contains(at + ':' + QString::number(port))) continue;
            Heard &h = all[{port, at}];
            const QString proto = udp ? "udp" : "tcp";
            h.proto = h.proto.isEmpty() || h.proto == proto ? proto : QString("both"), h.ip = at, h.port = port;
            if (const QString n = names.value(w[9]); !n.isEmpty()) h.program = n;
        }
    }
    return all.values();
}
static QList<QPair<QString, QString>> houses() // the other networks of this PC: 192.168.0.0/24, wlp5s0
{
    QList<QPair<QString, QString>> l;
    struct ifaddrs *all = nullptr;
    if (getifaddrs(&all)) return l;
    for (auto *i = all; i; i = i->ifa_next) {
        if (!i->ifa_addr || !i->ifa_netmask || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) || i->ifa_flags & (IFF_LOOPBACK | IFF_POINTOPOINT)) continue;
        const QString n = i->ifa_name;
        if (n.startsWith("enlace") || n.startsWith("elo")) continue;
        const quint32 a = ntohl(reinterpret_cast<sockaddr_in *>(i->ifa_addr)->sin_addr.s_addr), m = ntohl(reinterpret_cast<sockaddr_in *>(i->ifa_netmask)->sin_addr.s_addr);
        const int bits = qPopulationCount(m);
        if (bits < 8 || bits > 30) continue;
        const QPair<QString, QString> x{dotted(a & m) + '/' + QString::number(bits), n};
        if (!l.contains(x)) l << x;
    }
    return freeifaddrs(all), l;
}

class ForwardDialog : public QDialog {
public:
    Service *s;
    QListWidget *list = new QListWidget;
    QPushButton *flip = button(""), *del = button(T("Remove", "Remover")), *add = button(T("Forward", "Repassar"), true);
    QLabel *more = label("", look::soft, .95), *msg = label("", look::trouble);
    Choice *who = new Choice, *to = new Choice;
    QLineEdit *address = new QLineEdit, *here = new QLineEdit, *there = new QLineEdit;
    QLabel *there_is = label(T("Port there", "Porta lá"), look::soft, .95);
    Pick *proto = new Pick({"TCP + UDP", "TCP", "UDP"});
    HowLong *time = new HowLong;
    ForwardDialog(Service *sv, QWidget *p) : QDialog(p), s(sv)
    {
        setWindowTitle(name());
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(18, 18, 18, 18), v->setSpacing(12);
        auto *a = new Card, *b = new Card;
        auto *side = new QVBoxLayout;
        auto *row = new QHBoxLayout;
        list->setFixedHeight(96), list->setAccessibleName(name()), side->setSpacing(6), side->addWidget(flip), side->addWidget(del), side->addStretch();
        row->setSpacing(8), row->addWidget(list, 1), row->addLayout(side), a->in->addLayout(row), a->in->addWidget(more), more->setTextInteractionFlags(Qt::TextSelectableByMouse);
        rules = a;
        b->in->addLayout(PortsCard::asked(label(T("New", "Novo"), look::text, 1, true), new Hint(T("How does it work?", "Como funciona?"), how())));
        auto *g = new QGridLayout;
        auto line = [&](int y, const QString &t, QWidget *w) { auto *l = label(t, look::soft, .95); l->setWordWrap(false), g->addWidget(l, y, 0), g->addWidget(w, y, 1, 1, 3), w->setAccessibleName(t); };
        g->setHorizontalSpacing(10), g->setVerticalSpacing(8), g->setColumnStretch(1, 1), g->setColumnStretch(3, 1);
        line(0, T("Who uses it", "Quem usa"), who), line(1, T("Goes to", "Vai para"), to), g->addWidget(address, 2, 1, 1, 3);
        auto *l = label(T("Port here", "Porta aqui"), look::soft, .95);
        l->setWordWrap(false), there_is->setWordWrap(false);
        g->addWidget(l, 3, 0), g->addWidget(here, 3, 1), g->addWidget(there_is, 3, 2), g->addWidget(there, 3, 3);
        address->setPlaceholderText("192.168.0.20"), address->setAccessibleName(T("Address of the PC", "Endereço do PC")), address->setMaxLength(40);
        here->setPlaceholderText("7777-7780"), here->setAccessibleName(l->text()), here->setMaxLength(20), there->setPlaceholderText(T("the same", "a mesma")), there->setAccessibleName(there_is->text()), there->setMaxLength(5);
        b->in->addLayout(g), b->in->addWidget(proto);
        auto *e = new QHBoxLayout;
        e->setSpacing(8), e->addWidget(time, 1), e->addWidget(add, 1), b->in->addLayout(e), b->in->addWidget(msg), msg->hide();
        v->addWidget(a), v->addWidget(b), v->addStretch();
        connect(to, &QComboBox::currentIndexChanged, this, [this] { chosen(); });
        connect(add, &QPushButton::clicked, this, [this] { go(); });
        for (auto *x : {address, here, there}) connect(x, &QLineEdit::returnPressed, this, [this] { go(); }), connect(x, &QLineEdit::textEdited, this, [this] { say({}); });
        connect(list, &QListWidget::itemSelectionChanged, this, [this] { about(); });
        connect(flip, &QPushButton::clicked, this, [this] { const QJsonObject r = rule(); order((r["on"].toBool() ? "off " : "on ") + QString::number(r["id"].toInt())); });
        connect(del, &QPushButton::clicked, this, [this] { if (const QJsonObject r = rule(); !r.isEmpty()) order("del " + QString::number(r["id"].toInt())); });
        connect(s, &Service::changed, this, &ForwardDialog::fill);
        who->setMinimumContentsLength(10), to->setMinimumContentsLength(10);
        resize(430, 10), places(), fill(), chosen(), fit_to(this), setFocusPolicy(Qt::ClickFocus), setFocus();
    }
    static QString name() { return T("Forward ports to another PC", "Repassar portas para outro PC"); }
    static QString state(const QJsonObject &r) // in words
    {
        const QString t = r["state"].toString();
        return t == "run" ? r["answers"].isBool() && !r["answers"].toBool() ? T("the other PC did not answer", "o outro PC não respondeu") : T("on", "ligado")
             : t == "wait" ? T("waiting for this network", "esperando esta rede") : t == "busy" ? T("another program uses this port", "outro programa usa esta porta")
             : t == "fail" ? T("did not start, trying again", "não iniciou, tentando de novo") : T("off", "desligado");
    }

private:
    Card *rules;
    static QString how()
    {
        auto part = [](const QString &t, const QString &x) { return "<p style='margin:5px 3px'><b>" + t + "</b><br>" + x + "</p>"; };
        return "<table width='350'><tr><td>" +
            part(T("What it does", "O que faz"), T("Who connects to the port of this PC gets to the other one. A friend reaches a device of your home, or your home reaches a friend, without Elo there.",
                 "Quem conecta na porta deste PC chega no outro. Um amigo alcança um aparelho da sua casa, ou a sua casa alcança um amigo, sem ter o Elo lá.")) +
            part(T("Who answers sees only this PC", "Quem responde só vê este PC"), T("The program there gets everybody as if they were you: blocking by address there blocks all of them. If it is the PC of a friend, tell them first.",
                 "O programa de lá recebe todos como se fossem você: bloquear por endereço lá bloqueia todos. Se for o PC de um amigo, avise antes.")) +
            part(T("Games", "Jogos"), T("It works where you write the address. A game that only looks for matches by itself does not find them through here.", "Funciona onde se escreve o endereço. Jogo que só procura partidas sozinho não as acha por aqui.")) +
            part(T("PCs without Elo", "PCs sem o Elo"), T("For a network of your home, the firewall of this PC may need the port open too.", "Para uma rede da sua casa, pode ser preciso abrir a porta no firewall deste PC também.")) + "</td></tr></table>";
    }
    QString friend_at(const QString &ip) const
    {
        for (const auto &x : s->now["peers"].toArray()) if (x.toObject()["ip"].toString() == ip) return called(x.toObject());
        return ip.startsWith("127.") ? T("this PC", "este PC") : ip;
    }
    QString from(const QJsonObject &r) const
    {
        const QString k = r["from"].toString(), id = r["who"].toString();
        if (k == "all") return T("All friends", "Todos os amigos");
        if (k == "card") return T("Network ", "Rede ") + id;
        for (const char *l : {"peers", "nets"}) for (const auto &x : s->now[l].toArray()) if (x.toObject()["id"].toString() == id) return called(x.toObject());
        return "?";
    }
    QJsonObject rule() const // the one that is selected
    {
        const auto l = list->selectedItems();
        if (!l.isEmpty()) for (const auto &x : s->now["forwards"].toArray()) if (x.toObject()["id"] == l[0]->data(Qt::UserRole).toInt()) return x.toObject();
        return {};
    }
    void places() // what can be chosen, as it is when this opens
    {
        who->addItem(T("All friends", "Todos os amigos"), "all"), to->addItem(T("Address of a PC…", "Endereço de um PC…"));
        for (const auto &x : s->now["peers"].toArray()) {
            const QJsonObject p = x.toObject();
            who->addItem(T("Friend: ", "Amigo: ") + called(p), p["id"]), to->addItem(T("Friend: ", "Amigo: ") + called(p), p["ip"]);
        }
        for (const auto &x : s->now["nets"].toArray()) if (const QJsonObject n = x.toObject(); n["state"] == "member") who->addItem(T("Network of friends: ", "Rede de amigos: ") + called(n), n["id"]);
        for (const auto &[net, card] : houses()) who->addItem(T("PCs without Elo: ", "PCs sem o Elo: ") + net + " (" + card + ")", net);
        QStringList ours;
        for (const auto &x : s->now["forwards"].toArray()) {
            const QJsonObject r = x.toObject();
            const QString l = r["ports"].toString().section('/', 1);
            for (int p = l.section('-', 0, 0).toInt(); p <= l.section('-', -1).toInt(); p++) ours << r["at"].toString() + ':' + QString::number(p);
        }
        for (const Heard &h : heard(ours)) to->addItem(T("Here: ", "Aqui: ") + (h.proto == "both" ? QString("TCP + UDP") : h.proto.toUpper()) + ' ' + QString::number(h.port) + (h.program.isEmpty() ? QString() : " (" + h.program + ")") , QStringList{h.ip, QString::number(h.port), h.proto});
    }
    void chosen()
    {
        const QStringList l = to->currentData().toStringList();
        const bool local = l.size() == 3;
        address->setVisible(!to->currentIndex()), there->setVisible(!local), there_is->setVisible(!local);
        if (local) proto->g->button(l[2] == "both" ? 0 : l[2] == "tcp" ? 1 : 2)->setChecked(true), here->setText(QString::number(l[1].toInt() < 1024 ? l[1].toInt() + 8000 : l[1].toInt() + 1));
        say({});
    }
    void say(const QString &t) { msg->setText(t), msg->setVisible(!t.isEmpty()), fit_to(this); }
    void order(const QString &what, std::function<void()> done = {})
    {
        s->send("forward " + what, [w = QPointer<ForwardDialog>(this), done](const QString &e) {
            if (!w) return;
            w->say(e.isEmpty() ? QString() : problem(e));
            if (e.isEmpty() && done) done();
        });
    }
    void go()
    {
        const QStringList l = to->currentData().toStringList();
        QString ports = here->text().remove(' ').replace(QChar(0x2013), '-'), ip, port = there->text().trimmed();
        if (l.size() == 3) ip = l[0], port = l[1];
        else if (to->currentIndex()) ip = to->currentData().toString();
        else ip = address->text().trimmed(), port = ip.contains(':') ? ip.section(':', 1) : port, ip = ip.section(':', 0, 0);
        if (ports.isEmpty() || ip.isEmpty()) return (ip.isEmpty() ? address : here)->setFocus();
        if (port.isEmpty()) port = ports.section('-', 0, 0);
        const QString first = "add " + QStringList{"both/", "tcp/", "udp/"}[proto->g->checkedId()] + ports + time->end() + ' ' + ip + ':' + port, last = ' ' + who->currentData().toString();
        auto made = [w = QPointer<ForwardDialog>(this)] { if (w) w->here->clear(), w->there->clear(), w->fresh = true, w->fill(); };
        if (!ip.startsWith("127.")) return order(first + last, made);
        auto *q = new SureDialog(this, name(), T("Forward a port of this PC?", "Repassar uma porta deste PC?"),
            T("It may be one that only this PC reaches, as a panel without a password. Who you chose will get in as if they were sitting here.", "Ela pode ser uma que só este PC alcança, como um painel sem senha. Quem você escolheu vai entrar como se estivesse sentado aqui."),
            T("Forward", "Repassar"), [this, first, last, made] { order(first + '!' + last, made); });
        q->setAttribute(Qt::WA_DeleteOnClose), q->setModal(true), q->open();
    }
    bool fresh = false; // one was just made: it is the one to look at
    void fill()
    {
        const QJsonArray all = s->now["forwards"].toArray();
        QStringList have;
        for (const auto &x : all) {
            const QJsonObject r = x.toObject();
            have << QString::number(r["id"].toInt());
        }
        const bool other = have != list->property("have").toStringList() || !list->property("have").isValid();
        if (other) {
            const int was = fresh && !have.isEmpty() ? have.last().toInt() : rule()["id"].toInt();
            list->setProperty("have", have), list->clear();
            for (const QString &x : have) (new QListWidgetItem(list))->setData(Qt::UserRole, x.toInt());
            for (int i = 0; i < list->count(); i++) if (have[i].toInt() == was || list->count() == 1) list->setCurrentRow(i);
            fresh = false;
        }
        for (int i = 0; i < list->count(); i++) {
            const QJsonObject r = all[i].toObject();
            const QString full = r["ports"].toString(), left = r["until"].toInteger() ? port_left("x@" + QString::number(r["until"].toInteger())) : QString();
            const QString t = port_text(full, " ") + "  →  " + friend_at(r["to"].toString()) + ':' + QString::number(r["port"].toInt()) + '\n' + from(r) + "  ·  " + state(r) + (left.isEmpty() ? QString() : "  ·  " + left);
            if (t != list->item(i)->text()) list->item(i)->setText(t), list->item(i)->setToolTip(t);
        }
        if (rules->isHidden() != all.isEmpty()) rules->setHidden(all.isEmpty()), fit_to(this);
        about();
    }
    void about()
    {
        const QJsonObject r = rule();
        QStringList by;
        for (const auto &x : r["by"].toArray()) by << friend_at(x.toObject()["ip"].toString()) + " (" + QString::number(x.toObject()["n"].toInt()) + ")";
        flip->setText(r["on"].toBool() ? T("Turn off", "Desligar") : T("Turn on", "Ligar")), flip->setEnabled(!r.isEmpty()), del->setEnabled(!r.isEmpty());
        const QString at = r["at"].toString();
        const QString t = r.isEmpty() ? T("Choose one to see who is using it.", "Escolha um para ver quem está usando.")
            : (at.isEmpty() ? QString() : T("Address for them: ", "Endereço para eles: ") + at + ':' + r["ports"].toString().section('/', 1) + '\n') + T("In use by: ", "Em uso por: ") + (by.isEmpty() ? T("nobody", "ninguém") : by.join(", "));
        if (t != more->text()) more->setText(t), isVisible() ? fit_to(this) : void();
    }
};

// In Settings, Network: one line of a card, and the window of it. Without a card of its own the page fits a small screen.
class ForwardCard : public QWidget {
public:
    QLabel *says = label(" ", look::soft, .93);
    QPushButton *open = button(T("Open…", "Abrir…"));
    ForwardCard(Service *s)
    {
        auto *h = new QHBoxLayout(this);
        auto *l = new QVBoxLayout;
        l->setSpacing(2), l->addWidget(label(ForwardDialog::name(), look::text, 1, true)), l->addWidget(says);
        h->setContentsMargins(0, 0, 0, 0), h->setSpacing(14), h->addLayout(l, 1), h->addWidget(open, 0, Qt::AlignVCenter);
        connect(open, &QPushButton::clicked, this, [this, s] { auto *q = new ForwardDialog(s, window()); q->setAttribute(Qt::WA_DeleteOnClose), q->setModal(true), q->open(); });
        auto fill = [this, s] {
            int on = 0, used = 0;
            const QJsonArray all = s->now["forwards"].toArray();
            for (const auto &x : all) on += x.toObject()["state"] == "run", used += !x.toObject()["by"].toArray().isEmpty();
            const QString t = all.isEmpty() ? T("None.", "Nenhuma.") : on ? QString::number(on) + T(" on, ", on == 1 ? " ligada, " : " ligadas, ") + QString::number(used) + T(" in use.", " em uso.") : T("All off.", "Todas desligadas.");
            if (t != says->text()) says->setText(t);
            open->setEnabled(s->now.contains("forwards"));
        };
        connect(s, &Service::changed, this, fill), fill();
    }
};
