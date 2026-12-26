// The screen of a friend, live. The offer and the answer travel like those of
// a file (chat.h). Then the window of who shares calls the window of who
// watches over TCP, inside the tunnel, and says the password it got. After it:
//   type[1] length[4] body     V the end of a picture, v a part of it before,
//                              A 20 ms of sound, H still here
// and back one 'a' for every picture that was shown. Those answers tell how
// far behind the friend is: the picture gets simpler, or some are left out,
// before it gets late. Included by chat_ui.h.
#ifdef Q_OS_WIN
#include <ws2tcpip.h>
#else
#include <QtDBus/QDBusConnection>
#include <QtDBus/QDBusMessage>
#include <QtDBus/QDBusReply>
#include <netinet/tcp.h>
#endif

struct ScreenJob : Job {
    int height = 1080, fps = 30;       // the most that goes out
    ScreenSound sound;
    std::atomic<int> kbit{0}, w{0}, h{0}, rate{0}; // what is going on, for the person
    // who watches: the newest picture, as large as its window
    std::mutex lock;
    QImage image;
    std::atomic<int> view_w{1280}, view_h{720};
    std::atomic<bool> told{false};
    QPointer<QWidget> view;            // only touched by the thread of the interface
};
static void quick(int fd)
{
    int on = 1;
    ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char *>(&on), sizeof on);
}
static qint64 ticks()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static constexpr int Slice = 16384, Silence = 15000, PictureMost = 8 << 20;

// What goes out: sound first, then the picture in slices, so that a large one
// never holds the sound back.
class Outlet {
public:
    std::atomic<bool> dead{false};
    void sound(const uint8_t *b, int n)
    {
        std::lock_guard<std::mutex> g(lock);
        if (small.size() > 50) small.pop_front(); // a second of it: the connection stopped
        small.push_back(pack('A', reinterpret_cast<const char *>(b), n)), news.notify_one();
    }
    void beat() { std::lock_guard<std::mutex> g(lock); small.push_back(pack('H', nullptr, 0)), news.notify_one(); }
    void picture(std::vector<uint8_t> &b) { std::lock_guard<std::mutex> g(lock); large.swap(b), at = 0, news.notify_one(); }
    bool idle() { std::lock_guard<std::mutex> g(lock); return at >= large.size(); }
    void run(int fd, ScreenJob &j)
    {
        while (!j.stop && !dead) {
            QByteArray out;
            {
                std::unique_lock<std::mutex> l(lock);
                if (!news.wait_for(l, std::chrono::milliseconds(100), [this] { return !small.empty() || at < large.size(); })) continue;
                if (!small.empty()) out = std::move(small.front()), small.pop_front();
                else {
                    size_t n = qMin<size_t>(Slice, large.size() - at);
                    out = pack(at + n == large.size() ? 'V' : 'v', reinterpret_cast<const char *>(large.data() + at), int(n)), at += n;
                }
            }
            if (!move_all(fd, out.data(), out.size(), true, j, Silence)) dead = true;
            else j.done += out.size();
        }
    }
private:
    static QByteArray pack(char type, const char *b, int n)
    {
        QByteArray o(5, type);
        qToBigEndian<quint32>(quint32(n), o.data() + 1);
        return n ? o.append(b, n) : o;
    }
    std::mutex lock;
    std::condition_variable news;
    std::deque<QByteArray> small;
    std::vector<uint8_t> large;
    size_t at = 0;
};
// How much fits through the connection, learned from the answers.
class Pace {
public:
    int kbit, most;
    Pace(int height, int fps) { most = int(height * qint64(height) * 16 / 9 * fps / 1000 / 8) + 2000, most = qBound(3000, most, 40000), kbit = qMin(qMax(4000, most / 4), most); }
    void other(int k, int top) { std::lock_guard<std::mutex> g(lock); kbit = k, most = top, started = hold = 0, skipped = 0, worst = 0; } // a lighter picture from now on
    void sent() { std::lock_guard<std::mutex> g(lock); flying.push_back(ticks()); }
    void answered()
    {
        std::lock_guard<std::mutex> g(lock);
        if (flying.empty()) return;
        double t = double(ticks() - flying.front());
        flying.pop_front();
        best = best < 0 ? t : qMin(best + .05, t), worst = qMax(worst, t - best);
    }
    qint64 oldest() { std::lock_guard<std::mutex> g(lock); return flying.empty() ? 0 : ticks() - flying.front(); }
    // the friend is behind: leave this picture out
    bool late() { std::lock_guard<std::mutex> g(lock); return !flying.empty() && double(ticks() - flying.front()) > qMax(0., best) + 220 && ++skipped; }
    // twice a second: true when the rate changed. used: kbit/s that went out
    bool judge(double used)
    {
        std::lock_guard<std::mutex> g(lock);
        int was = kbit;
        qint64 now = ticks();
        if (!started) started = now;
        if (now - started > 1500) { // the first picture is large and says little
            if (skipped || worst > 160) kbit = qMax(300, int(kbit * (skipped > 4 || worst > 400 ? .6 : .8))), hold = now + 2500;
            else if (now > hold && worst < 70 && used > kbit * .6) kbit = qMin(most, int(kbit * 1.18) + 50);
        }
        skipped = 0, worst = 0;
        return kbit != was;
    }
private:
    std::mutex lock;
    std::deque<qint64> flying;
    double best = -1, worst = 0;
    int skipped = 0;
    qint64 started = 0, hold = 0;
};

