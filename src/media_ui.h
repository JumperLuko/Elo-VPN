/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */

// Pictures, videos and sound inside the chat. A file of a friend is never
// opened by this program: enlace-media does it, a process of its own without
// files, network or programs (see media.c), and hands over pictures and sound.
// Included by chat_ui.h.
#include "media.h"
#include <condition_variable>
#include <mutex>
#ifdef Q_OS_WIN
#include <userenv.h>
#else
#include <csignal>
#include <fcntl.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#endif

enum { NoMedia, PictureFile, VideoFile, SoundFile };
static int media_kind(const QString &name)
{
    static const QHash<QString, int> all = [] {
        QHash<QString, int> h;
        for (const char *e : {"png", "jpg", "jpeg", "jfif", "gif", "webp", "bmp", "tif", "tiff", "avif", "apng"}) h[e] = PictureFile;
        for (const char *e : {"mp4", "m4v", "mov", "mkv", "webm", "avi", "wmv", "flv", "mpg", "mpeg", "ts", "m2ts", "mts", "3gp", "ogv", "vob"}) h[e] = VideoFile;
        for (const char *e : {"mp3", "ogg", "oga", "opus", "wav", "flac", "m4a", "aac", "wma", "aif", "aiff", "amr"}) h[e] = SoundFile;
        return h;
    }();
    return all.value(QFileInfo(name).suffix().toLower());
}
static bool show_media() { static QSettings f("enlace", "enlace"); return f.value("media/show", true).toBool(); }

// Memory that this program and enlace-media both see.
class Shared {
public:
    uchar *map = nullptr;
    size_t size;
#ifdef Q_OS_WIN
    HANDLE of;
    explicit Shared(size_t n) : size(n)
    {
        SECURITY_ATTRIBUTES a{sizeof a, nullptr, TRUE};
        of = CreateFileMappingW(INVALID_HANDLE_VALUE, &a, PAGE_READWRITE, DWORD(quint64(n) >> 32), DWORD(n), nullptr);
        if (of) map = static_cast<uchar *>(MapViewOfFile(of, FILE_MAP_WRITE, 0, 0, n));
    }
    ~Shared() { if (map) UnmapViewOfFile(map); if (of) CloseHandle(of); }
#else
    int of;
    explicit Shared(size_t n) : size(n), of(::memfd_create("enlace-media", MFD_CLOEXEC | MFD_ALLOW_SEALING))
    {
        // it can never become smaller under this program
        if (of < 0 || ::ftruncate(of, off_t(n)) || ::fcntl(of, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL)) return;
        void *p = ::mmap(nullptr, n, PROT_READ | PROT_WRITE, MAP_SHARED, of, 0);
        if (p != MAP_FAILED) map = static_cast<uchar *>(p);
    }
    ~Shared() { if (map) ::munmap(map, size); if (of >= 0) ::close(of); }
#endif
    Shared(const Shared &) = delete;
};

