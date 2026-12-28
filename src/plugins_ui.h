// SPDX-License-Identifier: GPL-3.0-or-later
//
// Plugins: extra functions that do not come with Elo. The tab of the settings
// first says what a plugin is and asks. Only after a yes it gets the catalog
// from the page of the project, and only a plugin that is turned on is
// downloaded. The catalog and the programs are signed by the key of the
// releases (see plugins/README.md). A plugin is a program of its own, kept
// apart by plugin_box.h, and speaks as plugins/kit/elo_plugin.h says.
// Included by window.cpp, after class Updater.
#include <condition_variable>
#include <mutex>
#include <thread>
#ifndef Q_OS_WIN
#include "plugin_box.h"
#include <poll.h>
#include <sys/wait.h>
#endif

// One plugin that runs. The one who holds it can let go at any time: the thread
// that listens to it also sees that it ends.
class PluginRun {
public:
    enum { Api = 1, Samples = VoiceAudio::Samples, Piece = 65536, Patience = 8 /* ms, of the 20 of each piece of voice */, Late = 50 };
private:
    struct Shared {
        std::mutex pen, lock;
        std::condition_variable came;
        std::function<void(const QString &)> said;
        int fd = -1;
        qint64 pid = 0;
        uint32_t answered = 0;
        int16_t voice[Samples];
        std::atomic<bool> over{false}, leaving{false};
#ifndef Q_OS_WIN
        bool read(void *p, size_t n)
        {
            int left = 10; // 2 seconds to end by itself
            for (char *b = static_cast<char *>(p); n;) {
                pollfd f{fd, POLLIN, 0};
                if (::poll(&f, 1, 200) == 0) {
                    if (leaving && !left--) ::kill(pid_t(pid), SIGKILL);
                    continue;
                }
                ssize_t k = ::recv(fd, b, n, 0);
                if (k < 0 && errno == EINTR) continue;
                if (k <= 0) return false;
                b += k, n -= size_t(k);
            }
            return true;
        }
        bool write(char kind, const void *body, size_t n, int how = 0)
        {
            QByteArray b(4, '\0');
            qToLittleEndian<quint32>(quint32(n) | quint32(uchar(kind)) << 24, b.data()), b.append(static_cast<const char *>(body), qsizetype(n));
            std::lock_guard<std::mutex> g(pen);
            if (over) return false;
            ssize_t k = ::send(fd, b.constData(), size_t(b.size()), MSG_NOSIGNAL | how);
            if (k > 0 && k < b.size()) over = true; // half a piece: nothing after it makes sense
            return k == b.size();
        }
#endif
    };
    std::shared_ptr<Shared> x = std::make_shared<Shared>();
    uint32_t number = 0;
    int missed = 0;
#ifndef Q_OS_WIN
    static void listen(std::shared_ptr<Shared> x)
    {
        QByteArray b;
        for (uchar h[4]; x->read(h, 4);) {
            const quint32 n = qFromLittleEndian<quint32>(h) & 0xffffff;
            if (n > Piece) break;
            b.resize(n);
            if (n && !x->read(b.data(), n)) break;
            if (h[3] == 'V' && n == 4 + sizeof x->voice) {
                std::lock_guard<std::mutex> g(x->lock);
                x->answered = qFromLittleEndian<quint32>(b.constData()), memcpy(x->voice, b.constData() + 4, sizeof x->voice), x->came.notify_all();
            } else if (h[3] == 'T' && x->said) x->said(QString::fromUtf8(b.left(400)).simplified());
        }
        x->over = true;
        if (x->said) x->said(x->leaving ? "bye" : "gone");
        for (int i = 0; ::waitpid(pid_t(x->pid), nullptr, WNOHANG) == 0; i++) {
            if (i == 100) ::kill(pid_t(x->pid), SIGKILL);
            ::usleep(10000);
        }
        std::lock_guard<std::mutex> g(x->pen);
        ::close(x->fd);
    }
#endif
public:
    PluginRun() = default;
    PluginRun(const PluginRun &) = delete;
    ~PluginRun()
    {
        x->leaving = true;
#ifndef Q_OS_WIN
        std::lock_guard<std::mutex> g(x->pen);
        if (x->pid && !x->over) ::shutdown(x->fd, SHUT_WR);
#endif
    }
    // Can this system keep a plugin apart from the rest?
    static bool can()
    {
#ifdef Q_OS_WIN
        return false; // later: in an AppContainer, as media_ui.h does with elo-media
#else
        return plugin_box::version() > 0;
#endif
    }
    // said hears each line, from another thread
    bool start(const QString &program, const QString &data, bool network, std::function<void(const QString &)> said)
    {
#ifdef Q_OS_WIN
        Q_UNUSED(program) Q_UNUSED(data) Q_UNUSED(network) Q_UNUSED(said)
        return false;
#else
        int s[2];
        if (!can() || ::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, s)) return false;
        const int theirs = ::fcntl(s[1], F_DUPFD_CLOEXEC, 3);
        const QByteArray file = QFile::encodeName(program), room = QFile::encodeName(data), home = "HOME=" + room;
        const char *args[] = {file.constData(), nullptr}, *env[] = {home.constData(), "PATH=/usr/bin:/bin", "LANG=C.UTF-8", nullptr};
        pid_t pid = theirs < 0 ? -1 : ::fork();
        if (!pid) {
            if (plugin_box::close_all(theirs) && plugin_box::files(file.constData(), room.constData(), network) && plugin_box::calls(network))
                ::execve(file.constData(), const_cast<char **>(args), const_cast<char **>(env));
            ::_exit(127);
        }
        if (theirs >= 0) ::close(theirs);
        ::close(s[1]);
        if (pid < 0) return ::close(s[0]), false;
        x->fd = s[0], x->pid = pid, x->said = std::move(said);
        std::thread(listen, x).detach();
        return true;
#endif
    }
    bool tell(const QString &line)
    {
#ifdef Q_OS_WIN
        Q_UNUSED(line)
        return false;
#else
        const QByteArray b = line.toUtf8();
        return x->write('T', b.constData(), size_t(b.size()));
#endif
    }
    bool over() const { return x->over; }
    // 20 ms of the microphone through the plugin. What does not come back in
    // time stays as it was; who is always late is left out.
    void voice(int16_t *pcm)
    {
#ifdef Q_OS_WIN
        Q_UNUSED(pcm)
#else
        if (x->over || missed >= Late) return;
        char b[4 + sizeof x->voice];
        qToLittleEndian<quint32>(++number, b), memcpy(b + 4, pcm, sizeof x->voice);
        const bool sent = x->write('V', b, sizeof b, MSG_DONTWAIT);
        std::unique_lock<std::mutex> g(x->lock);
        if (sent && x->came.wait_for(g, std::chrono::milliseconds(Patience), [&] { return x->answered == number; })) return missed = 0, void(memcpy(pcm, x->voice, sizeof x->voice));
        if (++missed < Late || !x->said) return;
        g.unlock(), x->said("trouble " + T("Too slow for this PC, so it was left out of this call.", "Lento demais para este PC, então ficou fora desta chamada."));
#endif
    }
};