static Job::End send_screen(ScreenJob &j, Capture &from, quint32 to, quint16 port)
{
    int fd = reach(j, to, port);
    if (fd < 0) return Job::Broken;
    quick(fd);
    if (!move_all(fd, j.token.data(), j.token.size(), true, j)) return hang_up(fd), Job::Broken;
    Outlet out;
    Pace pace(qMin(j.height, 2160), j.fps);
    bool left = false; // the friend closed the window
    j.sound.send_to([&out](const uint8_t *b, int n) { out.sound(b, n); });
    std::thread writer([&] { out.run(fd, j); }), reader([&] {
        char b[64];
        while (!j.stop && !out.dead) {
            qint64 n = take(fd, b, sizeof b);
            if (n < 0 && later()) continue;
            if (n <= 0) left = true, out.dead = true;
            for (qint64 i = 0; i < n; i++) if (b[i] == 'a') pace.answered();
        }
    });
    VideoEncoder enc;
    Capture::Frame frame;
    std::vector<uint8_t> bytes;
    const double gap = 1000. / j.fps;
    double due = 0;
    qint64 start = ticks(), judged = start, beat = start, moved = start, sum = 0;
    int polish = 0, count = 0;
    bool have = false, fresh = false, ok = true;
    enc.goal(j.height, j.fps, pace.kbit);
    while (!j.stop && !out.dead && ok) {
        qint64 now = ticks() - start;
        if (double(now) < due) { QThread::usleep(ulong(qMin(due - double(now), 8.) * 1000)); continue; }
        if (from.take(frame, have && !fresh ? 40 : fresh ? 0 : 100)) have = fresh = true, polish = 0, moved = ticks();
        now = ticks();
        if (now - judged >= 500) {
            j.kbit = int(sum * 8 / (now - judged)), j.rate = int(count * 1000 / (now - judged));
            if (pace.judge(double(j.kbit))) enc.rate(pace.kbit);
            judged = now, sum = count = 0;
        }
        if (now - beat > 1000) beat = now, out.beat();
        if (pace.oldest() > Silence) break;
        // still for a moment: the same picture again, better each time
        bool again = !fresh && have && polish < 10 && now - moved > 120;
        if (!fresh && !again) continue;
        if (!out.idle() || pace.late()) { QThread::msleep(3); continue; }
        bool full;
        ok = fresh ? enc.encode(frame.p, now - start, bytes, full) : enc.again(now - start, bytes, full);
        if (again) polish++;
        fresh = false, due = qMax(due + gap, double(now - start) - gap);
        if (bytes.empty()) continue;
        j.w = enc.width(), j.h = enc.height(), sum += qint64(bytes.size()), count++;
        pace.sent(), out.picture(bytes);
    }
    out.dead = true;
    j.sound.send_to({});
    writer.join(), reader.join();
    hang_up(fd);
    return left ? Job::Fine : Job::Broken;
}