// One enlace-media with one file open.
class Helper {
    std::mutex lock;
#ifdef Q_OS_WIN
    HANDLE process = nullptr, job = nullptr, to = nullptr, from = nullptr;
    bool write(const void *p, DWORD n) { DWORD k; return WriteFile(to, p, n, &k, nullptr) && k == n; }
    static PSID alone() // who it runs as: somebody who may do nothing
    {
        static PSID who = [] {
            PSID s = nullptr;
            if (FAILED(CreateAppContainerProfile(L"Kxinha.Elo.Media", L"Elo", L"Opens the pictures and videos of the chat", nullptr, 0, &s)) &&
                FAILED(DeriveAppContainerSidFromAppContainerName(L"Kxinha.Elo.Media", &s))) s = nullptr;
            return s;
        }();
        return who;
    }
#else
    pid_t pid = 0;
    int fd = -1;
    bool write(const void *p, size_t n) { return ::send(fd, p, n, MSG_NOSIGNAL) == ssize_t(n); }
#endif
public:
    std::atomic<qint64> asked{0}; // since when it owes an answer
    ~Helper() { close(); }
    static qint64 ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    bool read(void *p, size_t n)
    {
        for (char *b = static_cast<char *>(p); n;) {
#ifdef Q_OS_WIN
            DWORD k = 0;
            if (!ReadFile(from, b, DWORD(n), &k, nullptr) || !k) return false;
#else
            ssize_t k = ::recv(fd, b, n, 0);
            if (k < 0 && errno == EINTR) continue;
            if (k <= 0) return false;
#endif
            b += k, n -= size_t(k);
        }
        return true;
    }
    bool hear(media_say &s) { bool ok = read(&s, sizeof s); asked = 0; return ok; }
    bool ask(const media_ask &q, media_say &s) { asked = ms(); return write(&q, sizeof q) && hear(s); }
    static QString program()
    {
#ifdef Q_OS_WIN
        return QCoreApplication::applicationDirPath() + "/elo-media.exe";
#else
        return QCoreApplication::applicationDirPath() + "/enlace-media";
#endif
    }
    // from any thread: whoever waits for an answer gets none
    void kill()
    {
        std::lock_guard<std::mutex> g(lock);
#ifdef Q_OS_WIN
        if (process) TerminateProcess(process, 1);
#else
        if (pid > 0) ::kill(pid, SIGKILL);
#endif
    }
    void close()
    {
        kill();
        std::lock_guard<std::mutex> g(lock);
#ifdef Q_OS_WIN
        for (HANDLE *h : {&process, &job, &to, &from}) if (*h) CloseHandle(*h), *h = nullptr;
#else
        if (pid > 0) while (::waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
        if (fd >= 0) ::close(fd);
        pid = 0, fd = -1;
#endif
    }
    bool open(const QString &path, const Shared &mem)
    {
        QByteArray end; // what kind of file it says to be, and nothing else of its name
        for (QChar c : QFileInfo(path).suffix().toLower()) if (c.unicode() < 128 && c.isLetterOrNumber()) end += char(c.unicode());
        const QByteArray slot = QByteArray::number(qulonglong(mem.size / MEDIA_SLOTS)), kind = "x." + end.left(8);
#ifdef Q_OS_WIN
        SECURITY_ATTRIBUTES a{sizeof a, nullptr, TRUE};
        SECURITY_CAPABILITIES none{alone(), nullptr, 0, 0};
        DWORD children = PROCESS_CREATION_CHILD_PROCESS_RESTRICTED;
        DWORD64 less = PROCESS_CREATION_MITIGATION_POLICY_WIN32K_SYSTEM_CALL_DISABLE_ALWAYS_ON;
        STARTUPINFOEXW si{};
        PROCESS_INFORMATION pi{};
        SIZE_T n = 0;
        if (!none.AppContainerSid) return false; // never without it
        HANDLE in = nullptr, out = nullptr, file = CreateFileW(reinterpret_cast<const wchar_t *>(whole_path(path).utf16()), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &a, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        bool ok = GetFileType(file) == FILE_TYPE_DISK && CreatePipe(&in, &to, &a, 0) && CreatePipe(&from, &out, &a, 1 << 18);
        if (ok) SetHandleInformation(to, HANDLE_FLAG_INHERIT, 0), SetHandleInformation(from, HANDLE_FLAG_INHERIT, 0);
        HANDLE these[] = {in, out, file, mem.of};
        InitializeProcThreadAttributeList(nullptr, 4, 0, &n);
        std::vector<char> room(n);
        auto *l = si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(room.data());
        si.StartupInfo.cb = sizeof si, si.StartupInfo.dwFlags = STARTF_USESTDHANDLES, si.StartupInfo.hStdInput = in, si.StartupInfo.hStdOutput = out;
        ok = ok && InitializeProcThreadAttributeList(l, 4, 0, &n);
        if (ok) {
            ok = UpdateProcThreadAttribute(l, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, these, sizeof these, nullptr, nullptr) &&
                 UpdateProcThreadAttribute(l, 0, PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES, &none, sizeof none, nullptr, nullptr) &&
                 UpdateProcThreadAttribute(l, 0, PROC_THREAD_ATTRIBUTE_CHILD_PROCESS_POLICY, &children, sizeof children, nullptr, nullptr) &&
                 UpdateProcThreadAttribute(l, 0, PROC_THREAD_ATTRIBUTE_MITIGATION_POLICY, &less, sizeof less, nullptr, nullptr);
            QString exe = QDir::toNativeSeparators(program());
            QString line = QString("\"%1\" %2 %3 %4 %5").arg(exe).arg(quintptr(file)).arg(quintptr(mem.of)).arg(QString::fromLatin1(slot), QString::fromLatin1(kind));
            std::vector<wchar_t> text(size_t(line.size()) + 1);
            line.toWCharArray(text.data());
            ok = ok && CreateProcessW(reinterpret_cast<const wchar_t *>(exe.utf16()), text.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT | DETACHED_PROCESS | CREATE_SUSPENDED, nullptr, nullptr, &si.StartupInfo, &pi);
            DeleteProcThreadAttributeList(l);
        }
        for (HANDLE h : {in, out, file}) if (h) CloseHandle(h);
        if (!ok) return false;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION most{};
        most.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_ACTIVE_PROCESS | JOB_OBJECT_LIMIT_PROCESS_MEMORY | JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
        most.BasicLimitInformation.ActiveProcessLimit = 1, most.ProcessMemoryLimit = SIZE_T(sizeof(void *) > 4 ? 3000u : 1400u) << 20;
        std::lock_guard<std::mutex> g(lock);
        process = pi.hProcess, job = CreateJobObjectW(nullptr, nullptr);
        ok = job && SetInformationJobObject(job, JobObjectExtendedLimitInformation, &most, sizeof most) && AssignProcessToJobObject(job, process);
        if (ok) ResumeThread(pi.hThread);
        else TerminateProcess(process, 1);
        CloseHandle(pi.hThread);
        return asked = ms(), ok;
#else
        struct stat st;
        int s[2], file = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY);
        if (file < 0) return false;
        // far from 0 to 4, where they go in the other process
        int far = ::fcntl(file, F_DUPFD_CLOEXEC, 10), shared = ::fcntl(mem.of, F_DUPFD_CLOEXEC, 10);
        ::close(file);
        if (far < 0 || shared < 0 || ::fstat(far, &st) || !S_ISREG(st.st_mode) || ::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, s)) return ::close(far), ::close(shared), false;
        int other = ::fcntl(s[1], F_DUPFD_CLOEXEC, 10);
        ::close(s[1]);
        posix_spawn_file_actions_t f;
        posix_spawnattr_t a;
        sigset_t none, every;
        sigemptyset(&none), sigfillset(&every);
        posix_spawn_file_actions_init(&f), posix_spawnattr_init(&a);
        posix_spawn_file_actions_adddup2(&f, other, 0), posix_spawn_file_actions_adddup2(&f, other, 1), posix_spawn_file_actions_addopen(&f, 2, "/dev/null", O_WRONLY, 0);
        posix_spawn_file_actions_adddup2(&f, far, 3), posix_spawn_file_actions_adddup2(&f, shared, 4);
        posix_spawnattr_setflags(&a, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF), posix_spawnattr_setsigmask(&a, &none), posix_spawnattr_setsigdefault(&a, &every);
        const QByteArray exe = QFile::encodeName(program());
        const char *args[] = {"enlace-media", "3", "4", slot.constData(), kind.constData(), nullptr}, *env[] = {nullptr};
        pid_t p = 0;
        int e = ::posix_spawn(&p, exe.constData(), &f, &a, const_cast<char **>(args), const_cast<char **>(env));
        posix_spawn_file_actions_destroy(&f), posix_spawnattr_destroy(&a);
        for (int x : {far, shared, other}) ::close(x);
        std::lock_guard<std::mutex> g(lock);
        fd = s[0], pid = e ? 0 : p, asked = ms();
        return !e;
#endif
    }
};