// Those that hear the microphone, during a call.
struct Voices {
    std::mutex lock;
    std::vector<std::shared_ptr<PluginRun>> all;
    void through(int16_t *pcm)
    {
        std::lock_guard<std::mutex> g(lock);
        for (auto &p : all) p->voice(pcm);
    }
};

// Which plugins there are, which ones are here and which ones are on.
class Plugins : public QObject {
public:
    enum State { Idle, Asking, Listed, Unreachable, NotSigned, Old } state = Idle;
    QMap<QString, QJsonObject> listed, here; // by id: what the catalog says, and what was downloaded
    QStringList taken;                       // the catalog took them back
    QSet<QString> coming;                    // being downloaded
    QMap<QString, QString> notes, trouble;   // what each one says
    std::vector<std::pair<QPointer<QObject>, std::function<void()>>> hear;
    QDateTime when;

    static Plugins &all() { static auto *p = new Plugins; return *p; }
    static QSettings &file() { static QSettings f("elo", "plugins"); return f; }
    static bool accepted() { return file().value("accepted").toInt() >= Warning; }
    void accept(bool yes) { file().setValue("accepted", yes ? int(Warning) : 0), changed(); }
    bool on(const QString &id) const { return here.contains(id) && file().value(id + "/on").toBool(); }
    static QString text(const QJsonObject &o, const char *k) { return o[k].toObject()[pt ? "pt" : "en"].toString(); }
    static bool uses(const QJsonObject &o, const char *what) { return o["uses"].toArray().contains(QString(what)); }
    static QString platform()
    {
        const QString cpu = QSysInfo::buildCpuArchitecture();
#ifdef Q_OS_WIN
        return "windows-" + (cpu == "i386" ? QString("i686") : cpu);
#else
        return "linux-" + cpu;
#endif
    }
    static QString program(const QJsonObject &o)
    {
        return o["id"].toString() + "-" + o["version"].toString() + "-" + platform() + (platform().startsWith("windows") ? ".exe" : "");
    }
    static bool fits_here(const QJsonObject &o) { return PluginRun::can() && o["api"].toInt() <= PluginRun::Api && o["files"].toObject().contains(platform()); }
    static bool newer(const QJsonObject &a, const QJsonObject &b) { return QVersionNumber::fromString(a["version"].toString()) > QVersionNumber::fromString(b["version"].toString()); }
    bool update(const QString &id) const { return here.contains(id) && listed.contains(id) && fits_here(listed[id]) && newer(listed[id], here[id]); }