// The same for a group. The picture is compressed once and goes straight to
// each one who watches. Whoever cannot keep up with it gets a lighter one, made
// only while somebody needs it, so that a poor connection spoils nobody else's.
struct Crowd {
    enum { Most = 8 };
    struct Ask { quint32 to; quint16 port; QByteArray token; };
    std::mutex lock;
    std::vector<Ask> asks;
    std::atomic<int> watching{0};
};
class Seat {
public:
    Outlet out;
    Pace pace;
    std::atomic<bool> ready{false};
    bool lost = true;               // needs a full picture before anything else
    int lane = 0, falls = 0;
    qint64 at = 0, slow = 0, fine = 0;
    Seat(ScreenJob &j, const Crowd::Ask &a, bool room) : pace(qMin(j.height, 2160), j.fps)
    {
        work = std::thread([this, &j, a, room] {
            int fd = reach(j, a.to, a.port);
            QByteArray t = a.token;
            if (fd < 0) { out.dead = true; return; }
            quick(fd);
            if (room && t.size() == 16 && move_all(fd, t.data(), t.size(), true, j)) {
                ready = true;
                std::thread writer([&] { out.run(fd, j); });
                char b[64];
                while (!j.stop && !out.dead) {
                    qint64 n = take(fd, b, sizeof b);
                    if (n < 0 && later()) continue;
                    if (n <= 0) out.dead = true; // closed the window
                    for (qint64 i = 0; i < n; i++) if (b[i] == 'a') pace.answered();
                }
                out.dead = true, writer.join();
            }
            hang_up(fd), out.dead = true;
        });
    }
    ~Seat() { out.dead = true, work.join(); }
    bool free() { return out.idle() && !pace.late(); }
private:
    std::thread work;
};
// One of the two pictures: the full one, and the light one.
struct Lane {
    VideoEncoder enc;
    int which, height, fps, kbit, most, polish = 0, count = 0;
    double due = 0;
    qint64 sum = 0;
    bool fresh = false;
    Lane(int n, int h, int f) : which(n), height(n ? qMin(h, 720) : h), fps(n ? qMin(f, 30) : f)
    {
        Pace p(qMin(height, 2160), fps);
        most = p.most, kbit = n ? 1200 : p.kbit, enc.goal(height, fps, kbit);
    }
    // true when it did something
    bool step(std::vector<std::unique_ptr<Seat>> &seats, const Capture::Frame &frame, qint64 now, qint64 still, bool &ok)
    {
        if (double(now) < due) return false;
        int can = 0, wait = 0, all = 0;
        bool full = false;
        for (auto &s : seats) if (s->ready && s->lane == which) {
            bool free = s->free();
            all++;
            if (s->lost) { if (free && now >= s->at) full = true; continue; }
            if (free) { s->slow = 0, can++; if (now - s->fine > 20000) s->falls = 0; continue; }
            if (!s->slow) s->slow = now;
            if (now - s->slow < (which ? 1500 : 120)) wait++; // a hiccup; the light one goes at the pace of the slowest
            else fell(*s, now);
        }
        bool again = !fresh && (full || (polish < 10 && still > 120));
        if (!all || (!fresh && !again) || wait || (!can && !full)) return false;
        if (full) enc.restart();
        bool key;
        ok = fresh ? enc.encode(frame.p, now, bytes, key) : enc.again(now, bytes, key);
        if (!ok) return true;
        // a light one that only starts now has nothing to do again
        if (again && bytes.empty() && !enc.width()) ok = enc.encode(frame.p, now, bytes, key);
        polish = fresh ? 0 : polish + 1, fresh = false;
        const double gap = 1000. / fps;
        due = qMax(due + gap, double(now) - gap);
        if (bytes.empty()) return true;
        sum += qint64(bytes.size()), count++;
        for (auto &s : seats) if (s->ready && s->lane == which) {
            if (s->lost ? !key || now < s->at || !s->out.idle() : !s->out.idle()) {
                if (!s->lost) fell(*s, now); // became busy just now: it misses this one
                continue;
            }
            if (s->lost) s->lost = false, s->slow = 0, s->fine = now;
            copy = bytes, s->pace.sent(), s->out.picture(copy);
        }
        return true;
    }
    // twice a second. The full picture follows the middle one, the better of
    // two: a slow upload here slows them all. The light one follows the slowest.
    void judge(std::vector<std::unique_ptr<Seat>> &seats, qint64 ms, ScreenJob &j)
    {
        int used = int(sum * 8 / ms);
        std::vector<int> all;
        for (auto &s : seats) if (s->ready && s->lane == which) s->pace.judge(double(used)), all.push_back(s->pace.kbit);
        if (!all.empty()) {
            std::sort(all.begin(), all.end(), std::greater<int>());
            if (int k = which ? all.back() : all[(all.size() - 1) / 2]; k != kbit) enc.rate(kbit = k);
            if (!which || std::none_of(seats.begin(), seats.end(), [](auto &s) { return s->ready && !s->lane; }))
                j.kbit = used, j.rate = int(count * 1000 / ms), j.w = enc.width(), j.h = enc.height();
        }
        sum = count = 0;
    }
private:
    std::vector<uint8_t> bytes, copy;
    void fell(Seat &s, qint64 now)
    {
        s.lost = true, s.slow = 0, s.fine = now, s.falls++;
        s.at = now + (s.falls < 2 ? 300 : 2000);
        if (!which && s.falls >= 2) s.lane = 1, s.falls = 0, s.at = now, s.pace.other(1200, Pace(720, 30).most);
    }
};
static Job::End send_crowd(ScreenJob &j, Capture &from, Crowd &crowd)
{
    std::mutex lock; // of the list, for the thread of the sound
    std::vector<std::unique_ptr<Seat>> seats;
    j.sound.send_to([&](const uint8_t *b, int n) { std::lock_guard<std::mutex> g(lock); for (auto &s : seats) if (s->ready) s->out.sound(b, n); });
    Lane full(0, j.height, j.fps);
    std::unique_ptr<Lane> light;
    Capture::Frame frame;
    qint64 start = ticks(), judged = start, beat = start, moved = start;
    bool have = false, ok = true;
    while (!j.stop && ok) {
        std::vector<Crowd::Ask> asks;
        { std::lock_guard<std::mutex> g(crowd.lock); asks.swap(crowd.asks); }
        for (auto &a : asks) {
            auto s = std::make_unique<Seat>(j, a, seats.size() < Crowd::Most);
            std::lock_guard<std::mutex> g(lock);
            seats.push_back(std::move(s));
        }
        std::vector<std::unique_ptr<Seat>> gone; // ends outside of the lock
        {
            std::lock_guard<std::mutex> g(lock);
            for (auto s = seats.begin(); s != seats.end();) if ((*s)->out.dead || (*s)->pace.oldest() > Silence) gone.push_back(std::move(*s)), s = seats.erase(s); else ++s;
        }
        gone.clear();
        int ready = 0;
        bool slow = false;
        for (auto &s : seats) ready += s->ready, slow |= s->ready && s->lane;
        crowd.watching = ready;
        if (slow && !light) light = std::make_unique<Lane>(1, j.height, j.fps);
        else if (!slow) light.reset();
        // a new picture is taken only when one can go out, so that it is the newest
        qint64 now = ticks() - start;
        double due = light ? qMin(full.due, light->due) : full.due;
        if (!ready || double(now) >= due) {
            if (from.take(frame, ready ? 0 : 100)) {
                have = full.fresh = true, full.polish = 0, moved = ticks();
                if (light) light->fresh = true, light->polish = 0;
            }
        }
        if (!ready) { j.kbit = j.rate = 0, judged = ticks(), full.sum = full.count = 0; continue; }
        now = ticks();
        if (now - judged >= 500) {
            full.judge(seats, now - judged, j);
            if (light) light->judge(seats, now - judged, j);
            judged = now;
        }
        if (now - beat > 1000) { beat = now; for (auto &s : seats) if (s->ready) s->out.beat(); }
        bool did = have && full.step(seats, frame, now - start, now - moved, ok);
        if (have && ok && light) did |= light->step(seats, frame, ticks() - start, now - moved, ok);
        if (!did) QThread::usleep(1000);
    }
    crowd.watching = 0;
    j.sound.send_to({});
    for (auto &s : seats) s->out.dead = true;
    seats.clear();
    return Job::Fine;
}