struct MediaInfo {
    int w = 0, h = 0;
    qint64 lasts = 0;        // microseconds; 0: nobody knows
    uint flags = 0;
    bool has(uint f) const { return flags & f; }
    QSize size() const { return {w, h}; }
};
// A file while it is open. Its thread asks for what comes next and keeps a
// little ahead; the interface takes the picture whose time has come.
class Reel : public std::enable_shared_from_this<Reel> {
public:
    // before run()
    QString path;
    QSize most;              // the largest picture, in points of the screen
    bool plays = false;      // else only what it is, and one picture
    std::string device;      // where the sound comes out
    std::function<void()> news; // in the interface: known, or it does not open
    // once it is known
    std::atomic<bool> known{false}, broken{false};
    MediaInfo info;
    QImage first;            // the one picture
    MediaSound sound;

    static void run(std::shared_ptr<Reel> r)
    {
        guard(r);
        std::thread([r] {
            if (!(r->plays ? r->play() : r->look()) && !r->stop) r->broken = true, r->tell();
            r->helper.close();
        }).detach();
    }
    void end() { news = {}, stop = true, sound.on(false), helper.kill(), wake.notify_all(); }
    // ---- what the interface asks
    void go(bool on)
    {
        std::lock_guard<std::mutex> g(lock);
        time(), going = on, sound.on(on && ready && loud()), wake.notify_all();
    }
    void to(qint64 t, bool rough = false)
    {
        std::lock_guard<std::mutex> g(lock);
        jump = held = qMax<qint64>(0, t), near = rough, done = false, wake.notify_all();
    }
    void size(QSize s) // of the pictures from now on
    {
        std::lock_guard<std::mutex> g(lock);
        if (s == want) return;
        want = s;
        if (known && ready && (!going || done) && info.has(MEDIA_VIDEO)) jump = held, near = false, wake.notify_all();
    }
    qint64 now() { std::lock_guard<std::mutex> g(lock); return time(); }
    bool over() { std::lock_guard<std::mutex> g(lock); return done; }
    bool still() { std::lock_guard<std::mutex> g(lock); return alone; } // an animation with one picture
    bool moving() { std::lock_guard<std::mutex> g(lock); return jump >= 0 || (fresh && !no_picture && !broken); } // the picture of a new place is still to come
    // takes the picture of this moment; how many ms until the next one
    int step(bool &changed)
    {
        std::lock_guard<std::mutex> g(lock);
        qint64 t = time();
        changed = false;
        while (!line.empty() && (fresh || line.front().at <= t)) changed = true, fresh = false, shown = line.front(), line.pop_front();
        if (changed) wake.notify_all();
        if (ready && jump < 0 && no_picture && line.empty() && (no_sound || !info.has(MEDIA_AUDIO)) && !sound.held() && t >= last) done = true, going = false;
        return !line.empty() && going && ready ? int(qBound(qint64(1), (line.front().at - t) / 1000, qint64(100))) : 10;
    }
    // what is to be seen now; only the interface changes it
    QImage picture() const { return shown.slot < 0 ? QImage() : QImage(mem->map + size_t(shown.slot) * slot(), shown.w, shown.h, shown.w * 4, format()); }
private:
    struct Shot { qint64 at = 0; int slot = -1, w = 0, h = 0; };
    std::mutex lock;
    std::condition_variable wake;
    std::atomic<bool> stop{false};
    std::shared_ptr<Shared> mem;
    Helper helper;
    std::deque<Shot> line;
    Shot shown;
    QSize want;
    bool going = false, ready = false, fresh = true, done = false, near = false, alone = false, no_picture = false, no_sound = false, based = false;
    qint64 jump = -1, held = 0, last = 0, base = 0, turn = 0; // turn: when this round of an animation began
    std::chrono::steady_clock::time_point tick = std::chrono::steady_clock::now();
    size_t slot() const { return mem->size / MEDIA_SLOTS; }
    QImage::Format format() const { return info.has(MEDIA_ALPHA) ? QImage::Format_ARGB32 : QImage::Format_RGB32; }
    bool loud() const { return info.has(MEDIA_AUDIO) && based && held >= base; }
    // with the lock: what time it is in the file. The sound says it, else the clock.
    qint64 time()
    {
        auto n = std::chrono::steady_clock::now();
        qint64 since = std::chrono::duration_cast<std::chrono::microseconds>(n - tick).count();
        tick = n;
        if (!going || !ready || jump >= 0) return held;
        if (loud() && (!no_sound || sound.held())) held = qMax(held, base + qint64(sound.heard()));
        else {
            held += since;
            if (loud()) sound.on(true);
        }
        return held;
    }
    void tell()
    {
        if (auto *a = QCoreApplication::instance()) QMetaObject::invokeMethod(a, [r = shared_from_this()] { if (r->news) r->news(); }, Qt::QueuedConnection);
    }
    // one that does not answer is ended, and counts as a file that does not open
    static void guard(const std::shared_ptr<Reel> &r)
    {
        static std::vector<std::weak_ptr<Reel>> all;
        static QTimer *t = nullptr;
        all.push_back(r);
        if (!t) t = new QTimer(qApp), QObject::connect(t, &QTimer::timeout, qApp, [] {
            for (size_t k = all.size(); k-- > 0;) {
                auto x = all[k].lock();
                qint64 a = x ? x->helper.asked.load() : 0;
                if (!x) all.erase(all.begin() + qsizetype(k));
                else if (a && Helper::ms() - a > 15000) x->helper.kill();
            }
            if (all.empty()) t->stop();
        }), QObject::connect(t, &QObject::destroyed, [] { t = nullptr; });
        t->start(1000);
    }
    bool begin() // opens it and hears what it is; nothing of what it says is believed
    {
        media_say s;
        mem = std::make_shared<Shared>(size_t(most.width()) * size_t(most.height()) * 4 * MEDIA_SLOTS);
        if (!mem->map || !helper.open(path, *mem) || !helper.hear(s) || s.what != 'I') return false;
        info.flags = s.flags & (MEDIA_VIDEO | MEDIA_AUDIO | MEDIA_LOOPS | MEDIA_STILL | MEDIA_ALPHA), info.lasts = qBound(qint64(0), qint64(s.at), qint64(1000) * 3600 * 1000000);
        if (info.has(MEDIA_VIDEO)) info.w = int(s.w), info.h = int(s.h);
        return info.has(MEDIA_VIDEO) ? s.w > 0 && s.h > 0 && s.w < 70000 && s.h < 70000 : info.has(MEDIA_AUDIO);
    }
    // 1 a picture, 0 the end or not now (said says which), -1 it fell
    int ask(int in, QSize z, qint64 at, media_say &s)
    {
        if (!helper.ask({'V', uint32_t(in), uint32_t(z.width()), uint32_t(z.height()), at}, s)) return -1;
        if (s.what == 'V') return s.slot == uint32_t(in) && s.w == uint32_t(z.width()) && s.h == uint32_t(z.height()) ? 1 : -1;
        return s.what == 'e' || s.what == 'w' ? 0 : -1;
    }
    static bool dark(const QImage &i)
    {
        int n = 0, sum = 0;
        for (int y = 0; y < i.height(); y += 7) for (int x = 0; x < i.width(); x += 7) n++, sum += qGray(i.pixel(x, y));
        return n && sum / n < 14;
    }
    bool look()
    {
        media_say s;
        if (!begin()) return false;
        if (info.has(MEDIA_VIDEO)) {
            QSize z = inside(info.size(), most);
            int r = ask(0, z, 0, s);
            if (r > 0) first = QImage(mem->map, z.width(), z.height(), z.width() * 4, format()).copy();
            if (r > 0 && !info.has(MEDIA_STILL | MEDIA_LOOPS) && dark(first)) { // many videos begin in the dark
                if (helper.ask({'S', 0, 0, 0, qBound(qint64(0), info.lasts / 10, qint64(3000000))}, s) && s.what == 'S' && ask(0, z, 0, s) > 0) first = QImage(mem->map, z.width(), z.height(), z.width() * 4, format()).copy();
            }
            if (first.isNull()) {
                if (!info.has(MEDIA_AUDIO)) return false;
                info.flags = MEDIA_AUDIO;
            } else first = std::move(first).convertToFormat(info.has(MEDIA_ALPHA) ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
        }
        known = true, tell();
        return true;
    }
    bool play()
    {
        media_say s;
        std::vector<int16_t> pcm(MEDIA_RATE / 10 * 2);
        if (!begin()) return false;
        bool hears = info.has(MEDIA_AUDIO) && !info.has(MEDIA_LOOPS) && sound.play(device);
        if (!hears) info.flags &= ~uint(MEDIA_AUDIO); // without a sound card the time still goes on
        const qint64 whole = hears || info.has(MEDIA_VIDEO) ? 0 : info.lasts;
        int seen = 0; // pictures of this round
        bool wait = false;
        std::unique_lock<std::mutex> g(lock);
        no_picture = !info.has(MEDIA_VIDEO), no_sound = !hears, last = whole, known = true, tick = std::chrono::steady_clock::now();
        if (want.isEmpty()) want = inside(info.size(), most);
        while (!stop) {
            if (jump >= 0) {
                qint64 t = std::exchange(jump, -1);
                uint32_t rough = near;
                ready = based = false, fresh = true, line.clear(), sound.on(false), g.unlock();
                if (!helper.ask({'S', rough, 0, 0, t}, s) || s.what != 'S') return false;
                g.lock();
                if (jump >= 0) continue; // already somewhere else
                sound.empty(), turn = 0, last = qMax(t, whole), seen = 0, wait = false;
                no_picture = !info.has(MEDIA_VIDEO), no_sound = !hears;
                continue;
            }
            if (!ready && (no_picture || !line.empty()) && (no_sound || sound.held() >= MEDIA_RATE / 8)) ready = true, tick = std::chrono::steady_clock::now(), sound.on(going && loud());
            unsigned room = hears && !no_sound ? sound.room() : 0;
            bool hear = room >= MEDIA_RATE / 20, see = !no_picture && int(line.size()) < MEDIA_SLOTS - 1 && !wait;
            if (hear && see && sound.held() > MEDIA_RATE / 5) hear = false; // the picture first, as long as the sound does not run out
            if (hear) {
                g.unlock();
                uint32_t n = qMin<uint32_t>(room, MEDIA_RATE / 10);
                if (!helper.ask({'A', 0, n, 0, 0}, s) || (s.what != 'A' && s.what != 'E') || (s.what == 'A' && (s.w > n || s.size != s.w * 4 || (s.w && !helper.read(pcm.data(), s.size))))) return false;
                g.lock(), wait = false;
                if (jump >= 0) continue;
                if (s.what == 'E') no_sound = true;
                else if (s.w) {
                    if (!based) based = true, base = qMax<qint64>(0, s.at);
                    sound.put(pcm.data(), s.w), last = qMax(last, info.has(MEDIA_VIDEO) ? 0 : base);
                }
                if (no_picture) wake.notify_all();
                continue;
            }
            if (see) {
                int in = 0;
                auto taken = [&](int k) { return shown.slot == k || std::any_of(line.begin(), line.end(), [k](const Shot &x) { return x.slot == k; }); };
                while (in < MEDIA_SLOTS && taken(in)) in++;
                if (in < MEDIA_SLOTS) {
                    QSize z = want;
                    qint64 at = going && ready && !info.has(MEDIA_LOOPS) ? qMax<qint64>(0, time() - turn) : 0; // a slow PC leaves some out
                    if (size_t(z.width()) * size_t(z.height()) * 4 > slot() || z.isEmpty()) z = inside(info.size(), most);
                    g.unlock();
                    int r = ask(in, z, at, s);
                    if (r < 0) return false;
                    g.lock();
                    if (jump >= 0) continue;
                    if (r) line.push_back({turn + s.at, in, z.width(), z.height()}), seen++;
                    else if (s.what == 'w') wait = true;
                    else if (info.has(MEDIA_LOOPS) && seen > 1 && s.at > 0) { // and again
                        turn += s.at, seen = 0, g.unlock();
                        if (!helper.ask({'S', 0, 0, 0, 0}, s) || s.what != 'S') return false;
                        g.lock();
                    } else no_picture = true, alone = info.has(MEDIA_LOOPS), last = turn + s.at;
                    continue;
                }
            }
            wait = false, wake.wait_for(g, std::chrono::milliseconds(going ? 15 : 500));
        }
        return true;
    }
public:
    static std::shared_ptr<Reel> make(const QString &path, QSize most) { auto r = std::make_shared<Reel>(); r->path = path, r->most = most.expandedTo({16, 16}); return r; }
    // as large as it fits there, with its shape
    static QSize inside(QSize s, QSize most, bool grow = false)
    {
        if (grow || s.width() > most.width() || s.height() > most.height()) s.scale(most, Qt::KeepAspectRatio);
        return s.expandedTo({2, 2}).boundedTo(most.expandedTo({2, 2}));
    }
};

// A thin line to choose a place on: the time of a video, or how loud it is.
class Track : public QWidget {
public:
    double at = 0;
    bool down = false;
    std::function<void(double, bool)> moved; // where, and whether the person let go
    explicit Track(const QString &name) { setFixedHeight(20), setCursor(Qt::PointingHandCursor), setAccessibleName(name), setAttribute(Qt::WA_Hover), setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); }
    QSize sizeHint() const override { return {80, 20}; }
    void set(double x) { if (!down && std::abs(x - at) * width() >= .25) at = x, update(); }
    void paintEvent(QPaintEvent *) override
    {
        QPainter g(this);
        double x = 6 + (width() - 12) * qBound(0., at, 1.), y = height() / 2.;
        g.setRenderHint(QPainter::Antialiasing), g.setPen(Qt::NoPen);
        g.setBrush(QColor(255, 255, 255, 60)), g.drawRoundedRect(QRectF(6, y - 2, width() - 12, 4), 2, 2);
        g.setBrush(QColor(0xec, 0xec, 0xef)), g.drawRoundedRect(QRectF(6, y - 2, x - 6, 4), 2, 2);
        double r = down || underMouse() ? 6 : 4.5;
        g.drawEllipse(QPointF(x, y), r, r);
    }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton) down = true, here(e, false); }
    void mouseMoveEvent(QMouseEvent *e) override { if (down) here(e, false); }
    void mouseReleaseEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton && down) down = false, here(e, true); }
    void mouseDoubleClickEvent(QMouseEvent *e) override { mousePressEvent(e); }
