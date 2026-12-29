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
#include <sys/eventfd.h>
#include <sys/wait.h>
#endif

// One plugin that runs. The one who holds it can let go at any time: the thread
// that listens to it also sees that it ends.
class PluginRun {
public:
    enum { Api = 3 /* 1: voice; 2: friends; 3: pages and ports */, Samples = VoiceAudio::Samples, Piece = 65536, Patience = 8 /* ms, of the 20 of each piece of voice */, Late = 50 };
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
            for (char *b = static_cast<char *>(p); n;) {
                pollfd f{fd, POLLIN, 0};
                if (leaving || over) return false;
                if (::poll(&f, 1, 200) == 0) continue;
                ssize_t k = ::recv(fd, b, n, 0);
                if (k < 0 && errno == EINTR) continue;
                if (k <= 0) return false;
                b += k, n -= size_t(k);
            }
            return true;
        }
        bool write(char kind, const void *body, size_t n)
        {
            QByteArray b(4, '\0');
            qToLittleEndian<quint32>(quint32(n) | quint32(uchar(kind)) << 24, b.data()), b.append(static_cast<const char *>(body), qsizetype(n));
            std::lock_guard<std::mutex> g(pen);
            if (over) return false;
            ssize_t k = ::send(fd, b.constData(), size_t(b.size()), MSG_NOSIGNAL | MSG_DONTWAIT);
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
        char b[Piece];
        QElapsedTimer period;
        period.start();
        int messages = 0;
        for (uchar h[4]; !x->over && !x->leaving && x->read(h, 4);) {
            const quint32 n = qFromLittleEndian<quint32>(h) & 0xffffff;
            if (n > Piece) break;
            if (n && !x->read(b, n)) break;
            if (h[3] == 'V' && n == 4 + sizeof x->voice) {
                std::lock_guard<std::mutex> g(x->lock);
                x->answered = qFromLittleEndian<quint32>(b), memcpy(x->voice, b + 4, sizeof x->voice), x->came.notify_all();
            } else if (h[3] == 'T' && x->said) {
                // A plugin cannot queue unlimited UI updates while processing audio.
                if (period.elapsed() >= 1000) period.restart(), messages = 0;
                if (messages < 8) ++messages, x->said(QString::fromUtf8(b, qMin(int(n), 400)).simplified());
            }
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
        if (x->pid && !x->over) ::shutdown(x->fd, SHUT_RDWR);
#endif
    }
    // Can this system keep a plugin apart from the rest?
    static bool can()
    {
#ifdef Q_OS_WIN
        return false; // later: in an AppContainer, as media_ui.h does with elo-media
#else
        static const bool enabled = plugin_box::available();
        return enabled;
#endif
    }
#ifndef Q_OS_WIN
    static bool launch(const QString &program, const QString &data, bool network, int &fd, qint64 &child)
    {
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
        return fd = s[0], child = pid, true;
    }
#endif
    // said hears each line, from another thread
    bool start(const QString &program, const QString &data, bool network, std::function<void(const QString &)> said)
    {
#ifdef Q_OS_WIN
        Q_UNUSED(program) Q_UNUSED(data) Q_UNUSED(network) Q_UNUSED(said)
        return false;
#else
        if (!launch(program, data, network, x->fd, x->pid)) return false;
        x->said = std::move(said);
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
    void voice(int16_t *pcm, std::chrono::steady_clock::time_point deadline)
    {
#ifdef Q_OS_WIN
        Q_UNUSED(pcm) Q_UNUSED(deadline)
#else
        if (x->over || missed >= Late) return;
        char b[4 + sizeof x->voice];
        qToLittleEndian<quint32>(++number, b), memcpy(b + 4, pcm, sizeof x->voice);
        const bool sent = x->write('V', b, sizeof b);
        std::unique_lock<std::mutex> g(x->lock);
        if (sent && x->came.wait_until(g, deadline, [&] { return x->answered == number; })) return missed = 0, void(memcpy(pcm, x->voice, sizeof x->voice));
        if (++missed < Late || !x->said) return;
        g.unlock(), x->said("trouble " + T("Too slow for this PC, so it was left out of this call.", "Lento demais para este PC, então ficou fora desta chamada."));
#endif
    }
};

#include "plugin_link.h"

// Those that hear the microphone, during a call.
struct Voices {
    std::mutex lock;
    std::vector<std::shared_ptr<PluginRun>> all;
    void through(int16_t *pcm)
    {
        std::lock_guard<std::mutex> g(lock);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(PluginRun::Patience);
        for (auto &p : all) {
            if (std::chrono::steady_clock::now() >= deadline) break;
            p->voice(pcm, deadline);
        }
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
    struct Notice { QString id, who, text; };
    QList<Notice> notices;                   // of plugins, about a friend; until the person looks
    QString lent;                            // the ports that the service was asked to open
    std::vector<std::pair<QPointer<QObject>, std::function<void()>>> hear;

    static Plugins &all() { static auto *p = new Plugins; return *p; }
    static QSettings &file() { static QSettings f("elo", "plugins"); return f; }
    static bool accepted() { return file().value("accepted").toInt() >= Warning; }
    void accept() { file().setValue("accepted", int(Warning)); }
    static bool developer() { return accepted() && file().value("developer", false).toBool(); }
    static bool added(const QJsonObject &o) { return o["from"] == "file"; }
    // A dot is never valid in a catalog ID. Keep local files and settings separate.
    static QString key(const QJsonObject &o) { return (added(o) ? "local." : "") + o["id"].toString(); }
    void setDeveloper(bool yes)
    {
        if (!accepted()) return;
        file().setValue("developer", yes);
        if (!yes) {
            for (auto it = here.cbegin(); it != here.cend(); ++it)
                if (added(*it)) file().setValue(it.key() + "/on", false), notes.remove(it.key()), trouble.remove(it.key());
            start();
        }
        changed();
    }
    // Whether plugins may talk to friends. Off, none of that kind runs, and
    // nobody is told anything.
    static bool channel() { return accepted() && file().value("channel", false).toBool(); }
    void setChannel(bool yes)
    {
        if (accepted()) file().setValue("channel", yes), start(), changed();
    }
    // The friends that a plugin is connected to now
    QStringList with(const QString &id) const
    {
        QStringList l;
        if (auto m = meetings.find(id); m != meetings.end()) for (const QString &who : m->second.with) l << called(friend_of(service, who));
        return l.sort(Qt::CaseInsensitive), l;
    }
    Service *from() const { return service; }
    bool waits() const { return channel() && std::any_of(here.keyValueBegin(), here.keyValueEnd(), [this](const auto &x) { return on(x.first) && uses(x.second, "ports"); }); }
    // ---- pages: what a plugin shows, drawn by plugin_page.h
    // The ones that have a page of that kind: "all", "friend" or "net". By id, with its name
    QList<std::pair<QString, QString>> pages(const char *kind) const
    {
        QList<std::pair<QString, QString>> l;
        for (const auto &[id, m] : meetings) if (const QString t = text(here[id]["pages"].toObject(), kind); !t.isEmpty() && !m.run->over()) l.push_back({id, t});
        return l;
    }
    void show(const QString &id, QObject *who, std::function<void(bool)> draw) { shown[id] = {who, std::move(draw)}, page(id); }
    QByteArray page(const QString &id) { auto m = meetings.find(id); return m == meetings.end() ? QByteArray() : m->second.run->take('P'); }
    bool say(const QString &id, const QString &l) // false: it does not run
    {
        auto m = meetings.find(id);
        return m != meetings.end() && !m->second.run->over() && (m->second.run->tell(l), true);
    }
    void looked(const QString &id, const QString &who)
    {
        if (notices.removeIf([&](const Notice &n) { return n.id == id && (who.isEmpty() || n.who == who); })) changed();
    }
    // The ports that a plugin has open now, as people read them
    QStringList opened(const QString &id) const
    {
        QStringList l;
        auto m = meetings.find(id);
        for (const auto &p : m == meetings.end() ? QList<Port>() : wanted(m->second)) l << p.rule.section('/', 0, 0).replace("both", "tcp + udp").toUpper() + " " + p.rule.section('/', 1).replace(",", ", ") + " (" + p.name + ")";
        return l;
    }
    void join(Service *s)
    {
        service = s;
        connect(s, &Service::changed, this, &Plugins::news);
        connect(s, &Service::plug, this, &Plugins::met);
        connect(s, &Service::door, this, &Plugins::invited);
        start();
    }
    bool allowed(const QJsonObject &o) const
    {
        return accepted() && (!added(o) || developer()) && !taken.contains(o["id"].toString());
    }
    bool on(const QString &id) const { return here.contains(id) && allowed(here[id]) && file().value(id + "/on").toBool(); }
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
    static bool fits_here(const QJsonObject &o)
    {
        const auto f = o["files"].toObject()[platform()].toObject();
        if (!PluginRun::can() || !known(o)) return false;
        return f["name"] == program(o) && f["size"].toInt() > 0 && f["size"].toInt() <= 50000000 && f["sha256"].toString().size() == 64;
    }
    // The microphone, or friends, and not both: one lives as long as a call, the other as long as Elo
    static bool known(const QJsonObject &o)
    {
        const int api = o["api"].toInt();
        const QJsonArray l = o["uses"].toArray();
        return api >= 1 && api <= 3 && l.contains(QString(api == 1 ? "voice" : "friends")) && l.size() == 1 + l.contains(QString("network")) + (api == 3 && l.contains(QString("ports")));
    }
    static bool newer(const QJsonObject &a, const QJsonObject &b) { return QVersionNumber::fromString(a["version"].toString()) > QVersionNumber::fromString(b["version"].toString()); }
    bool update(const QString &id) const { return here.contains(id) && listed.contains(id) && fits_here(listed[id]) && newer(listed[id], here[id]); }

    QVariant value(const QString &id, const QJsonObject &s) const { return file().value(id + "/set/" + s["key"].toString(), s["default"].toVariant()); }
    void set(const QString &id, const QJsonObject &s, const QVariant &v)
    {
        file().setValue(id + "/set/" + s["key"].toString(), v);
        for (auto &[who, run] : calls) if (auto p = run.lock(); p && who.startsWith(id + "@")) p->tell(line(id, s));
        if (auto m = meetings.find(id); m != meetings.end()) m->second.run->tell(line(id, s));
        changed();
    }
    // A signed, declarative page. Only plain text and known controls are rendered.
    struct Section { QString title; QStringList ids; };
    QList<Section> tab;
    void ask(Updater *u)
    {
        if (!accepted() || !PluginRun::can() || state == Asking || !coming.isEmpty()) return;
        state = Asking;
        listed.clear(), tab.clear(), changed();
        catalog(u, sites(), Unreachable);
    }
    void turn(Updater *u, const QString &id, bool yes)
    {
        if (!accepted() || coming.contains(id) || (yes && taken.contains(id))) return;
        if (!here.contains(id)) {
            if (yes) get(u, id);
            return;
        }
        if (yes && !allowed(here[id])) return;
        file().setValue(id + "/on", yes), notes.remove(id), trouble.remove(id), start(), changed();
    }
    // The signed page fixes the name, size and digest, even on the other mirror.
    void get(Updater *u, const QString &id)
    {
        if (!accepted() || state != Listed || coming.contains(id) || !listed.contains(id) || !fits_here(listed[id]) || taken.contains(id)) return;
        if (here.contains(id) && !update(id)) return;
        coming << id, trouble.remove(id), changed();
        download(u, sites(), listed[id], false);
    }
    // One that somebody has as a file (plugins/README.md). The project did not
    // sign it, so all that it says is checked here, and the person is told.
    struct Parcel { QJsonObject about; QByteArray program; QString wrong; };
    Parcel open(const QString &path) const
    {
        Parcel p;
        p.wrong = T("This file is not a plugin of Elo, or a part of it is missing.", "Este arquivo não é um plugin do Elo, ou falta um pedaço dele.");
        const QFileInfo info(path);
        if (!developer() || !info.isFile() || info.suffix() != "eloplugin") return p;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly) || f.readLine(20) != "EloPlugin 1\n") return p;
        const QByteArray head = f.readLine(200000);
        QJsonObject o = head.endsWith('\n') ? QJsonDocument::fromJson(head).object() : QJsonObject(), mine = o["files"].toObject()[platform()].toObject();
        const QString id = o["id"].toString();
        if (!valid(o) || o.contains("from")) return p;
        if (o["api"].toInt() > PluginRun::Api) return p.wrong = T("This plugin needs a newer Elo.", "Este plugin precisa de um Elo mais novo."), p;
        if (!sound(o)) return p;
        if (mine.isEmpty()) return p.wrong = T("This plugin was not made for this system.", "Este plugin não foi feito para este sistema."), p;
        const qint64 at = mine["at"].toInteger(-1), size = mine["size"].toInteger();
        if (at < 0 || at > 1000000000 || size < 1 || size > 50000000 || !f.seek(f.pos() + at)) return p;
        p.program = f.read(size);
        if (p.program.size() != size || QCryptographicHash::hash(p.program, QCryptographicHash::Sha256).toHex() != mine["sha256"].toString().toLatin1()) return p;
        if (taken.contains(id)) return p.wrong = T("The project took this plugin back, so it cannot be added.", "O projeto retirou este plugin, então ele não pode ser adicionado."), p;
        if (here.contains(id) || coming.contains(id)) return p.wrong = T("You have this plugin from the page of the project. Remove it first.", "Você já tem este plugin, da página do projeto. Remova antes."), p;
        o["from"] = "file";
        o["files"] = QJsonObject{{platform(), QJsonObject{{"name", program(o)}, {"size", int(size)}, {"sha256", mine["sha256"]}}}};
        if (!fits_here(o)) return p;
        p.about = o, p.wrong.clear();
        return p;
    }
    // Recheck permissions after the dialog. Install the exact bytes the user reviewed.
    bool add(const Parcel &p)
    {
        const auto &o = p.about;
        const QString source = o["id"].toString(), id = key(o);
        if (!p.wrong.isEmpty() || !developer() || !added(o) || !allowed(o) || !valid(o) || !fits_here(o) ||
            here.contains(source) || coming.contains(source)) return false;
        QTemporaryFile f;
        if (!f.open() || f.write(p.program) != p.program.size() || !f.flush()) return false;
        f.close();
        file().setValue(id + "/on", false), notes.remove(id), trouble.remove(id), start();
        const bool ok = keep(f, o, root() + "/" + id);
        if (ok) here[id] = o;
        changed();
        return ok;
    }
    void remove(const QString &id)
    {
        if (!here.contains(id) || coming.contains(id)) return;
        file().remove(id), here.remove(id), notes.remove(id), trouble.remove(id);
        start(), QDir(root() + "/" + id).removeRecursively(), changed();
    }
    void forget()
    {
        // Revoke first. A late callback, even after a fresh Accept, cannot
        // install anything or start another request on the second mirror.
        ++generation;
        for (auto *p : transfers) p->kill();
        const int highest = file().value("number").toInt();
        file().clear(), file().setValue("number", highest), file().setValue("withdrawn", taken);
        coming.clear(), here.clear(), notes.clear(), trouble.clear();
        listed.clear(), tab.clear(), state = Idle;
        start();
        QDir(root()).removeRecursively();
        changed();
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
    std::weak_ptr<Voices> voices;
    std::vector<std::pair<QString, std::weak_ptr<PluginRun>>> calls; // id@version; who holds them is the call

    Plugins()
    {
        soon.setSingleShot(true);
        connect(&soon, &QTimer::timeout, this, [this] {
            for (auto &[id, m] : meetings) if (uses(here[id], "ports")) m.ports = m.run->take('O');
            lend();
        });
        taken = file().value("withdrawn").toStringList();
        if (!accepted() || !PluginRun::can()) return;
        for (const auto &f : QDir(root()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
            const auto o = read(f.filePath());
            if (key(o) == f.fileName() && fits_here(o) && (!added(o) || sound(o))) here.insert(f.fileName(), o);
        }
    }
    void changed() { for (auto &[who, f] : hear) if (who) f(); }
    static QString root() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/elo/plugins"; }
    unsigned generation = 0;
    QSet<QProcess *> transfers;
    static QStringList sites()
    {
#ifdef ELO_TEST
        if (auto url = qEnvironmentVariable("ELO_PLUGINS_URL"); !url.isEmpty()) return url.split('|');
#endif
        return {"https://raw.githubusercontent.com/Kxinha/Elo-VPN/plugins/",
                "https://gitlab.com/kxinha/Elo-VPN/-/raw/plugins/"};
    }
    using Folder = std::shared_ptr<QTemporaryDir>;
    void fetch(Updater *u, const QString &base, const QStringList &names, int limit, std::function<void(bool, Folder)> done)
    {
        auto dir = std::make_shared<QTemporaryDir>();
        if (!dir->isValid()) return done(false, dir);
        QStringList args{"-q", "-fsS", "--fail-early", "--connect-timeout", "6", "--max-time", names.size() > 1 ? "12" : "120",
                         "--max-filesize", QString::number(limit), "--proto",
#ifdef ELO_TEST
                         "=http,https"
#else
                         "=https"
#endif
        };
        for (const auto &n : names) args << "-o" << dir->filePath(n) << base + n;
        auto *p = u->run("curl", args, [this, token = generation, dir, done](int code, const QString &) {
            if (token == generation && accepted()) done(!code, dir);
        });
        transfers.insert(p);
        connect(p, &QObject::destroyed, this, [this, p] { transfers.remove(p); });
    }
    void catalog(Updater *u, QStringList urls, State failure)
    {
        if (urls.isEmpty()) return state = failure, changed();
        const QString url = urls.takeFirst();
        fetch(u, url, {"SHA256SUMS", "SHA256SUMS.sig", "catalog.json"}, 2000000,
              [this, u, urls, failure](bool ok, Folder d) {
            if (!ok) return catalog(u, urls, failure);
            u->run(Updater::elod(), {"verify", d->filePath("SHA256SUMS"), d->filePath("SHA256SUMS.sig")},
                   [this, token = generation, u, d, urls, failure](int code, const QString &) {
                if (token != generation || !accepted()) return;
                State result = code ? NotSigned : load(d->path());
                if (result != Listed) return catalog(u, urls, failure == Old ? Old : result);
                state = Listed, start(), changed();
            });
        });
    }
    static bool valid(const QJsonObject &o)
    {
        static const QRegularExpression id("\\A[a-z][a-z0-9-]{1,31}\\z"), version("\\A[0-9]{1,4}\\.[0-9]{1,4}\\.[0-9]{1,4}\\z");
        return id.match(o["id"].toString()).hasMatch() && version.match(o["version"].toString()).hasMatch()
            && o["api"].toInt() > 0 && !text(o, "name").isEmpty() && o["settings"].isArray() && o["uses"].isArray();
    }
    State load(const QString &dir)
    {
        QFile f(dir + "/catalog.json");
        if (f.size() > 2000000 || !Updater::matches(dir, "catalog.json") || !f.open(QIODevice::ReadOnly)) return NotSigned;
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        const int number = o["number"].toInt();
        if (o["catalog"].toInt() != 1 || number < 1 || !o["tab"].isArray() || !o["taken_back"].isArray()) return NotSigned;
        if (number < file().value("number").toInt()) return Old;
        QMap<QString, QJsonObject> next;
        QList<Section> sections;
        for (const auto &x : o["tab"].toArray()) {
            const auto group = x.toObject();
            Section section{text(group, "title"), {}};
            if (section.title.isEmpty() || !group["plugins"].isArray()) return NotSigned;
            for (const auto &entry : group["plugins"].toArray()) {
                const auto p = entry.toObject();
                const QString id = p["id"].toString();
                if (!valid(p) || p.contains("from") || next.contains(id)) return NotSigned;
                next.insert(id, p), section.ids << id;
            }
            sections << section;
        }
        tab.swap(sections), listed.swap(next);
        taken.clear();
        for (const auto &x : o["taken_back"].toArray()) {
            const QString id = x.toString();
            taken << id;
            for (const auto &k : {id, "local." + id})
                if (here.contains(k)) file().setValue(k + "/on", false);
        }
        file().setValue("withdrawn", taken);
        file().setValue("number", number);
        if (!taken.isEmpty()) start();
        return Listed;
    }
    void download(Updater *u, QStringList urls, const QJsonObject &o, bool mismatch)
    {
        const QString id = o["id"].toString(), name = program(o);
        if (urls.isEmpty()) {
            trouble[id] = mismatch ? T("The download did not match the signed catalog. Nothing was installed.", "O arquivo não confere com o catálogo assinado. Nada foi instalado.")
                                   : T("The download did not finish. Try again in a moment.", "O download não terminou. Tente de novo daqui a pouco.");
            coming.remove(id), changed();
            return;
        }
        const QString url = urls.takeFirst();
        const auto info = o["files"].toObject()[platform()].toObject();
        fetch(u, url, {name}, info["size"].toInt(), [this, u, urls, o, info, name, id, mismatch](bool ok, Folder d) {
            QFile f(d->filePath(name));
            if (!ok || f.size() != info["size"].toInt() || sum(f.fileName()) != info["sha256"].toString().toLatin1())
                return download(u, urls, o, mismatch || ok);
            const QString to = root() + "/" + id;
            const bool enable = !here.contains(id) || on(id);
            coming.remove(id);
            if (!keep(f, o, to)) trouble[id] = T("It could not be saved on this PC.", "Não deu para salvar neste PC.");
            else here[id] = o, file().setValue(id + "/on", enable), start();
            changed();
        });
    }
    static bool like(const QJsonValue &v, const char *what) { return v.isString() && QRegularExpression(QRegularExpression::anchoredPattern(what)).match(v.toString()).hasMatch(); }
    static bool plain(const QJsonValue &v, int most)
    {
        const QString s = v.toString();
        return !s.isEmpty() && s.size() <= most && std::all_of(s.begin(), s.end(), [](QChar c) { return c.isPrint(); });
    }
    static bool both(const QJsonValue &v, int most) { return plain(v.toObject()["en"], most) && plain(v.toObject()["pt"], most); }
    // What tools/catalog.py asks of a plugin.json
    static bool sound(const QJsonObject &o)
    {
        const QJsonArray l = o["settings"].toArray();
        QSet<QString> keys;
        if (o["id"].toString().startsWith("elo-vpn") || !plain(o["license"], 80)) return false;
        if (!both(o["name"], 32) || !both(o["about"], 200) || !plain(o["author"], 80) || l.size() > 12) return false;
        if (!known(o)) return false;
        for (const auto &x : l) {
            const QJsonObject s = x.toObject();
            const QJsonValue type = s["type"], d = s["default"];
            const QJsonArray v = s["values"].toArray();
            if (!like(s["key"], "[a-z][a-z0-9-]{0,31}") || !both(s["name"], 40) || (s.contains("about") && !both(s["about"], 160))) return false;
            const auto key = s["key"].toString();
            if (keys.contains(key)) return false;
            keys.insert(key);
            if (type == "choice") {
                QSet<QString> choices;
                if (v.size() < 2 || v.size() > 8) return false;
                for (const auto &y : v) {
                    const QJsonValue value = y.toObject()["value"];
                    if (!like(value, "[a-z0-9-]{1,32}") || !both(y, 24) || choices.contains(value.toString())) return false;
                    choices.insert(value.toString());
                }
                if (!choices.contains(d.toString())) return false;
            } else if (type == "number") {
                for (const QJsonValue &number : {d, s["min"], s["max"]})
                    if (!number.isDouble() || number.toInt() != number.toDouble()) return false;
                if (s["min"].toInt() > d.toInt() || s["max"].toInt() < d.toInt()) return false;
            } else if (type == "text") {
                if (!d.isString() || (!d.toString().isEmpty() && !plain(d, 300)) || (s.contains("secret") && !s["secret"].isBool())) return false;
            } else if (type != "switch" || !d.isBool()) return false;
        }
        const QJsonObject pages = o["pages"].toObject();
        for (const QString &k : pages.keys()) if ((k != "all" && k != "friend" && k != "net") || !both(pages[k], 40)) return false;
        return o["api"].toInt() == 3 || !o.contains("pages");
    }
    static QJsonObject read(const QString &d)
    {
        QFile f(d + "/plugin.json");
        QJsonObject o = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.read(2000000)).object() : QJsonObject();
        return valid(o) && QFileInfo::exists(d + "/" + program(o)) ? o : QJsonObject();
    }
    static QByteArray sum(const QString &path)
    {
        QFile f(path);
        QCryptographicHash h(QCryptographicHash::Sha256);
        return f.open(QIODevice::ReadOnly) && h.addData(&f) ? h.result().toHex() : QByteArray();
    }
    static bool keep(QFile &f, QJsonObject o, const QString &to)
    {
        const auto previous = read(to);
        const QString old = previous.isEmpty() ? QString() : program(previous), name = program(o);
        if (QFileInfo(to).isSymLink() || QFileInfo(to + "/data").isSymLink() || !QDir().mkpath(to + "/data")) return false;
        QFile::remove(to + "/" + name);
        QSaveFile j(to + "/plugin.json");
        const auto data = QJsonDocument(o).toJson();
        if (!f.copy(to + "/" + name)) return false;
        if (!QFile::setPermissions(to + "/" + name, QFile::ReadOwner | QFile::ExeOwner) ||
            !j.open(QIODevice::WriteOnly) || j.write(data) != data.size() || !j.commit()) {
            QFile::remove(to + "/" + name);
            return false;
        }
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
        if (!on(id)) return;
        if (l.startsWith("note ")) notes[id] = l.mid(5).left(120);
        else if (l.startsWith("trouble ")) trouble[id] = l.mid(8).left(200);
        else if (l.startsWith("notice ")) return remark(id, l);
        else if (l == "page") { if (auto s = shown.value(id); s.first) s.second(true); return; }
        else if (l == "ports") { if (!soon.isActive()) soon.start(50); return; }
        else if (l == "gone" && meetings.count(id)) trouble[id] = T("It stopped by itself. Turn it off and on to try again.", "Ele parou sozinho. Desligue e ligue para tentar de novo."), meetings[id].there.clear(), tell(), lend(), done(id);
        else if (l == "gone") trouble[id] = T("It stopped by itself. It is tried again in the next call.", "Ele parou sozinho. O Elo tenta de novo na próxima chamada.");
        else return;
        changed();
    }
    static bool same(const QJsonObject &o, const QString &path) { return sum(path) == o["files"].toObject()[platform()].toObject()["sha256"].toString().toLatin1(); }
    static QString altered() { return T("Its file changed on this PC, so it was not started. Remove it and turn it on again.", "O arquivo dele mudou neste PC, então ele não foi aberto. Remova e ligue de novo."); }

    // ---- those that talk to friends
    struct Meeting {
        QString version;
        std::shared_ptr<PluginLink> run;
        QMap<QString, bool> there;            // friends with the same plugin on; true: this PC opens the door
        QSet<QString> with;                   // and connected
        QMap<QString, std::pair<int, qint64>> asked; // how often, and when to ask again
        QByteArray ports;                     // that it wants open
    };
    std::map<QString, Meeting> meetings;
    QPointer<Service> service;
    QTimer again;
    QString told;                             // the last list that the service got
    bool alive = false;
    QHash<QString, std::pair<QPointer<QObject>, std::function<void(bool)>>> shown; // the page that is open; true: there is something new, false: the plugin ended
    // ---- ports for some friends (lend.h). The plugin says for whom, by the key
    // of a friend or the id of a network, and who that is now is known here. It
    // is only for those who have the same plugin on: with the others a plugin
    // has nothing to do.
    struct Port { QString rule, name; QStringList who; };
    QTimer soon;
    QString refusal; // why they did not open
    qint64 bell = -60000;
    QList<Port> wanted(const Meeting &m) const
    {
        static const QRegularExpression good("\\A(tcp|udp|both)/[0-9][0-9,-]{0,299}\\z");
        QList<Port> all;
        for (const QString &x : QString::fromLatin1(m.ports).split('\n')) {
            const QStringList w = x.split(' ');
            if (!service || w.size() != 3 || !good.match(w[2]).hasMatch() || all.size() == 256) continue;
            Port port{w[2], {}, {}};
            if (w[0] == "friend") {
                for (const auto &y : service->now["peers"].toArray()) if (const auto p = y.toObject(); p["key"] == w[1]) port.name = called(p), port.who << p["id"].toString();
            } else if (const QJsonObject n = net_of(service, w[1]); w[0] == "net" && n["state"] == "member") {
                port.name = n["name"].toString();
                for (const auto &y : n["members"].toArray()) port.who << y.toString();
            }
            port.who.removeIf([&](const QString &id) { return !m.there.contains(id); });
            if (!port.who.isEmpty()) all.push_back(port);
        }
        return all;
    }
    void lend()
    {
        QStringList l;
        for (const auto &[id, m] : meetings) if (uses(here[id], "ports") && !m.run->over())
            for (const auto &p : wanted(m)) l << p.rule + " " + p.who.join(' ');
        const QString all = l.join(' ');
        if (!service || !service->alive || all == lent) return;
        lent = all;
        auto refused = [this](const QString &why) {
            for (const auto &[id, m] : meetings) {
                if (!refusal.isEmpty() && trouble.value(id) == refusal) trouble.remove(id);
                if (!why.isEmpty() && !m.ports.isEmpty()) trouble[id] = why;
            }
            refusal = why, changed();
        };
        if (all.size() > 24000) return refused(T("Too many ports for too many friends. Nothing changed.", "Portas demais para amigos demais. Nada mudou."));
        service->send(("lend " + all).trimmed(), [=](const QString &e) { refused(e.isEmpty() ? QString() : problem(e)); });
    }
    void remark(const QString &id, const QString &l) // "notice friend ID TEXT"; without a text it is over
    {
        const QString who = l.section(' ', 1, 2), nm = called(friend_of(service, l.section(' ', 2, 2))), t = l.section(' ', 3).left(100);
        if (text(here[id]["pages"].toObject(), "friend").isEmpty() || !meetings[id].with.contains(l.section(' ', 2, 2))) return;
        notices.removeIf([&](const Notice &n) { return n.id == id && n.who == who; });
        if (!t.isEmpty()) notices.push_back({id, who, nm + ": " + t});
        if (!t.isEmpty() && ticks() - bell > 5000) bell = ticks(), service->send("notice " + text(here[id], "name") + "\t" + nm.left(40) + ": " + t);
        changed();
    }
    void done(const QString &id) // it does not run any more
    {
        notices.removeIf([&](const Notice &n) { return n.id == id; });
        if (auto s = shown.take(id); s.first) s.second(false);
    }
    // A plugin that opens ports also has to be there before the window is opened: the icon starts this program for it
    void mark()
    {
        QFile f(QFileInfo(file().fileName()).path() + "/plugins.start");
        if (waits() != f.exists()) f.exists() ? void(f.remove()) : void(f.open(QIODevice::WriteOnly));
    }
    static QString tag(const QString &id) { return QString::fromLatin1(QCryptographicHash::hash("elo plugin " + id.toUtf8(), QCryptographicHash::Sha256).left(8).toHex()); }
    static quint32 address(const QJsonObject &o) { return inet_addr(o["ip"].toString().toLatin1().constData()); }
    void meet()
    {
        QMap<QString, QMap<QString, bool>> before; // a new version of a plugin has the same friends
        for (auto it = meetings.begin(); it != meetings.end();) {
            const bool stays = channel() && on(it->first) && here[it->first]["version"].toString() == it->second.version;
            if (!stays) before[it->first] = it->second.there, notes.remove(it->first); // what it said was about now
            const QString id = it->first;
            it = stays ? std::next(it) : meetings.erase(it);
            if (!stays) done(id);
        }
        for (auto it = here.cbegin(); channel() && it != here.cend(); ++it) {
            const QString id = it.key(), dir = root() + "/" + id, path = dir + "/" + program(*it);
            if (!on(id) || !uses(*it, "friends") || meetings.count(id)) continue;
            auto run = std::make_shared<PluginLink>();
            auto post = [this](std::function<void()> f) { QMetaObject::invokeMethod(this, std::move(f), Qt::QueuedConnection); };
            std::weak_ptr<PluginLink> me = run; // a word of the one before is not of this one
            auto still = [this, id, me] { auto m = meetings.find(id); return m != meetings.end() && m->second.run == me.lock(); };
            notes.remove(id), trouble.remove(id);
            if (!same(*it, path)) { trouble[id] = altered(); continue; }
            if (!run->start(path, dir + "/data", uses(*it, "network"), [=, this](const QString &l) { post([=, this] { if (still()) heard(id, l); }); },
                            [=, this](const QString &who, bool yes) { post([=, this] { if (still()) linked(id, who, yes); }); })) { trouble[id] = T("It did not start.", "Ele não abriu."); continue; }
            run->tell(QString("elo %1 %2 %3").arg((*it)["api"].toInt()).arg(ELO_VERSION, pt ? "pt" : "en"));
            for (const auto &s : (*it)["settings"].toArray()) run->tell(line(id, s.toObject()));
            run->tell("go"), meetings[id] = Meeting{(*it)["version"].toString(), run, before.value(id), {}, {}, {}};
            for (const QString &who : before.value(id).keys()) if (before[id][who]) offer(id, who);
        }
        tell(), lend(), mark();
    }
    // The service, and through it the friends, hear which ones are on
    void tell()
    {
        QStringList l;
        for (auto &[id, m] : meetings) if (!m.run->over() && l.size() < 16) l << tag(id);
        if (!service || !service->alive || l.join(' ') == told) return;
        told = l.join(' '), service->send("plugins " + told);
    }
    void news()
    {
        if (service->alive == alive) return meetings.empty() ? void() : lend(); // somebody may have left
        alive = service->alive, told.clear(), lent.clear(); // a service that started again knows nothing
        for (auto &[id, m] : meetings) {
            for (const QString &who : m.there.keys()) m.run->drop(who);
            m.there.clear(), m.asked.clear();
        }
        tell(), lend();
    }
    std::map<QString, Meeting>::iterator tagged(const QString &t) { return std::find_if(meetings.begin(), meetings.end(), [&](const auto &m) { return tag(m.first) == t; }); }
    void met(const QString &t, const QString &who, bool has, bool first)
    {
        auto m = tagged(t);
        if (m == meetings.end()) return;
        Meeting &x = m->second;
        x.asked.remove(who);
        if (!has) return x.there.remove(who), x.run->drop(who), lend();
        x.there[who] = first, lend();
        if (first) offer(m->first, who);
    }
    void offer(const QString &id, const QString &who)
    {
        Meeting &m = meetings[id];
        const QJsonObject f = friend_of(service, who);
        const quint16 port = m.run->door(address(service->now));
        auto &[times, next] = m.asked[who];
        next = ticks() + 1000 * qMin(60, 3 << qMin(times, 5)), times++;
        if (!again.isActive()) connect(&again, &QTimer::timeout, this, &Plugins::remind, Qt::UniqueConnection), again.start(1000);
        if (!port || f.isEmpty()) return;
        QByteArray token(16, 0);
        QRandomGenerator::system()->generate(reinterpret_cast<quint32 *>(token.data()), reinterpret_cast<quint32 *>(token.data() + 16));
        m.run->expect(who, called(f), address(f), token);
        service->send(QString("plugin %1 %2 %3 ").arg(tag(id), who).arg(port) + token.toHex());
    }
    // Who did not call yet is asked again, less and less often
    void remind()
    {
        bool some = false;
        for (auto &[id, m] : meetings) for (const QString &who : m.there.keys()) if (m.there[who] && !m.with.contains(who)) {
            some = true;
            if (service && service->alive && ticks() >= m.asked.value(who).second) offer(id, who);
        }
        if (!some) again.stop();
    }
    void invited(const QString &t, const QString &who, quint16 port, const QByteArray &token)
    {
        auto m = tagged(t);
        const QJsonObject f = friend_of(service, who);
        if (m != meetings.end() && !f.isEmpty() && token.size() == 16) m->second.run->call(who, called(f), address(f), port, token);
    }
    void linked(const QString &id, const QString &who, bool yes)
    {
        Meeting &m = meetings[id];
        if (yes) {
            QStringList nets;
            for (const auto &x : service->now["nets"].toArray()) if (const auto n = x.toObject(); n["state"] == "member" && n["members"].toArray().contains(who)) nets << n["id"].toString();
            m.with << who, m.asked.remove(who);
            if (uses(here[id], "ports")) m.run->tell("nets " + who + " " + nets.join(' '));
        }
        else if (m.with.remove(who), notices.removeIf([&](const Notice &n) { return n.id == id && n.who == "friend " + who; }); m.there.value(who)) m.asked[who] = {0, ticks() + 3000}, again.isActive() ? void() : again.start(1000);
        changed();
    }
    // What should run, runs; the others end
    void start()
    {
        meet();
        auto v = voices.lock();
        if (!v) return calls.clear();
        decltype(calls) now;
        std::vector<std::shared_ptr<PluginRun>> hold;
        for (auto it = here.cbegin(); it != here.cend(); ++it) {
            const QString id = it.key(), as = id + "@" + (*it)["version"].toString(), dir = root() + "/" + id, path = dir + "/" + program(*it);
            if (!on(id) || !uses(*it, "voice")) continue;
            auto was = std::find_if(calls.begin(), calls.end(), [&](const auto &p) { return p.first == as; });
            auto run = was == calls.end() ? nullptr : was->second.lock();
            if (!run) {
                notes.remove(id), trouble.remove(id), run = std::make_shared<PluginRun>();
                if (!same(*it, path)) trouble[id] = altered();
                else if (!run->start(path, dir + "/data", uses(*it, "network"), [id](const QString &l) { QMetaObject::invokeMethod(&all(), [id, l] { all().heard(id, l); }, Qt::QueuedConnection); })) trouble[id] = T("It did not start.", "Ele não abriu.");
                if (trouble.contains(id)) continue;
                run->tell(QString("elo 1 %1 %2").arg(ELO_VERSION, pt ? "pt" : "en"));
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
    if (!PluginRun::can() || !Plugins::accepted()) return {};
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
#include "plugin_page.h"
class PluginsPage : public QWidget {
public:
    Updater *u;
    QWidget *first = new QWidget, *shop = new QWidget;
    QPushButton *deny = button(T("Decline", "Recusar")), *accept = button(T("Accept", "Aceitar"), true), *again = button(T("Try again", "Tentar de novo"), false, true), *forget = button(T("Remove all", "Remover todos"), false, true);
    QLabel *line = label("", look::faint, .92);
    Switch *channel = new Switch, *developer = new Switch;
    QPushButton *addFile = button(T("Add file…", "Adicionar arquivo…"), false, true);
    QScrollArea *roll = new QScrollArea;
    QWidget *list = nullptr;
    PluginsPage(Updater *up, VoiceCall *call) : u(up)
    {
        auto *v = new QVBoxLayout(this), *f = new QVBoxLayout(first), *s = new QVBoxLayout(shop);
        for (auto *l : {v, f, s}) l->setContentsMargins(0, 0, 0, 0), l->setSpacing(12);
        v->addWidget(first), v->addWidget(shop, 1);
        auto *c = new Card;
        c->in->addWidget(label(T("Use optional plugins?", "Usar plugins opcionais?"), look::text, 1.08, true));
        for (const QString &t : {T("Elo works without plugins. If you decline, nothing is downloaded.",
                                   "O Elo funciona sem plugins. Se você recusar, nada será baixado."),
                                 T("If you accept, Elo loads this tab from GitHub or GitLab when you open it. The site sees your IP address.",
                                   "Se você aceitar, o Elo vai buscar o conteúdo desta aba no GitHub ou GitLab ao abri-la. O site verá seu endereço IP."),
                                 T("Plugins are separate programs. Only the ones you turn on are downloaded. Check what they can access before you enable them.",
                                   "Plugins são programas separados. O Elo só baixa os que você ativar. Confira as permissões de cada um antes de ativá-lo.")})
            c->in->addWidget(label(t, look::soft));
        auto *h = new QHBoxLayout, *foot = new QHBoxLayout;
        h->setSpacing(8), h->addWidget(deny, 1), h->addWidget(accept, 1);
        f->addWidget(c), f->addLayout(h), f->addStretch();
        roll->setWidgetResizable(true), roll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff), roll->setFocusPolicy(Qt::NoFocus), roll->viewport()->setAutoFillBackground(false), roll->setMinimumHeight(150);
        foot->setSpacing(8), foot->addWidget(line, 1), foot->addWidget(again), foot->addWidget(forget);
        auto *dev = new QHBoxLayout;
        developer->setAccessibleName(T("Developer mode", "Modo desenvolvedor"));
        dev->setSpacing(8), dev->addWidget(label(developer->accessibleName(), look::soft, .94), 1), dev->addWidget(addFile), dev->addWidget(developer);
        auto *meet = new QHBoxLayout;
        channel->setAccessibleName(T("Let plugins talk to friends", "Plugins podem falar com amigos"));
        const QString what = T("A plugin made for this can then talk to the same plugin on the PCs of your friends, inside the encrypted tunnel. Your friends have to allow it too. They can tell which of these plugins you have on.",
                               "Um plugin feito para isso poderá conversar com o mesmo plugin no PC dos seus amigos, por dentro do túnel criptografado. Seus amigos também precisam permitir. Eles conseguem saber quais desses plugins estão ligados aqui.");
        auto *name = label(channel->accessibleName(), look::soft, .94);
        name->setWordWrap(false);
        meet->setSpacing(8), meet->addWidget(name), meet->addWidget(new Hint(channel->accessibleName(), what)), meet->addStretch(), meet->addWidget(channel);
        connect(channel, &QAbstractButton::clicked, this, [this, what] {
            if (Plugins::channel()) return Plugins::all().setChannel(false);
            auto *d = new SureDialog(this, "Plugins", T("Let plugins talk to friends?", "Deixar os plugins falarem com amigos?"), what + "\n\n" + T("Turning this off ends all of these connections.", "Desligar encerra todas essas conexões."),
                                     T("Allow", "Permitir"), [] { Plugins::all().setChannel(true); });
            d->setAttribute(Qt::WA_DeleteOnClose), d->open();
        });
        s->addWidget(roll, 1), s->addLayout(meet), s->addLayout(dev), s->addLayout(foot);
        connect(addFile, &QPushButton::clicked, this, &PluginsPage::choose);
        connect(developer, &QAbstractButton::clicked, this, [this] {
            if (Plugins::developer()) return Plugins::all().setDeveloper(false);
            auto *d = new SureDialog(this, "Plugins", T("Enable developer mode?", "Ativar o modo desenvolvedor?"),
                T("This lets you import unsigned .eloplugin files. They can run code and hear your microphone during calls. Only use files from people you trust. Turning this mode off stops all local plugins.",
                  "Você poderá importar arquivos .eloplugin sem assinatura. Eles podem executar código e ouvir seu microfone nas chamadas. Use apenas arquivos de quem você confia. Desligar este modo interrompe todos os plugins locais."),
                T("Enable", "Ativar"), [] { Plugins::all().setDeveloper(true); });
            d->setAttribute(Qt::WA_DeleteOnClose), d->open();
        });
        connect(accept, &QPushButton::clicked, this, [this, live = QPointer<VoiceCall>(call)] {
            Plugins::all().accept();
            if (live && live->audio) live->audio->through(plugins_voice());
            Plugins::all().ask(u);
        });
        connect(deny, &QPushButton::clicked, this, [this] { for (QWidget *w = this; w; w = w->parentWidget()) if (auto *t = qobject_cast<QTabWidget *>(w)) return t->setCurrentIndex(0); });
        connect(again, &QPushButton::clicked, this, [this] { Plugins::all().ask(u); });
        connect(forget, &QPushButton::clicked, this, [this] {
            if (Plugins::all().here.isEmpty()) return Plugins::all().forget();
            (new SureDialog(this, "Plugins", T("Remove all the plugins?", "Remover todos os plugins?"), T("Elo will delete the plugins and their settings and stop checking the catalog until you accept again.", "O Elo vai apagar os plugins e as configurações deles e parar de consultar o catálogo até você aceitar de novo."), T("Remove", "Remover"), [] { Plugins::all().forget(); }))->open();
        });
        auto &hear = Plugins::all().hear;
        hear.erase(std::remove_if(hear.begin(), hear.end(), [](const auto &x) { return !x.first; }), hear.end());
        hear.push_back({QPointer<QObject>(this), [this] { fill(); }}), fill();
    }
    // the tab was opened: only now, and only after a yes, somebody is asked
    void showEvent(QShowEvent *e) override
    {
        QWidget::showEvent(e);
        Plugins::all().ask(u);
    }
    static QString uses(const QJsonObject &o)
    {
        QStringList l;
        if (Plugins::uses(o, "voice")) l << T("Hears your microphone in calls", "Ouve o seu microfone nas chamadas");
        if (Plugins::uses(o, "friends")) l << T("Talks to the same plugin on the PCs of your friends", "Conversa com o mesmo plugin no PC dos seus amigos");
        if (Plugins::uses(o, "ports")) l << T("Opens ports of this PC to the friends that you choose in it, if they have it on too, and starts together with Elo", "Abre portas deste PC para os amigos que você escolher nele, se eles também tiverem ele ligado, e começa junto com o Elo");
        l << (Plugins::uses(o, "network") ? T("Uses the Internet by itself, without access to your files", "Usa a internet por conta própria, sem acesso aos seus arquivos") : T("No Internet and no access to your files", "Sem internet e sem acesso aos seus arquivos"));
        if (Plugins::uses(o, "network") && Plugins::uses(o, "voice"))
            l << T("It could send your audio to others", "Pode enviar seu áudio a terceiros");
        return l.join(". ") + ".";
    }
    QWidget *row(const QString &id)
    {
        auto &p = Plugins::all();
        const bool have = p.here.contains(id), wait = p.coming.contains(id);
        const QJsonObject o = have ? p.here[id] : p.listed[id];
        const QString name = Plugins::text(o, "name");
        const bool gone = p.taken.contains(o["id"].toString()), local = Plugins::added(o);
        const bool can = p.allowed(o) && Plugins::fits_here(o);
        auto *c = new Card;
        auto *h = new QHBoxLayout;
        auto *sw = new Switch;
        auto *t = label(name, look::text, 1, true);
        c->setObjectName(id), h->setSpacing(8), h->addWidget(t, 1);
        if (have && can && !o["settings"].toArray().isEmpty()) {
            auto *g = new Glyph(Glyph::Tune, T("Settings of ", "Configurações de ") + name);
            h->addWidget(g), connect(g, &QAbstractButton::clicked, this, [this, id] { (new PluginDialog(id, this))->open(); });
        }
        sw->set(p.on(id) || wait), sw->setEnabled(can && !wait), sw->setAccessibleName(name), h->addWidget(sw), c->in->addLayout(h);
        if (local) c->in->addWidget(label(T("Local file, not signed by the project", "Arquivo local, sem a assinatura do projeto"), look::trouble, .93, true));
        c->in->addWidget(label(Plugins::text(o, "about"), look::soft, .93));
        c->in->addWidget(label(uses(o) + " " + T("By ", "Por ") + o["author"].toString() + ", " + o["version"].toString() + ".", look::faint, .9));
        const QString bad = gone ? T("The project took this plugin back, so it was turned off. Remove it.", "O projeto retirou este plugin, então ele foi desligado. Remova.") : p.trouble.value(id);
        const QString says = wait ? T("Downloading…", "Baixando…") : !have && o["api"].toInt() > PluginRun::Api ? T("Needs a newer Elo.", "Precisa de um Elo mais novo.")
                             : !have && !can ? T("Not made for this system yet.", "Ainda não existe para este sistema.") : p.notes.value(id);
        if (have && can && p.on(id) && Plugins::uses(o, "friends")) {
            const QStringList l = p.with(id);
            c->in->addWidget(label(!Plugins::channel() ? T("Waiting for the switch below: Let plugins talk to friends.", "Esperando a chave abaixo: Plugins podem falar com amigos.")
                                   : l.isEmpty() ? T("No friend with it on right now.", "Nenhum amigo com ele ligado agora.") : T("Connected to ", "Conectado a ") + l.join(", ") + ".", look::soft, .93));
        }
        if (const QStringList l = p.opened(id); bad.isEmpty() && !l.isEmpty()) c->in->addWidget(label(T("Open now: ", "Aberto agora: ") + l.mid(0, 6).join(", ") + (l.size() > 6 ? QString(" +%1").arg(l.size() - 6) : QString()) + ".", look::soft, .93));
        if (!bad.isEmpty() || !says.isEmpty()) c->in->addWidget(label(bad.isEmpty() ? says : bad, bad.isEmpty() ? look::soft : look::trouble, .93));
        if (have) {
            auto *b = new QHBoxLayout;
            auto *del = button(T("Remove", "Remover"), false, true);
            b->setSpacing(8), b->addStretch();
            if (p.update(id)) {
                auto *up = button(T("Update to ", "Atualizar para ") + p.listed[id]["version"].toString(), true, true);
                up->setEnabled(!wait), b->addWidget(up);
                connect(up, &QPushButton::clicked, this, [this, id] {
                    sure(Plugins::all().listed.value(id), true, [this, id] {
                        QTimer::singleShot(0, this, [this, id] { Plugins::all().get(u, id); });
                    });
                });
            }
            for (const auto &x : p.pages("all")) if (x.first == id) {
                auto *open = button(QString(x.second).replace("&", "&&") + "…", false, true);
                b->addWidget(open);
                connect(open, &QPushButton::clicked, this, [this, id] { (new PluginPage(Plugins::all().from(), this, id, "all"))->open(); });
            }
            if (!p.on(id) && !wait) b->addWidget(del);
            else delete del, del = nullptr;
            if (del) connect(del, &QPushButton::clicked, this, [id] { QTimer::singleShot(0, &Plugins::all(), [id] { Plugins::all().remove(id); }); });
            if (b->count() > 1) c->in->addLayout(b);
            else delete b;
        }
        connect(sw, &QAbstractButton::clicked, this, [this, id, o, sw] {
            const bool yes = !sw->isChecked();
            auto go = [this, id, yes] { QTimer::singleShot(0, &Plugins::all(), [u = QPointer<Updater>(u), id, yes] { if (u) Plugins::all().turn(u, id, yes); }); };
            yes ? sure(o, false, go) : go();
        });
        return c;
    }
    // Internet access and friends always need an extra click, including on updates.
    void sure(const QJsonObject &o, bool update, std::function<void()> go)
    {
        if (!Plugins::uses(o, "network") && !Plugins::uses(o, "friends")) return go();
        const QString action = update ? T("Update", "Atualizar") : T("Turn on", "Ligar");
        auto *dialog = new SureDialog(this, "Plugins", action + " " + Plugins::text(o, "name") + "?", Plugins::text(o, "about") + "\n\n" + uses(o), action, go);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->open();
    }
    void choose()
    {
        if (!Plugins::developer()) return;
        auto *d = new QFileDialog(this, T("Add a plugin", "Adicionar um plugin"), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation), T("Plugins of Elo", "Plugins do Elo") + " (*.eloplugin)");
        d->setAttribute(Qt::WA_DeleteOnClose), d->setFileMode(QFileDialog::ExistingFile);
        connect(d, &QFileDialog::fileSelected, this, &PluginsPage::add), d->open();
    }
    void add(const QString &path)
    {
        if (!Plugins::developer()) return;
        const auto x = Plugins::all().open(path);
        const QJsonObject &o = x.about;
        SureDialog *d;
        if (!x.wrong.isEmpty()) d = new SureDialog(this, "Plugins", T("It was not added", "Não foi adicionado"), x.wrong, T("Choose another", "Escolher outro"), [this] { QTimer::singleShot(0, this, &PluginsPage::choose); });
        else d = new SureDialog(this, "Plugins", T("Add ", "Adicionar ") + Plugins::text(o, "name") + "?",
                                Plugins::text(o, "about") + "\n\n" + uses(o) + "\n\n" +
                                    T("Elo has not verified the author of this unsigned file. Only add it if you trust the source. It starts turned off.",
                                      "Este arquivo não tem assinatura. O Elo não verificou a autoria. Só adicione se confiar na origem. Ele começa desligado."),
                                T("Add", "Adicionar"), [this, x] {
                                    if (!Plugins::all().add(x)) {
                                        tint(line, look::trouble);
                                        line->setText(T("Could not save this plugin.", "Não foi possível salvar este plugin."));
                                    }
                                });
        d->setAttribute(Qt::WA_DeleteOnClose), d->open();
    }
    void fill()
    {
        auto &p = Plugins::all();
        const bool yes = Plugins::accepted(), stay = yes && list;
        first->setVisible(!yes), shop->setVisible(yes);
        channel->set(Plugins::channel()), developer->set(Plugins::developer()), addFile->setVisible(Plugins::developer());
        if (!yes) {
            delete roll->takeWidget();
            list = nullptr;
            return;
        }
        const int at = stay ? roll->verticalScrollBar()->value() : 0;
        list = new QWidget;
        auto *v = new QVBoxLayout(list);
        v->setContentsMargins(0, 0, 0, 0), v->setSpacing(12);
        // Installed items stay manageable even offline. Everything else,
        // including the headings and row order, comes from the signed page.
        for (const auto &section : p.tab) {
            v->addWidget(label(section.title, look::text, 1.04, true));
            for (const auto &id : section.ids) v->addWidget(row(id));
        }
        QStringList local;
        for (const auto &id : p.here.keys()) {
            if (Plugins::added(p.here[id])) local << id;
            else if (!p.listed.contains(id)) v->addWidget(row(id));
        }
        if (!local.isEmpty()) {
            v->addWidget(label(T("Local files", "Arquivos locais"), look::text, 1.04, true));
            for (const auto &id : local) v->addWidget(row(id));
        }
        v->addStretch(), list->setAutoFillBackground(false), roll->setWidget(list), roll->verticalScrollBar()->setValue(at);
        const bool bad = p.state == Plugins::Unreachable || p.state == Plugins::NotSigned || p.state == Plugins::Old;
        tint(line, bad ? look::trouble : look::faint);
        again->setVisible(bad);
        forget->setText(p.here.isEmpty() ? T("Opt out", "Desistir") : T("Remove all", "Remover todos"));
        line->setText(p.state == Plugins::Asking ? T("Loading catalog…", "Buscando catálogo…")
                      : p.state == Plugins::Unreachable ? T("Catalog unavailable.", "Catálogo indisponível.")
                      : p.state == Plugins::NotSigned ? T("Invalid catalog or signature.", "Catálogo ou assinatura inválida.")
                      : p.state == Plugins::Old ? T("Outdated catalog.", "Catálogo desatualizado.")
                      : p.state == Plugins::Listed ? (p.listed.isEmpty() ? T("No plugins yet.", "Ainda não há plugins.") : T("Signed catalog", "Catálogo assinado")) : QString());
    }
};