static Job::End watch_screen(const std::shared_ptr<ScreenJob> &job, int door, quint32 from)
{
    ScreenJob &j = *job;
    int fd = let_in(j, door, from);
    if (fd < 0) return Job::Broken;
    quick(fd);
    VideoDecoder dec;
    QByteArray body;
    std::vector<uint8_t> picture;
    QElapsedTimer second;
    int shown = 0;
    qint64 sum = 0;
    QSize drawn;
    QImage spare; // the one before, to be painted over
    Job::End r = Job::Broken;
    auto draw = [&] {
        int w, h;
        fit_picture(dec.width(), dec.height(), j.view_w, j.view_h, w, h);
        if (w < 2 || h < 2) return;
        if (spare.size() != QSize(w, h)) spare = QImage(w, h, QImage::Format_RGB32);
        if (spare.isNull() || !dec.draw(spare.bits(), int(spare.bytesPerLine()), w, h)) return;
        drawn = QSize(j.view_w, j.view_h), j.w = dec.width(), j.h = dec.height();
        { std::lock_guard<std::mutex> g(j.lock); j.image.swap(spare); }
        if (!j.told.exchange(true)) QMetaObject::invokeMethod(qApp, [w = std::weak_ptr<ScreenJob>(job)] {
            if (auto k = w.lock()) { k->told = false; if (k->view) k->view->update(); }
        }, Qt::QueuedConnection);
    };
    for (second.start(); !j.stop;) {
        char head[5];
        if (!move_all(fd, head, 5, false, j, Silence, &r)) break;
        quint32 n = qFromBigEndian<quint32>(head + 1);
        if (n > 65536 || (*head != 'v' && *head != 'V' && n > 4096)) break;
        body.resize(int(n));
        if (n && !move_all(fd, body.data(), n, false, j, Silence)) break;
        j.done += n + 5, sum += n + 5;
        if (*head == 'A') j.sound.receive(reinterpret_cast<const uint8_t *>(body.constData()), int(n));
        else if (*head == 'v' || *head == 'V') {
            if (picture.size() + n > size_t(PictureMost)) break;
            picture.insert(picture.end(), body.constBegin(), body.constEnd());
            if (*head == 'V') {
                bool ok = dec.decode(picture.data(), picture.size());
                picture.clear();
                if (!ok) break;
                draw(), shown++;
                char a = 'a';
                if (!move_all(fd, &a, 1, true, j, Silence)) break;
            }
        } else if (*head == 'H' && drawn != QSize(j.view_w, j.view_h)) draw(); // nothing moves there, but the window here changed
        if (qint64 t = second.elapsed(); t >= 1000) j.rate = int(shown * 1000 / t), j.kbit = int(sum * 8 / t), shown = 0, sum = 0, second.restart();
    }
    hang_up(fd);
    return r;
}