    QVariant value(const QString &id, const QJsonObject &s) const { return file().value(id + "/set/" + s["key"].toString(), s["default"].toVariant()); }
    void set(const QString &id, const QJsonObject &s, const QVariant &v)
    {
        file().setValue(id + "/set/" + s["key"].toString(), v);
        for (auto &[who, run] : calls) if (auto p = run.lock(); p && who.startsWith(id + "@")) p->tell(line(id, s));
        changed();
    }
    // The catalog. It is signed, and never older than the last one seen here.
    void ask(Updater *u)
    {
        if (state == Asking || !accepted() || !coming.isEmpty()) return;
        state = Asking, changed();
        const QString d = fresh("catalog");
        u->fetch(site(), d, {"SHA256SUMS", "SHA256SUMS.sig", "catalog.json"}, [this, u, d](bool ok) {
            if (!ok) return state = Unreachable, changed();
            u->run(Updater::elod(), {"verify", d + "/SHA256SUMS", d + "/SHA256SUMS.sig"}, [this, d](int code, const QString &) {
                QFile f(d + "/catalog.json");
                if (code || !Updater::matches(d, "catalog.json") || !f.open(QIODevice::ReadOnly) || f.size() > 2000000) return state = NotSigned, changed();
                const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
                const int number = o["number"].toInt();
                if (o["catalog"].toInt() != 1 || number < 1) return state = NotSigned, changed();
                if (number < file().value("number").toInt()) return state = Old, changed();
                file().setValue("number", number);
                static const QRegularExpression id("^[a-z][a-z0-9-]{1,31}$"), version("^\\d{1,4}\\.\\d{1,4}\\.\\d{1,4}$");
                listed.clear(), taken.clear();
                for (const auto &x : o["plugins"].toArray())
                    if (QJsonObject p = x.toObject(); id.match(p["id"].toString()).hasMatch() && version.match(p["version"].toString()).hasMatch()) listed[p["id"].toString()] = p;
                for (const auto &x : o["taken_back"].toArray()) taken << x.toString();
                for (const QString &t : taken) if (here.contains(t)) file().setValue(t + "/on", false);
                when = QDateTime::currentDateTime(), state = Listed, start(), changed();
            });
        });
    }
    void turn(Updater *u, const QString &id, bool yes)
    {
        if (yes && !here.contains(id)) return get(u, id);
        if (yes && taken.contains(id)) return;
        file().setValue(id + "/on", yes), notes.remove(id), trouble.remove(id), start(), changed();
    }
    // Downloads one that is in the catalog and turns it on
    void get(Updater *u, const QString &id)
    {
        if (coming.contains(id) || !listed.contains(id) || !fits_here(listed[id]) || taken.contains(id)) return;
        const QJsonObject o = listed[id];
        const QString name = program(o), d = scratch().filePath("catalog");
        coming << id, trouble.remove(id), changed();
        u->fetch(site(), d, {name}, [this, id, o, name, d](bool ok) {
            coming.remove(id);
            const QString to = root() + "/" + id;
            QFile f(d + "/" + name);
            // the list of now signed it, and it is the size that was said
            if (!ok) trouble[id] = T("The download did not finish. Try again in a moment.", "O download não terminou. Tente de novo daqui a pouco.");
            else if (!Updater::matches(d, name) || f.size() != o["files"].toObject()[platform()].toObject()["size"].toInt()) trouble[id] = T("What came is not what the project signed. Nothing was installed.", "O que veio não é o que o projeto assinou. Nada foi instalado.");
            else if (!keep(f, o, to)) trouble[id] = T("It could not be saved on this PC.", "Não deu para salvar neste PC.");
            else here[id] = read(to), file().setValue(id + "/on", true), start();
            f.remove(), changed();
        }, 300);
    }
    void remove(const QString &id)
    {
        file().remove(id), here.remove(id), notes.remove(id), trouble.remove(id);
        start(), QDir(root() + "/" + id).removeRecursively(), changed();
    }
    // Everything out, as if the tab had never been opened
    void forget()
    {
        for (const QString &id : here.keys()) remove(id);
        listed.clear(), state = Idle, accept(false);
    }
    // For a new call: what the microphone passes through, or nothing
    std::shared_ptr<Voices> call()
    {
        auto v = std::make_shared<Voices>();
        voices = v, start();
        return v;
    }
private:
    enum { Warning = 1 }; // one more when the warning changes, and everybody reads it again
    static QTemporaryDir &scratch() { static QTemporaryDir d; return d; }
    std::weak_ptr<Voices> voices;
    std::vector<std::pair<QString, std::weak_ptr<PluginRun>>> calls; // id@version; who holds them is the call