private:
    void here(QMouseEvent *e, bool let) { at = qBound(0., (e->position().x() - 6) / qMax(1, width() - 12), 1.), update(); if (moved) moved(at, let); }
};

// What is known of the file of a message; it stays when the message is drawn again.
struct Media {
    QString path;
    int kind = NoMedia;
    bool known = false, bad = false, quiet = false; // quiet: an animation with only one picture
    MediaInfo info;
    QImage poster;
};

// It in the chat, or on the whole screen.
class MediaView : public QWidget {
public:
    std::shared_ptr<Media> m;
    QPointer<QWidget> home;               // where it belongs, while it fills the screen
    QRect spot;                           // and its place there
    std::function<void()> news;           // its shape is known, or it cannot be shown
    std::shared_ptr<Reel> reel, looking;
    QWidget *bar = new QWidget(this);
    Track *seek = new Track(T("Time", "Tempo")), *level = new Track("Volume");
    Glyph *play_ = new Glyph(Glyph::Play, {}), *speaker = new Glyph(Glyph::Speaker, {}), *full = new Glyph(Glyph::Full, {});
    QLabel *clock = label("", look::text, .85);
    QTimer beat, hide_bar, rest;
    std::unique_ptr<Awake> awake;
    QImage frame, large;                  // the last one of a reel that is gone; the picture for the whole screen
    qint64 place = 0;                     // where it stopped
    bool playing = false, muted = false, alone = false, begun = false, twice = false, drag = false;
    static QSettings &file() { static QSettings f("enlace", "enlace"); return f; }
    static MediaView *&current() { static MediaView *v = nullptr; return v; } // the one with sound
    static std::function<void()> &hush() { static std::function<void()> f; return f; } // pauses a voice message
    static constexpr int Wide = 410, Tall = 320;
    explicit MediaView(std::shared_ptr<Media> media) : m(std::move(media))
    {
        setMouseTracking(true), setAttribute(Qt::WA_Hover), setFocusPolicy(Qt::TabFocus), setCursor(Qt::PointingHandCursor), setAccessibleName(QFileInfo(m->path).fileName());
        bar->setObjectName("over"), bar->setAttribute(Qt::WA_StyledBackground), bar->setCursor(Qt::ArrowCursor), bar->hide();
        for (QWidget *w : {static_cast<QWidget *>(play_), static_cast<QWidget *>(speaker), static_cast<QWidget *>(full), static_cast<QWidget *>(seek), static_cast<QWidget *>(level), static_cast<QWidget *>(clock)}) w->setParent(bar), w->setFocusPolicy(Qt::NoFocus);
        clock->setWordWrap(false), speaker->setCheckable(true), level->setFixedWidth(64), level->at = qBound(0, file().value("media/volume", 100).toInt(), 100) / 100.;
        beat.setTimerType(Qt::PreciseTimer), beat.setSingleShot(true), hide_bar.setSingleShot(true), hide_bar.setInterval(2400), rest.setSingleShot(true), rest.setInterval(45000);
        connect(&beat, &QTimer::timeout, this, &MediaView::step);
        connect(&hide_bar, &QTimer::timeout, this, [this] { if (!playing || drag) return; bar->hide(); if (alone) setCursor(Qt::BlankCursor); });
        connect(&rest, &QTimer::timeout, this, [this] { if (!playing && !alone) let_go(); });
        connect(play_, &QAbstractButton::clicked, this, &MediaView::flip);
        connect(full, &QAbstractButton::clicked, this, [this] { fill_screen(!alone); });
        connect(speaker, &QAbstractButton::clicked, this, [this](bool on) { muted = on; if (!on && level->at < .01) level->at = .5; sounds(); });
        level->moved = [this](double, bool let) { muted = false, sounds(); if (let) file().setValue("media/volume", int(std::lround(level->at * 100))); };
        seek->moved = [this](double x, bool let) {
            qint64 t = qint64(x * double(m->info.lasts));
            if (!drag) drag = true, open(), reel->go(false);
            place = t, reel->to(t, !let), begun = true;
            if (let) drag = false, reel->go(playing);
            tell_time(), beat.start(1);
        };
        sounds();
        if (m->known) lay();
    }
    ~MediaView() override
    {
        if (current() == this) current() = nullptr;
        for (auto &r : {reel, looking}) if (r) r->end();
        if (looking) looks()--, QTimer::singleShot(0, qApp, &MediaView::next_look);
    }
    bool animates() const { return m->info.has(MEDIA_LOOPS); }
    bool is_picture() const { return m->info.has(MEDIA_STILL | MEDIA_LOOPS); }
    bool is_sound() const { return !m->info.has(MEDIA_VIDEO); }
    // how large it is in a chat that has this much room
    QSize shape(int most) const
    {
        if (is_sound()) return {qMin(most, 320), 40};
        QSize s = Reel::inside(m->info.size(), QSize(qMin(most, int(Wide)), Tall), !is_picture() && m->info.w < 240);
        return is_picture() ? s : s.expandedTo({qMin(most, 236), 120}); // the controls have to fit
    }
    // ---------------------------------------------------- what it is
    static int &looks() { static int n = 0; return n; }
    static QList<QPointer<MediaView>> &waits() { static QList<QPointer<MediaView>> l; return l; }
    static void next_look() { while (!waits().isEmpty() && looks() < 2) if (MediaView *v = waits().takeLast()) v->look(); } // the newest first
    qreal points() const { return devicePixelRatioF(); }
    void look()
    {
        if (looking || m->bad || (m->known && (is_sound() || !m->poster.isNull()))) return;
        if (looks() >= 2) { if (!waits().contains(this)) waits() << this; return; }
        looks()++, looking = Reel::make(m->path, QSizeF(QSizeF(Wide, Tall) * points()).toSize());
        looking->news = [this] {
            auto r = std::exchange(looking, nullptr);
            bool was = m->known;
            looks()--;
            if (r->broken) m->bad = true;
            else {
                if (!was) m->info = r->info;
                m->known = true, m->poster = r->first, m->poster.setDevicePixelRatio(1), remember(m);
            }
            lay(), update(), next_look();
            if (!was && news) news();
        };
        Reel::run(looking);
    }
    // the pictures of an old chat do not all stay in memory
    static void remember(const std::shared_ptr<Media> &x)
    {
        static std::deque<std::weak_ptr<Media>> all;
        size_t sum = 0;
        all.push_front(x);
        for (size_t k = 0; k < all.size(); k++) {
            auto i = all[k].lock();
            if (i && (sum += size_t(i->poster.sizeInBytes())) > size_t(48) << 20 && k > 8) i->poster = QImage(), i.reset();
            if (!i) all.erase(all.begin() + qsizetype(k--));
        }
    }
    // ---------------------------------------------------- it plays
    QSize shows() const // in points: no larger than it helps, the rest is done when it is painted
    {
        QSize s = Reel::inside(m->info.size(), QSizeF(QSizeF(size()) * points()).toSize(), true);
        if (alone && is_picture()) return s.boundedTo(m->info.size() * 2); // a small one does not become a blur
        QSize most = QSize(1920, 1080).expandedTo(m->info.size());
        return Reel::inside(s, m->info.w < m->info.h ? most.expandedTo({1080, 1920}) : most);
    }
    void open()
    {
        if (reel) return;
        QSize most(64, 64);
        if (!is_sound()) {
            for (QScreen *s : QGuiApplication::screens()) most = most.expandedTo(QSizeF(QSizeF(s->size()) * s->devicePixelRatio()).toSize());
            most = animates() && !alone ? shows() : Reel::inside(m->info.size(), most, true).expandedTo(shows());
        }
        reel = Reel::make(m->path, most), reel->plays = true, reel->device = file().value("voice/output").toByteArray().toStdString();
        if (!is_sound()) reel->size(shows());
        reel->news = [this] { // it fell, or was not what it seemed
            if (!reel || !reel->broken) return;
            pause(), let_go(), begun = false, place = 0, tell_time(), update();
        };
        if (place) reel->to(place);
        sounds(), Reel::run(reel);
    }
    void let_go()
    {
        if (!reel) return;
        if (!is_sound()) if (QImage i = reel->picture(); !i.isNull()) frame = i.copy();
        if (!animates()) place = reel->over() ? 0 : reel->now();
        reel->end(), reel.reset(), beat.stop();
    }
    void start()
    {
        if (m->bad || !m->known) return;
        if (!animates()) {
            if (current() && current() != this) current()->pause();
            if (hush()) hush()();
            current() = this;
            if (!is_sound() && !awake) awake = std::make_unique<Awake>(T("Playing a video", "Tocando um vídeo"));
        }
        if (reel && reel->broken) let_go();
        if (reel && reel->over()) place = 0, reel->to(0);
        begun = playing = true, open(), reel->go(true), rest.stop(), beat.start(1), names();
        if (!animates()) wake();
    }
    void pause()
    {
        playing = false, awake.reset(), names();
        if (reel) reel->go(false), rest.start();
        if (!is_picture()) bar->setVisible(begun || is_sound()), hide_bar.stop(), setCursor(alone ? Qt::ArrowCursor : Qt::PointingHandCursor);
        update();
    }
    void flip() { playing ? pause() : start(); }
    bool in_sight() const { return isVisible() && window()->isActiveWindow() && !window()->isMinimized() && (alone || !visibleRegion().isEmpty()); }
    void step()
    {
        if (!reel) return;
        if (animates() && !in_sight()) return let_go(), playing = false, update(); // it starts again when it is seen
        bool changed = false;
        int next = reel->step(changed);
        if (changed) update();
        if (!animates() && !drag) {
            place = reel->now(), tell_time();
            if (playing && reel->over()) place = 0, begun = is_sound(), pause(), tell_time(), alone ? wake() : is_sound() ? void() : bar->hide();
        }
        if (animates() && reel->still()) return m->quiet = true, playing = false, let_go();
        if (playing || drag || reel->moving()) beat.start(next);
    }
    void sounds()
    {
        int v = muted ? 0 : int(std::lround(level->at * 100));
        if (reel) reel->sound.volume = v;
        speaker->setChecked(!v), speaker->setToolTip(v ? T("Mute", "Silenciar") : T("Turn the sound on", "Ligar o som")), speaker->setAccessibleName(speaker->toolTip()), speaker->update();
    }
    static QString time_of(qint64 us)
    {
        qint64 s = us / 1000000;
        return s < 3600 ? QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0')) : QString("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
    }
    void tell_time()
    {
        qint64 n = m->info.lasts;
        QString t = n > 0 ? time_of(qMin(place, n)) + " / " + time_of(n) : time_of(place);
        if (clock->text() != t) clock->setText(t);
        seek->set(n > 0 ? double(place) / double(n) : 0);
    }
    // ---------------------------------------------------- how it looks
    void names()
    {
        play_->what = playing ? Glyph::Pause : Glyph::Play, play_->setToolTip(playing ? T("Pause", "Pausar") : T("Play", "Tocar")), play_->setAccessibleName(play_->toolTip()), play_->update();
        full->setToolTip(alone ? T("Leave full screen", "Sair da tela cheia") : T("Full screen", "Tela cheia")), full->setAccessibleName(full->toolTip());
    }
    void lay() // the controls that this kind of file has
    {
        if (!m->known || bar->layout()) return;
        QVBoxLayout *v = new QVBoxLayout(bar);
        auto *h = new QHBoxLayout;
        v->setContentsMargins(4, 2, 4, 2), v->setSpacing(0), h->setSpacing(3), h->setContentsMargins(0, 0, 0, 0);
        bool loud = m->info.has(MEDIA_AUDIO);
        if (is_sound()) {
            v->setContentsMargins(0, 0, 6, 0), play_->setFixedSize(34, 34), level->setFixedWidth(52);
            h->addWidget(play_), h->addWidget(seek, 1), h->addWidget(clock), h->addWidget(speaker), h->addWidget(level), full->hide();
            bar->show();
        } else {
            bar->setStyleSheet("QWidget#over { background: rgba(24,25,28,225); border-radius: 10px; }");
            v->addWidget(seek), h->addWidget(play_), h->addWidget(clock), h->addStretch(), h->addWidget(speaker), h->addWidget(level), h->addWidget(full);
        }
        v->addLayout(h);
        if (!loud) speaker->hide(), level->hide();
        if (m->info.lasts <= 0) seek->setEnabled(false);
        names(), tell_time(), arrange();
    }
    void arrange()
    {
        if (is_sound()) return bar->setGeometry(rect());
        int w = alone ? qMin(width() - 40, 760) : width() - 12, h = 54;
        bar->setGeometry((width() - w) / 2, height() - h - (alone ? 18 : 6), w, h);
    }
    void wake()
    {
        if (is_picture() || is_sound() || !m->known) return;
        if (alone) setCursor(Qt::ArrowCursor);
        if (!begun) return;
        bar->show(), arrange();
        playing ? hide_bar.start() : hide_bar.stop();
    }
    // the window came to the front, or the chat was moved
    void seen() { if (animates() && !playing && !m->quiet && in_sight()) start(); }
    void rest_at(const QRect &r) { spot = r; if (!alone) setGeometry(r); }
    void fill_screen(bool on)
    {
        if (on == alone) return;
        alone = on, twice = false, names();
        if (on) {
            QScreen *s = screen();
            home = parentWidget();
            if (animates()) let_go(), playing = false;
            setParent(nullptr, Qt::Window), setWindowTitle(QFileInfo(m->path).fileName()), setGeometry(s->geometry()), showFullScreen(), activateWindow(), setFocus();
            if (m->info.has(MEDIA_STILL)) {
                auto r = Reel::make(m->path, Reel::inside(m->info.size(), QSizeF(QSizeF(s->size()) * s->devicePixelRatio()).toSize()));
                r->news = [w = QPointer<MediaView>(this), k = r.get()] { if (w && w->alone && !k->broken) w->large = k->first, w->update(); };
                Reel::run(r);
            }
            wake();
        } else {
            large = QImage(), hide();
            if (animates()) let_go(), playing = false;
            if (!home) return deleteLater();
            setParent(home), setGeometry(spot), setCursor(Qt::PointingHandCursor), show(), home->window()->activateWindow();
            if (!is_picture() && !playing) bar->setVisible(begun), rest.start();
        }
        if (animates()) QTimer::singleShot(0, this, &MediaView::seen);
    }
    void resizeEvent(QResizeEvent *) override
    {
        arrange();
        if (reel && !is_sound()) reel->size(shows()), beat.start(1);
    }
    void showEvent(QShowEvent *) override { look(), seen(); }
    void closeEvent(QCloseEvent *e) override { if (alone) e->ignore(), fill_screen(false); }
    bool event(QEvent *e) override
    {
        if (e->type() == QEvent::WindowActivate) QTimer::singleShot(0, this, &MediaView::seen);
        return QWidget::event(e);
    }
    void enterEvent(QEnterEvent *) override { wake(), seen(); }
    void leaveEvent(QEvent *) override { if (!alone && playing && !is_sound() && !drag) bar->hide(); }
    void mouseMoveEvent(QMouseEvent *) override { if (!is_sound()) wake(); }
    void mousePressEvent(QMouseEvent *e) override { e->accept(); }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton || std::exchange(twice, false) || !m->known || is_sound() || !rect().contains(e->position().toPoint())) return;
        is_picture() ? fill_screen(!alone) : flip();
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override // the first of the two clicks already did something
    {
        if (e->button() != Qt::LeftButton || !m->known || is_picture() || is_sound()) return;
        flip(), fill_screen(!alone), twice = true;
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        int k = e->key();
        if (!alone) {
            if (m->known && (k == Qt::Key_Space || k == Qt::Key_Return || k == Qt::Key_Enter)) return is_picture() ? fill_screen(true) : flip();
            return QWidget::keyPressEvent(e);
        }
        auto by = [this](qint64 us) { place = qBound(qint64(0), place + us, qMax(qint64(0), m->info.lasts - 100000)), open(), reel->to(place), tell_time(), beat.start(1), wake(); };
        if (k == Qt::Key_Escape || k == Qt::Key_F || k == Qt::Key_F11) fill_screen(false);
        else if (is_picture()) QWidget::keyPressEvent(e);
        else if (k == Qt::Key_Space || k == Qt::Key_K || k == Qt::Key_MediaTogglePlayPause) flip();
        else if (k == Qt::Key_M) speaker->click(), wake();
        else if (k == Qt::Key_Left || k == Qt::Key_Right) { if (m->info.lasts > 0) by(k == Qt::Key_Left ? -5000000 : 5000000); }
        else if (k == Qt::Key_Up || k == Qt::Key_Down) level->at = qBound(0., level->at + (k == Qt::Key_Up ? .05 : -.05), 1.), level->update(), level->moved(level->at, true), wake();
        else QWidget::keyPressEvent(e);
    }
    void paintEvent(QPaintEvent *) override
    {
        if (!m->known) return look();
        QPainter g(this);
        auto ring = [&] { if (hasFocus() && !alone) g.setBrush(Qt::NoBrush), g.setPen(QPen(look::soft, 1.5)), g.drawRoundedRect(QRectF(rect()).adjusted(.8, .8, -.8, -.8), 9, 9); };
        if (is_sound()) return g.setRenderHint(QPainter::Antialiasing), ring();
        QImage i = reel ? reel->picture() : QImage();
        if (i.isNull()) i = !large.isNull() ? large : !frame.isNull() && (begun || animates()) ? frame : m->poster;
        if (i.isNull()) look();
        seen();
        if (alone) g.fillRect(rect(), Qt::black);
        qreal k = points();
        QSizeF s = QSizeF(m->info.size()).scaled(QSizeF(size()), Qt::KeepAspectRatio);
        if (alone && is_picture() && s.width() * k > m->info.w * 2) s = QSizeF(m->info.size()) * 2 / k;
        QRectF r(std::floor((width() - s.width()) / 2 * k) / k, std::floor((height() - s.height()) / 2 * k) / k, s.width(), s.height());
        bool exact = std::abs(i.width() - r.width() * k) < 1.5 && std::abs(i.height() - r.height() * k) < 1.5;
        if (exact) r.setSize(QSizeF(i.width() / k, i.height() / k));
        g.setRenderHint(QPainter::Antialiasing), g.setRenderHint(QPainter::SmoothPixmapTransform, !exact), g.setPen(Qt::NoPen);
        if (!alone && !is_picture()) g.setBrush(QColor(0x0d, 0x0e, 0x10)), g.drawRoundedRect(rect(), 9, 9);
        if (!i.isNull()) {
            if (alone) g.drawImage(r, i);
            else { // with round corners, in one go
                QBrush b(i);
                b.setTransform(QTransform::fromTranslate(r.x(), r.y()).scale(r.width() / i.width(), r.height() / i.height()));
                double c = qMin(9., qMin(r.width(), r.height()) / 4);
                g.setBrush(b), r.height() < height() - 2 || r.width() < width() - 2 ? g.drawRect(r) : g.drawRoundedRect(r, c, c);
            }
        }
        if (!is_picture() && !begun) { // an invitation to play it
            QPointF c(width() / 2., height() / 2.);
            double d = alone ? 38 : 25;
            g.setBrush(underMouse() ? QColor(24, 25, 28, 240) : QColor(24, 25, 28, 200)), g.drawEllipse(c, d, d);
            g.setBrush(look::text), g.drawPolygon(QPolygonF{c + QPointF(-d * .28, -d * .42), c + QPointF(d * .46, 0), c + QPointF(-d * .28, d * .42)});
            if (m->info.lasts > 0) {
                QFont f = sized(font(), .8, true);
                QString t = time_of(m->info.lasts);
                QRectF p(8, height() - 28, QFontMetrics(f).horizontalAdvance(t) + 14, 20);
                g.setBrush(QColor(24, 25, 28, 215)), g.drawRoundedRect(p, 6, 6), g.setFont(f), g.setPen(look::text), g.drawText(p, Qt::AlignCenter, t);
            }
        }
        ring();
    }
};