// The PC does not go to sleep, nor lock itself, while somebody watches.
class Awake {
#ifdef Q_OS_WIN
public:
    Awake() { SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED); }
    ~Awake() { SetThreadExecutionState(ES_CONTINUOUS); }
#else
    std::shared_ptr<uint> cookie = std::make_shared<uint>(0);
    static QDBusMessage call(const char *m) { return QDBusMessage::createMethodCall("org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver", "org.freedesktop.ScreenSaver", m); }
public:
    Awake()
    {
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call("Inhibit") << QString("Elo") << T("Watching the screen of a friend", "Assistindo à tela de um amigo")), qApp);
        QObject::connect(w, &QDBusPendingCallWatcher::finished, w, [w, k = std::weak_ptr<uint>(cookie)] {
            QDBusPendingReply<uint> r = *w;
            w->deleteLater();
            if (r.isError()) return;
            if (auto c = k.lock()) *c = r.value();
            else QDBusConnection::sessionBus().asyncCall(call("UnInhibit") << r.value());
        });
    }
    ~Awake() { if (*cookie) QDBusConnection::sessionBus().asyncCall(call("UnInhibit") << *cookie); }
#endif
};

static QString minutes(qint64 s) { return s < 3600 ? QString("%1:%2").arg(s / 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0')) : QString("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0')); }