    Plugins() { for (const QFileInfo &f : QDir(root()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) if (QJsonObject o = read(f.filePath()); o["id"] == f.fileName()) here[f.fileName()] = o; }
    void changed() { for (auto &[who, f] : hear) if (who) f(); }
    static QString root() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/elo/plugins"; }
    static QString site()
    {
        if (QString t = qEnvironmentVariable("ELO_PLUGINS_URL"); !t.isEmpty()) return t; // tests; the signature is needed all the same
        return "https://raw.githubusercontent.com/Kxinha/Elo-VPN/plugins/"; // from here and from nowhere else
    }
    QString fresh(const QString &n)
    {
        const QString d = scratch().filePath(n);
        QDir(d).removeRecursively(), QDir().mkpath(d);
        return d;
    }
    static QJsonObject read(const QString &d)
    {
        QFile f(d + "/plugin.json");
        QJsonObject o = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.read(2000000)).object() : QJsonObject();
        return QFileInfo::exists(d + "/" + program(o)) ? o : QJsonObject();
    }
    static QByteArray sum(const QString &path)
    {
        QFile f(path);
        QCryptographicHash h(QCryptographicHash::Sha256);
        return f.open(QIODevice::ReadOnly) && h.addData(&f) ? h.result().toHex() : QByteArray();
    }
    static bool keep(QFile &f, QJsonObject o, const QString &to)
    {
        const QString old = read(to).isEmpty() ? QString() : program(read(to)), name = program(o);
        if (!QDir().mkpath(to + "/data")) return false;
        o["sum"] = QString::fromLatin1(sum(f.fileName()));
        QFile::remove(to + "/" + name);
        QSaveFile j(to + "/plugin.json");
        if (!f.copy(to + "/" + name) || !QFile::setPermissions(to + "/" + name, QFile::ReadOwner | QFile::ExeOwner)) return false;
        if (!j.open(QIODevice::WriteOnly) || j.write(QJsonDocument(o).toJson()) < 0 || !j.commit()) return false;
        if (!old.isEmpty() && old != name) QFile::remove(to + "/" + old);
        return true;
    }
    QString line(const QString &id, const QJsonObject &s) const
    {
        const QVariant v = value(id, s);
        return "set " + s["key"].toString() + " " + (s["type"] == "switch" ? QString(v.toBool() ? "1" : "0") : v.toString().simplified());
    }
    void heard(const QString &id, const QString &l)
    {
        if (l.startsWith("note ")) notes[id] = l.mid(5).left(120);
        else if (l.startsWith("trouble ")) trouble[id] = l.mid(8).left(200);
        else if (l == "gone") trouble[id] = T("It stopped by itself. It is tried again in the next call.", "Ele parou sozinho. O Elo tenta de novo na próxima chamada.");
        else return;
        changed();
    }
    // What should run, runs; the others end
    void start()
    {
        auto v = voices.lock();
        if (!v) return calls.clear();
        decltype(calls) now;
        std::vector<std::shared_ptr<PluginRun>> hold;
        for (auto it = here.cbegin(); it != here.cend(); ++it) {
            const QString id = it.key(), as = id + "@" + (*it)["version"].toString(), dir = root() + "/" + id, path = dir + "/" + program(*it);
            if (!on(id) || !accepted() || !uses(*it, "voice")) continue;
            auto was = std::find_if(calls.begin(), calls.end(), [&](const auto &p) { return p.first == as; });
            auto run = was == calls.end() ? nullptr : was->second.lock();
            if (!run) {
                notes.remove(id), trouble.remove(id), run = std::make_shared<PluginRun>();
                if (sum(path) != (*it)["sum"].toString().toLatin1()) trouble[id] = T("Its file changed on this PC, so it was not started. Remove it and turn it on again.", "O arquivo dele mudou neste PC, então ele não foi aberto. Remova e ligue de novo.");
                else if (!run->start(path, dir + "/data", uses(*it, "network"), [id](const QString &l) { QMetaObject::invokeMethod(&all(), [id, l] { all().heard(id, l); }, Qt::QueuedConnection); })) trouble[id] = T("It did not start.", "Ele não abriu.");
                if (trouble.contains(id)) continue;
                run->tell(QString("elo %1 %2 %3").arg(PluginRun::Api).arg(ELO_VERSION, pt ? "pt" : "en"));
                for (const auto &s : (*it)["settings"].toArray()) run->tell(line(id, s.toObject()));
                run->tell("go");
            }
            now.push_back({as, run}), hold.push_back(run);
        }
        calls.swap(now);
        std::lock_guard<std::mutex> g(v->lock);
        v->all.swap(hold);
    }
};
// What the microphone passes through in a call that starts now. It ends with the call.
static std::function<void(int16_t *)> plugins_voice()
{
    return [v = Plugins::all().call()](int16_t *pcm) { v->through(pcm); };
}