// The screen of the friend, in a window of its own.
class ScreenView : public QWidget {
public:
    std::shared_ptr<ScreenJob> j;
    std::function<void()> bye; // the person closed it
    QString who, note;
    QWidget *bar = new QWidget(this);
    Glyph *speaker = new Glyph(Glyph::Speaker, {}), *full = new Glyph(Glyph::Full, {}), *leave = new Glyph(Glyph::Close, T("Stop watching", "Parar de assistir"));
    QSlider *level = new QSlider(Qt::Horizontal);
    QLabel *info = label("", look::soft, .92);
    QTimer hide_bar, clock;
    Awake awake;
    bool muted = false, ended = false;
    static QSettings &file() { static QSettings f("elo", "elo"); return f; }
    ScreenView(std::shared_ptr<ScreenJob> job, const QString &name, bool sound) : j(std::move(job)), who(name), note(T("Connecting…", "Conectando…"))
    {
        setAttribute(Qt::WA_DeleteOnClose), setAttribute(Qt::WA_OpaquePaintEvent), setMouseTracking(true);
#ifndef Q_OS_WIN
        setWindowIcon(QIcon::fromTheme("elo-vpn"));
#endif
        setWindowTitle(T("Screen of ", "Tela de ") + who), setMinimumSize(320, 200), resize(1120, 660);
        auto *h = new QHBoxLayout(bar);
        bar->setObjectName("over"), bar->setAttribute(Qt::WA_StyledBackground), bar->setStyleSheet("QWidget#over { background: rgba(24,25,28,225); border-radius: 12px; }");
        h->setContentsMargins(10, 5, 8, 5), h->setSpacing(6);
        info->setWordWrap(false), h->addWidget(speaker), h->addWidget(level), h->addSpacing(6), h->addWidget(info), h->addStretch(), h->addWidget(full), h->addWidget(leave);
        level->setFixedWidth(110), level->setRange(0, 100), level->setValue(qBound(0, file().value("screen/volume", 100).toInt(), 100)), level->setAccessibleName("Volume");
        speaker->setCheckable(true), speaker->setVisible(sound), level->setVisible(sound);
        for (QWidget *w : {static_cast<QWidget *>(speaker), static_cast<QWidget *>(full), static_cast<QWidget *>(leave), static_cast<QWidget *>(level)}) w->setFocusPolicy(Qt::NoFocus);
        setFocusPolicy(Qt::StrongFocus);
        connect(level, &QSlider::valueChanged, this, [this](int n) { file().setValue("screen/volume", n), muted = false, sounds(); });
        connect(speaker, &QAbstractButton::clicked, this, [this](bool on) { muted = on, sounds(); });
        connect(full, &QAbstractButton::clicked, this, &ScreenView::flip);
        connect(leave, &QAbstractButton::clicked, this, &QWidget::close);
        hide_bar.setSingleShot(true), hide_bar.setInterval(2600);
        connect(&hide_bar, &QTimer::timeout, this, [this] { if (bar->underMouse() && isActiveWindow()) return hide_bar.start(); bar->hide(); if (isFullScreen()) setCursor(Qt::BlankCursor); });
        connect(&clock, &QTimer::timeout, this, &ScreenView::fill);
        clock.start(1000), j->view = this, sounds(), names(), fill(), wake();
    }
    ~ScreenView() override { j->stop = true; if (bye) bye(); }
    void sounds()
    {
        j->sound.volume = muted ? 0 : level->value();
        speaker->setChecked(muted || !level->value()), speaker->setToolTip(speaker->isChecked() ? T("Turn the sound on", "Ligar o som") : T("Mute", "Silenciar")), speaker->setAccessibleName(speaker->toolTip());
    }
    void names() { full->setToolTip(isFullScreen() ? T("Leave full screen", "Sair da tela cheia") : T("Full screen", "Tela cheia")), full->setAccessibleName(full->toolTip()); }
    void fill()
    {
        QString t;
        if (j->w) t = QString("%1 × %2").arg(j->w.load()).arg(j->h.load()) + (j->rate ? QString("  ·  %1 fps").arg(j->rate.load()) : QString()) + (j->kbit >= 100 ? QString("  ·  %1 Mbit/s").arg(j->kbit / 1000., 0, 'f', 1) : QString());
        info->setText(t), place();
    }
    void over() // it ended on the other side
    {
        if (ended) return;
        ended = true, note = T("The sharing ended", "O compartilhamento terminou"), clock.stop(), bar->hide();
        { std::lock_guard<std::mutex> g(j->lock); j->image = QImage(); }
        update(), QTimer::singleShot(1500, this, &QWidget::close);
    }
    void flip()
    {
        isFullScreen() ? showNormal() : showFullScreen();
        names(), wake();
    }
    void wake() { if (!ended) unsetCursor(), bar->show(), place(), hide_bar.start(); }
    void place()
    {
        int w = qMin(width() - 24, qMax(bar->sizeHint().width() + 24, 340));
        bar->setGeometry((width() - w) / 2, height() - bar->sizeHint().height() - 14, w, bar->sizeHint().height());
    }
    void resizeEvent(QResizeEvent *) override
    {
        qreal k = devicePixelRatioF();
        j->view_w = qMax(2, int(std::lround(width() * k))), j->view_h = qMax(2, int(std::lround(height() * k))), place();
    }
    void changeEvent(QEvent *e) override { if (e->type() == QEvent::WindowStateChange) names(); QWidget::changeEvent(e); }
    void mouseMoveEvent(QMouseEvent *) override { wake(); }
    void mouseDoubleClickEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton) flip(); }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Escape && isFullScreen()) flip();
        else if (e->key() == Qt::Key_F11 || e->key() == Qt::Key_F) flip();
        else if (e->key() == Qt::Key_M && !speaker->isHidden()) speaker->click(), wake();
        else QWidget::keyPressEvent(e);
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter g(this);
        g.fillRect(rect(), Qt::black);
        std::lock_guard<std::mutex> l(j->lock);
        if (j->image.isNull()) {
            g.setPen(look::soft), g.setFont(sized(font(), 1.1)), g.drawText(rect(), Qt::AlignCenter, note);
            return;
        }
        qreal k = devicePixelRatioF();
        int w, h, vw = int(std::lround(width() * k)), vh = int(std::lround(height() * k));
        fit_picture(j->image.width(), j->image.height(), vw, vh, w, h);
        if (std::abs(w - j->image.width()) < 4) w = j->image.width(), h = j->image.height(); // point by point
        else g.setRenderHint(QPainter::SmoothPixmapTransform);                               // until the next one comes in the new size
        g.drawImage(QRectF(std::floor((vw - w) / 2.) / k, std::floor((vh - h) / 2.) / k, w / k, h / k), j->image);
    }
};

// What to show, how, and with which sound.
class ShareDialog : public QDialog {
public:
    std::function<void(Capture::Want, int height)> go;
    static constexpr int Heights[] = {720, 1080, 4320}, Speeds[] = {15, 30, 60, 120};
    Pick *size = new Pick({"720p", "1080p", T("Native", "Nativa")}), *speed = new Pick({"15 fps", "30 fps", "60 fps", "120 fps"});
    QLabel *use = label("", look::soft, .93);
    QPushButton *yes = button("", true);
#ifdef Q_OS_WIN
    QListWidget *list = new QListWidget;
    std::vector<Capture::Target> all;
    int kind = -1; // whether the list of sounds is the one of a window
#endif
    QComboBox *sound = new QComboBox;
    static QSettings &file() { static QSettings f("elo", "elo"); return f; }
    ShareDialog(QWidget *p, const QString &who) : QDialog(p)
    {
        setWindowTitle(T("Share screen", "Compartilhar tela"));
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(18, 18, 18, 18), v->setSpacing(12);
        v->addWidget(label(who.isEmpty() ? T("Whoever in the group clicks Watch sees it. It goes straight to each of them, encrypted, so each one uses upload.", "Vê quem do grupo clicar em Assistir. Vai direto para cada um, criptografado, então cada pessoa usa upload.")
                                         : T("%1 sees it after accepting. Everything goes straight to that PC, encrypted.", "%1 vê depois de aceitar. Tudo vai direto para esse PC, criptografado.").arg(who), look::soft, .95));
#ifdef Q_OS_WIN
        list->setViewMode(QListView::IconMode), list->setIconSize({168, 95}), list->setGridSize({188, 132}), list->setResizeMode(QListView::Adjust), list->setMovement(QListView::Static), list->setUniformItemSizes(true), list->setWordWrap(false), list->setTextElideMode(Qt::ElideRight), list->setMinimumHeight(146);
        all = Capture::targets();
        for (const auto &t : all) {
            QPixmap m(168, 95);
            m.fill(QColor(0x0d, 0x0e, 0x10));
            if (!t.picture.isNull()) {
                QPainter g(&m);
                QImage i = t.picture.scaled(m.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                g.drawImage((m.width() - i.width()) / 2, (m.height() - i.height()) / 2, i);
            }
            auto *i = new QListWidgetItem(QIcon(m), t.name, list);
            i->setToolTip(t.name);
        }
        connect(list, &QListWidget::itemSelectionChanged, this, &ShareDialog::fill);
        connect(list, &QListWidget::itemDoubleClicked, this, [this] { done_(); });
        v->addWidget(list, 1);
        if (list->count()) list->setCurrentRow(0);
#endif
        auto *c = new Card;
        c->in->addWidget(label(T("Picture", "Imagem"), look::text, 1, true)), c->in->addWidget(size), c->in->addWidget(speed), c->in->addWidget(use);
        c->in->addSpacing(4), v->addWidget(c);
        size->g->button(qBound(0, file().value("screen/size", 1).toInt(), 2))->setChecked(true);
        int fps = file().value("screen/fps", file().value("screen/speed", 0).toInt() ? 60 : 30).toInt(); // screen/speed is from before 0.11.0
        speed->g->button(qMax(0, int(std::find(std::begin(Speeds), std::end(Speeds), fps) - Speeds) % 4))->setChecked(true);
        connect(speed->g, &QButtonGroup::idClicked, this, &ShareDialog::fill);
        c->in->addWidget(label(T("Sound", "Som"), look::text, 1, true)), c->in->addWidget(sound);
        sound->setAccessibleName(T("Sound", "Som")), sound->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
#ifdef Q_OS_WIN
        resize(620, fits(this, 617));
#else
        whole_pc();
        for (const QString &n : Capture::programs()) sound->addItem(T("Only ", "Só ") + n, n);
        c->in->addWidget(label(T("Your desktop now asks which screen or window to show.", "O seu ambiente vai perguntar qual tela ou janela mostrar."), look::soft, .93));
        resize(410, 10);
#endif
        connect(sound, &QComboBox::activated, this, [this] { remember(); });
        auto *b = new QHBoxLayout;
        auto *no = button(T("Cancel", "Cancelar"));
        b->setSpacing(8), b->addWidget(no, 1), b->addWidget(yes, 1), v->addLayout(b);
        connect(no, &QPushButton::clicked, this, &QDialog::reject);
        connect(yes, &QPushButton::clicked, this, &ShareDialog::done_);
        fill(), yes->setFocus();
    }
    void whole_pc()
    {
        sound->addItem(T("This PC, without the talk apps", "Este PC, sem os apps de conversa"), Capture::NoTalk);
        sound->setItemData(0, T("Leaves out Discord, Vesktop, Fluxer, Element and others like them, so that nobody there hears their own voice. In a browser they cannot be told apart.",
                                "Deixa de fora Discord, Vesktop, Fluxer, Element e parecidos, para ninguém lá ouvir a própria voz. No navegador não dá para separar."), Qt::ToolTipRole);
        sound->addItem(T("The whole PC, without this call", "O PC inteiro, sem esta chamada"), "*"), sound->addItem(T("No sound", "Sem som"), QString());
        sound->setCurrentIndex(!file().value("screen/sound", true).toBool() ? 2 : file().value("screen/talk", false).toBool() ? 1 : 0);
    }
    void remember()
    {
        QString w = sound->currentData().toString();
        file().setValue("screen/sound", !w.isEmpty());
        if (w == "*" || w == Capture::NoTalk) file().setValue("screen/talk", w == "*");
    }
    void fill()
    {
        const QString uses[] = {T("Light, for texts and slides.", "Leve, para textos e apresentações."), T("Good for almost everything.", "Bom para quase tudo."), T("Smooth, for videos and games.", "Fluido, para vídeos e jogos."),
                                T("For games, on a screen of 120 Hz or more.", "Para jogos, em tela de 120 Hz ou mais.")};
        use->setText(uses[speed->g->checkedId()]);
#ifdef Q_OS_WIN
        int at = list->currentRow();
        yes->setText(T("Share", "Compartilhar")), yes->setEnabled(at >= 0 && !list->selectedItems().isEmpty());
        int w = at >= 0 && all[size_t(at)].window;
        if (w == kind) return;
        kind = w, sound->clear();
        if (!w) return whole_pc();
        sound->addItem(T("Only this program", "Só este programa"), "window"), sound->addItem(T("No sound", "Sem som"), QString());
        sound->setCurrentIndex(file().value("screen/sound", true).toBool() ? 0 : 1);
#else
        yes->setText(T("Choose…", "Escolher…"));
#endif
    }
    void showEvent(QShowEvent *) override
    {
#ifndef Q_OS_WIN
        fit_to(this);
#endif
    }
    void done_()
    {
        Capture::Want w;
        w.fps = Speeds[speed->g->checkedId()];
#ifdef Q_OS_WIN
        if (!yes->isEnabled()) return;
        const auto &t = all[size_t(list->currentRow())];
        w.target = t.id, w.window = t.window;
#endif
        w.sound = sound->currentData().toString(), remember();
        file().setValue("screen/size", size->g->checkedId()), file().setValue("screen/fps", w.fps);
        auto f = go;
        int height = Heights[size->g->checkedId()];
        accept();
        if (f) f(w, height);
    }
};