// ---------------------------------------------------------------- the tab
// The settings of one plugin, made from what its plugin.json says
class PluginDialog : public QDialog {
public:
    PluginDialog(const QString &id, QWidget *p) : QDialog(p)
    {
        const QJsonObject o = Plugins::all().here[id];
        setAttribute(Qt::WA_DeleteOnClose), setWindowTitle(Plugins::text(o, "name"));
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(18, 18, 18, 18), v->setSpacing(14);
        auto *c = new Card;
        for (const auto &x : o["settings"].toArray()) {
            const QJsonObject s = x.toObject();
            const QString type = s["type"].toString(), name = Plugins::text(s, "name"), about = Plugins::text(s, "about");
            const QVariant now = Plugins::all().value(id, s);
            auto put = [id, s](const QVariant &n) { Plugins::all().set(id, s, n); };
            auto *l = new QVBoxLayout;
            l->setSpacing(2), l->addWidget(label(name, look::text, 1, true));
            if (!about.isEmpty()) l->addWidget(label(about, look::soft, .93));
            if (c->in->count()) c->in->addSpacing(6);
            if (type == "switch") {
                auto *w = new Switch;
                auto *h = new QHBoxLayout;
                w->set(now.toBool()), w->setAccessibleName(name), h->setSpacing(14), h->addLayout(l, 1), h->addWidget(w, 0, Qt::AlignVCenter), c->in->addLayout(h);
                connect(w, &QAbstractButton::clicked, this, [w, put] { w->set(!w->isChecked()), put(w->isChecked()); });
                continue;
            }
            c->in->addLayout(l);
            if (type == "choice") {
                QStringList names, values;
                for (const auto &y : s["values"].toArray()) names << y.toObject()[pt ? "pt" : "en"].toString(), values << y.toObject()["value"].toString();
                const int at = qMax(0, int(values.indexOf(now.toString())));
                if (values.size() < 4 && !values.isEmpty()) {
                    auto *w = new Pick(names);
                    w->g->button(at)->setChecked(true), c->in->addWidget(w);
                    connect(w->g, &QButtonGroup::idClicked, this, [values, put](int i) { put(values[i]); });
                } else {
                    auto *w = new Choice;
                    w->addItems(names), w->setCurrentIndex(at), w->setAccessibleName(name), c->in->addWidget(w);
                    connect(w, &QComboBox::activated, this, [values, put](int i) { put(values[i]); });
                }
                continue;
            }
            auto *w = new QLineEdit(now.toString());
            w->setAccessibleName(name), w->setMaxLength(300), c->in->addWidget(w);
            if (s["secret"].toBool()) w->setEchoMode(QLineEdit::PasswordEchoOnEdit);
            if (type == "number") w->setValidator(new QIntValidator(s["min"].toInt(), s["max"].toInt(), w));
            connect(w, &QLineEdit::editingFinished, this, [w, put, type] { put(type == "number" ? QVariant(w->text().toInt()) : QVariant(w->text())); });
        }
        auto *done = button(T("Done", "Pronto"), true);
        v->addWidget(c), v->addWidget(done), connect(done, &QPushButton::clicked, this, &QDialog::accept);
        resize(340, 10), fit_to(this), done->setFocus();
    }
};
class PluginsPage : public QWidget {
public:
    Updater *u;
    QWidget *first = new QWidget, *shop = new QWidget;
    QPushButton *deny = button(T("Decline", "Recusar")), *accept = button(T("Accept", "Aceitar"), true), *again = button(T("Try again", "Tentar de novo"), false, true), *forget = button(T("Remove all", "Remover todos"), false, true);
    QLabel *line = label("", look::faint, .92);
    QScrollArea *roll = new QScrollArea;
    QWidget *list = nullptr;
    explicit PluginsPage(Updater *up) : u(up)
    {
        auto *v = new QVBoxLayout(this), *f = new QVBoxLayout(first), *s = new QVBoxLayout(shop);
        for (auto *l : {v, f, s}) l->setContentsMargins(0, 0, 0, 0), l->setSpacing(12);
        v->addWidget(first), v->addWidget(shop, 1);
        auto *c = new Card;
        c->in->addWidget(label(T("Before you go on", "Antes de continuar"), look::text, 1.08, true));
        for (const QString &t : {T("Plugins are extra functions that do not come with Elo. If you accept, Elo gets the list from the page of the project on GitHub, which then sees your IP address.",
                                   "Plugins são funções extras que não vêm no Elo. Se você aceitar, o Elo busca a lista na página do projeto no GitHub, que então vê o seu endereço IP."),
                                 T("Each plugin is a program that runs on this PC. Some work with your network, your microphone or the way you connect to friends.",
                                   "Cada plugin é um programa que roda neste PC. Alguns mexem com a sua rede, o seu microfone ou o jeito de você se conectar aos amigos."),
                                 T("Read what each one does, and turn on only what you need. All of them start turned off.", "Leia o que cada um faz e ligue só o que precisar. Todos começam desligados.")})
            c->in->addWidget(label(t, look::soft));
        auto *h = new QHBoxLayout, *foot = new QHBoxLayout;
        h->setSpacing(8), h->addWidget(deny, 1), h->addWidget(accept, 1);
        f->addWidget(c), f->addLayout(h), f->addStretch();
        roll->setWidgetResizable(true), roll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff), roll->setFocusPolicy(Qt::NoFocus), roll->viewport()->setAutoFillBackground(false), roll->setMinimumHeight(150);
        foot->setSpacing(8), foot->addWidget(line, 1), foot->addWidget(again), foot->addWidget(forget);
        s->addWidget(roll, 1), s->addLayout(foot);
        connect(accept, &QPushButton::clicked, this, [this] { Plugins::all().accept(true), Plugins::all().ask(u); });
        connect(deny, &QPushButton::clicked, this, [this] { for (QWidget *w = this; w; w = w->parentWidget()) if (auto *t = qobject_cast<QTabWidget *>(w)) return t->setCurrentIndex(0); });
        connect(again, &QPushButton::clicked, this, [this] { Plugins::all().ask(u); });
        connect(forget, &QPushButton::clicked, this, [this] {
            if (Plugins::all().here.isEmpty()) return Plugins::all().forget();
            (new SureDialog(this, "Plugins", T("Remove all the plugins?", "Remover todos os plugins?"), T("They and their settings leave this PC. Elo does not ask GitHub for the list any more, until you accept again.", "Eles e as configurações deles saem deste PC. O Elo não busca mais a lista no GitHub até você aceitar de novo."), T("Remove", "Remover"), [] { Plugins::all().forget(); }))->open();
        });
        auto &hear = Plugins::all().hear;
        hear.erase(std::remove_if(hear.begin(), hear.end(), [](const auto &x) { return !x.first; }), hear.end());
        hear.push_back({QPointer<QObject>(this), [this] { fill(); }}), fill();
    }
    // the tab was opened: only now, and only after a yes, somebody is asked
    void showEvent(QShowEvent *e) override
    {
        QWidget::showEvent(e);
        auto &p = Plugins::all();
        if (p.state != Plugins::Listed || p.when.secsTo(QDateTime::currentDateTime()) > 600) p.ask(u);
    }
    static QString uses(const QJsonObject &o)
    {
        QStringList l;
        if (Plugins::uses(o, "voice")) l << T("Hears your microphone in calls", "Ouve o seu microfone nas chamadas");
        if (Plugins::uses(o, "friends")) l << T("Sees who your friends are and helps to find them", "Vê quem são os seus amigos e ajuda a encontrá-los");
        l << (Plugins::uses(o, "network") ? T("Uses the Internet by itself, without access to your files", "Usa a internet por conta própria, sem acesso aos seus arquivos") : T("No Internet and no access to your files", "Sem internet e sem acesso aos seus arquivos"));
        return l.join(". ") + ".";
    }
    QWidget *row(const QString &id)
    {
        auto &p = Plugins::all();
        const bool have = p.here.contains(id), gone = p.taken.contains(id), wait = p.coming.contains(id);
        const QJsonObject o = have ? p.here[id] : p.listed[id];
        const QString name = Plugins::text(o, "name");
        const bool can = have ? !gone : Plugins::fits_here(o);
        auto *c = new Card;
        auto *h = new QHBoxLayout;
        auto *sw = new Switch;
        auto *t = label(name, look::text, 1, true);
        c->setObjectName(id), h->setSpacing(8), h->addWidget(t, 1);
        if (have && !o["settings"].toArray().isEmpty()) {
            auto *g = new Glyph(Glyph::Tune, T("Settings of ", "Configurações de ") + name);
            h->addWidget(g), connect(g, &QAbstractButton::clicked, this, [this, id] { (new PluginDialog(id, this))->open(); });
        }
        sw->set(p.on(id) || wait), sw->setEnabled(can && !wait), sw->setAccessibleName(name), h->addWidget(sw), c->in->addLayout(h);
        c->in->addWidget(label(Plugins::text(o, "about"), look::soft, .93));
        c->in->addWidget(label(uses(o) + " " + T("By ", "Por ") + o["author"].toString() + ", " + o["version"].toString() + ".", look::faint, .9));
        const QString bad = gone ? T("The project took this plugin back, so it was turned off. Remove it.", "O projeto retirou este plugin, então ele foi desligado. Remova.") : p.trouble.value(id);
        const QString says = wait ? T("Downloading…", "Baixando…") : !have && o["api"].toInt() > PluginRun::Api ? T("Needs a newer Elo.", "Precisa de um Elo mais novo.")
                             : !have && !can ? T("Not made for this system yet.", "Ainda não existe para este sistema.") : p.notes.value(id);
        if (!bad.isEmpty() || !says.isEmpty()) c->in->addWidget(label(bad.isEmpty() ? says : bad, bad.isEmpty() ? look::soft : look::trouble, .93));
        if (have) {
            auto *b = new QHBoxLayout;
            auto *del = button(T("Remove", "Remover"), false, true);
            b->setSpacing(8), b->addStretch();
            if (p.update(id)) {
                auto *up = button(T("Update to ", "Atualizar para ") + p.listed[id]["version"].toString(), true, true);
                up->setEnabled(!wait), b->addWidget(up), connect(up, &QPushButton::clicked, this, [this, id] { sure(id, Plugins::all().listed[id], [this, id] { Plugins::all().get(u, id); }); });
            }
            if (!p.on(id)) b->addWidget(del);
            else delete del, del = nullptr;
            if (del) connect(del, &QPushButton::clicked, this, [id] { QTimer::singleShot(0, &Plugins::all(), [id] { Plugins::all().remove(id); }); });
            if (b->count() > 1) c->in->addLayout(b);
            else delete b;
        }
        connect(sw, &QAbstractButton::clicked, this, [this, id, o, sw] {
            const bool yes = !sw->isChecked();
            auto go = [this, id, yes] { QTimer::singleShot(0, &Plugins::all(), [u = QPointer<Updater>(u), id, yes] { if (u) Plugins::all().turn(u, id, yes); }); };
            yes ? sure(id, o, go) : go();
        });
        return c;
    }
    // What works with the network or with the friends is said once more before it is on
    void sure(const QString &, const QJsonObject &o, std::function<void()> go)
    {
        if (!Plugins::uses(o, "network") && !Plugins::uses(o, "friends")) return go();
        (new SureDialog(this, "Plugins", T("Turn on ", "Ligar ") + Plugins::text(o, "name") + "?", Plugins::text(o, "about") + "\n\n" + uses(o), T("Turn on", "Ligar"), go))->open();
    }
    void fill()
    {
        auto &p = Plugins::all();
        const bool yes = Plugins::accepted(), stay = yes && list;
        first->setVisible(!yes), shop->setVisible(yes);
        if (!yes) return;
        const int at = stay ? roll->verticalScrollBar()->value() : 0;
        list = new QWidget;
        auto *v = new QVBoxLayout(list);
        v->setContentsMargins(0, 0, 0, 0), v->setSpacing(12);
        QStringList ids = p.here.keys();
        for (const QString &id : p.listed.keys()) if (!ids.contains(id)) ids << id;
        for (const QString &id : ids) v->addWidget(row(id));
        v->addStretch(), list->setAutoFillBackground(false), roll->setWidget(list), roll->verticalScrollBar()->setValue(at);
        const bool bad = p.state == Plugins::Unreachable || p.state == Plugins::NotSigned || p.state == Plugins::Old;
        tint(line, bad ? look::trouble : look::faint), again->setVisible(bad), forget->setVisible(!bad), forget->setText(p.here.isEmpty() ? T("Use no plugins", "Não usar plugins") : T("Remove all", "Remover todos"));
        line->setText(p.state == Plugins::Asking ? T("Getting the list from GitHub…", "Buscando a lista no GitHub…")
                      : p.state == Plugins::Unreachable ? T("GitHub did not answer.", "O GitHub não respondeu.")
                      : p.state == Plugins::NotSigned ? T("The list is not signed by the project, so it was not used. Try again in some minutes.", "A lista não está assinada pelo projeto, então não foi usada. Tente de novo em alguns minutos.")
                      : p.state == Plugins::Old ? T("The list is older than the last one, so it was not used.", "A lista é mais antiga que a última, então não foi usada.")
                      : p.state == Plugins::Listed ? (ids.isEmpty() ? T("There are no plugins yet.", "Ainda não há plugins.") : T("From the page of the project, signed", "Da página do projeto, com assinatura")) : QString());
    }
};
