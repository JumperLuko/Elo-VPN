// SPDX-License-Identifier: GPL-3.0-or-later
//
// A plugin that talks to the same one on the PCs of friends. It runs while it
// is on, also with the window closed, and has one connection for each friend
// that has it on too. The service says who that is and opens the door between
// the two (plug.h); what is said goes over TCP from this window to the other
// one, inside the tunnel, and the plugin itself touches no network. One thread
// does it all and never waits for a friend, or for the plugin, that is slow.
//   the caller says the token first (16 bytes); then both send pieces:
//   length[4] little endian, data. Length 0 every 20 seconds: still here
// Included by plugins_ui.h.
class PluginLink {
public:
    enum { Data = PluginRun::Piece - 4, Full = 256 << 10, Room = 64 << 10, TooMuch = 4 << 20, Most = 64 };
    using Said = std::function<void(const QString &)>;              // a line of the plugin, "page" and "ports" when there is a new one, or "gone"
    using Met = std::function<void(const QString &friend_, bool)>;  // connected to that friend, or no longer
#ifdef Q_OS_WIN
    bool start(const QString &, const QString &, bool, Said, Met) { return false; }
    bool over() const { return true; }
    void tell(const QString &) {}
    QByteArray take(char) { return {}; }
    quint16 door(quint32) { return 0; }
    void expect(const QString &, const QString &, quint32, const QByteArray &) {}
    void call(const QString &, const QString &, quint32, quint16, const QByteArray &) {}
    void drop(const QString &) {}
#else
private:
    struct Order { enum { Line, Expect, Call, Drop } what; QString who, text; quint32 ip = 0; quint16 port = 0; QByteArray token; };
    struct Buffer { // what still has to go out
        QByteArray b;
        qsizetype at = 0;
        qsizetype size() const { return b.size() - at; }
        void add(const void *p, qsizetype n) { b.append(static_cast<const char *>(p), n); }
        void number(quint32 v) { char c[4]; qToLittleEndian(v, c), add(c, 4); }
        bool send(int fd) // false when the other side is gone
        {
            while (size()) {
                ssize_t k = ::send(fd, b.constData() + at, size_t(size()), MSG_NOSIGNAL | MSG_DONTWAIT);
                if (k < 0 && errno == EINTR) continue;
                if (k <= 0) return k < 0 && errno == EAGAIN;
                if ((at += k) == b.size()) b.resize(0), at = 0;
                else if (at > Full) b.remove(0, at), at = 0;
            }
            return true;
        }
    };
    struct Mate {
        enum { Calling, Greeting, Open } at = Greeting;
        int fd = -1;
        QString who, name;
        QByteArray token, in;
        Buffer out;
        bool full = false;
        quint32 ip = 0;
        qint64 heard = 0, beat = 0;
    };
    struct Shared {
        std::mutex lock;
        std::vector<Order> orders;
        Said said;
        Met met;
        int fd = -1, wake = -1;
        std::atomic<int> door{-1};
        qint64 pid = 0;
        std::map<char, std::pair<QByteArray, bool>> newest; // the page 'P' and the ports 'O': only the last one counts. true: nobody took it yet
        std::atomic<bool> over{false}, leaving{false};
        ~Shared() { for (int f : {fd, wake, door.load()}) if (f >= 0) ::close(f); }
    };
    std::shared_ptr<Shared> x = std::make_shared<Shared>();
    static void nudge(Shared &x) { quint64 one = 1; if (::write(x.wake, &one, sizeof one) < 0) {} }
    void order(Order o) { { std::lock_guard<std::mutex> g(x->lock); x->orders.push_back(std::move(o)); } nudge(*x); }

    // Everything below is only for the thread
    struct Loop {
        std::shared_ptr<Shared> x;
        std::vector<std::unique_ptr<Mate>> mates;
        std::vector<Order> expected; // friends that may call
        Buffer plugin;               // to it
        QByteArray in;               // from it
        QElapsedTimer period;
        int lines = 0;
        QString late;                // the last line of a second with too many

        void line(const QString &l)
        {
            const QByteArray b = l.toUtf8();
            plugin.number(quint32(b.size()) | quint32('T') << 24), plugin.add(b.constData(), b.size());
        }
        void close(Mate &m)
        {
            if (m.fd < 0) return;
            ::close(m.fd), m.fd = -1;
            if (m.at == Mate::Open && !x->leaving) line("gone " + m.who), x->met(m.who, false);
        }
        void open(Mate &m)
        {
            for (auto &o : mates) if (o.get() != &m && o->who == m.who) close(*o); // the newest one is the good one
            m.at = Mate::Open, m.heard = m.beat = ticks(), line("friend " + m.who + " " + m.name), x->met(m.who, true);
        }
        void obey(const Order &o)
        {
            auto forget = [&] { expected.erase(std::remove_if(expected.begin(), expected.end(), [&](const Order &e) { return e.who == o.who; }), expected.end()); };
            if (o.what == Order::Line) line(o.text);
            else if (o.what == Order::Expect) forget(), expected.push_back(o);
            else if (o.what == Order::Drop) { forget(); for (auto &m : mates) if (m->who == o.who) close(*m); }
            else {
                for (auto &m : mates) if (m->fd >= 0 && m->who == o.who && m->token == o.token) return; // asked twice
                if (mates.size() >= Most) return;
                auto m = std::make_unique<Mate>();
                sockaddr_in a{};
                a.sin_family = AF_INET, a.sin_addr.s_addr = o.ip, a.sin_port = htons(o.port);
                m->fd = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0), m->at = Mate::Calling;
                m->who = o.who, m->name = o.text, m->token = o.token, m->heard = ticks(), m->out.add(o.token.constData(), o.token.size());
                if (m->fd >= 0 && ::connect(m->fd, reinterpret_cast<sockaddr *>(&a), sizeof a) && errno != EINPROGRESS) ::close(m->fd), m->fd = -1;
                if (m->fd >= 0) quick(m->fd), mates.push_back(std::move(m));
            }
        }
        void guest()
        {
            sockaddr_in a{};
            socklen_t n = sizeof a;
            const int fd = ::accept4(x->door, reinterpret_cast<sockaddr *>(&a), &n, SOCK_CLOEXEC | SOCK_NONBLOCK);
            if (fd < 0) return;
            for (auto &m : mates) if (m->at == Mate::Greeting && m->ip == a.sin_addr.s_addr) close(*m); // one at a time from each
            if (mates.size() >= Most || std::none_of(expected.begin(), expected.end(), [&](const Order &e) { return e.ip == a.sin_addr.s_addr; })) return void(::close(fd));
            auto m = std::make_unique<Mate>();
            m->fd = fd, m->ip = a.sin_addr.s_addr, m->heard = ticks(), quick(fd), mates.push_back(std::move(m));
        }
        // false: it is gone, or says what makes no sense
        bool hear(Mate &m)
        {
            char b[65536];
            ssize_t k = ::recv(m.fd, b, sizeof b, MSG_DONTWAIT);
            if (k < 0) return errno == EAGAIN || errno == EINTR;
            if (!k || m.at == Mate::Calling) return false;
            m.in.append(b, k), m.heard = ticks();
            if (m.at == Mate::Greeting) {
                if (m.in.size() < 16) return true;
                auto e = std::find_if(expected.begin(), expected.end(), [&](const Order &o) { return o.ip == m.ip && o.token == m.in.left(16); });
                if (e == expected.end()) return false;
                m.who = e->who, m.name = e->text, m.token = e->token, m.in.remove(0, 16), expected.erase(e), open(m);
            }
            qsizetype at = 0;
            const QByteArray id = QByteArray::fromHex(m.who.toLatin1());
            while (m.in.size() - at >= 4) {
                const quint32 n = qFromLittleEndian<quint32>(m.in.constData() + at);
                if (n > Data) return false;
                if (m.in.size() - at - 4 < qsizetype(n)) break;
                if (n) plugin.number((n + 4) | quint32('D') << 24), plugin.add(id.constData(), 4), plugin.add(m.in.constData() + at + 4, n);
                at += 4 + qsizetype(n);
            }
            return m.in.remove(0, at), true;
        }
        bool hear_plugin()
        {
            char b[65536];
            ssize_t k = ::recv(x->fd, b, sizeof b, MSG_DONTWAIT);
            if (k < 0) return errno == EAGAIN || errno == EINTR;
            if (!k) return false;
            in.append(b, k);
            qsizetype at = 0;
            for (; in.size() - at >= 4;) {
                const quint32 h = qFromLittleEndian<quint32>(in.constData() + at), n = h & 0xffffff;
                const char *p = in.constData() + at + 4;
                if (n > PluginRun::Piece) return false;
                if (in.size() - at - 4 < qsizetype(n)) break;
                if (const char kind = char(h >> 24); kind == 'P' || kind == 'O') {
                    std::unique_lock<std::mutex> g(x->lock);
                    auto &[body, waits] = x->newest[kind];
                    const bool news = !std::exchange(waits, true);
                    body = QByteArray(p, n), g.unlock();
                    if (news) x->said(kind == 'P' ? "page" : "ports");
                } else if (h >> 24 == 'D' && n > 4) give(QString::fromLatin1(QByteArray(p, 4).toHex()), p + 4, n - 4);
                else if (h >> 24 == 'T') {
                    if (period.elapsed() >= 1000) period.restart(), lines = 0;
                    const QString l = QString::fromUtf8(p, qMin(int(n), 400)).simplified();
                    if (l.startsWith("note ") || l.startsWith("trouble ") || l.startsWith("notice ")) { if (++lines <= 8) x->said(l), late.clear(); else late = l; }
                }
                at += 4 + qsizetype(n);
            }
            return in.remove(0, at), true;
        }
        void give(const QString &who, const char *p, quint32 n)
        {
            for (auto &m : mates) if (m->fd >= 0 && m->at == Mate::Open && m->who == who) {
                m->out.number(n), m->out.add(p, n), m->beat = ticks();
                if (m->out.size() > TooMuch) close(*m); // it was told
                else if (m->out.size() > Full && !m->full) m->full = true, line("full " + who);
                return;
            }
        }
        void run()
        {
            for (period.start(); !x->leaving;) {
                std::vector<Order> now;
                { std::lock_guard<std::mutex> g(x->lock); now.swap(x->orders); }
                for (const Order &o : now) obey(o);
                mates.erase(std::remove_if(mates.begin(), mates.end(), [](const auto &m) { return m->fd < 0; }), mates.end());
                const bool listen = plugin.size() < TooMuch / 4; // else the friends wait, and not this PC
                std::vector<pollfd> f{{x->wake, POLLIN, 0}, {x->fd, short(POLLIN | (plugin.size() ? POLLOUT : 0)), 0}, {x->door, POLLIN, 0}};
                for (auto &m : mates) f.push_back({m->fd, short((listen && m->at != Mate::Calling ? POLLIN : 0) | (m->at == Mate::Calling || m->out.size() ? POLLOUT : 0)), 0});
                if (::poll(f.data(), f.size(), mates.empty() && late.isEmpty() ? -1 : 1000) < 0 && errno != EINTR) return;
                if (!late.isEmpty() && period.elapsed() >= 1000) x->said(late), late.clear(), period.restart(), lines = 1;
                quint64 n;
                if (f[0].revents && ::read(x->wake, &n, sizeof n) < 0) {}
                if (f[1].revents & (POLLIN | POLLHUP | POLLERR) && !hear_plugin()) return;
                if (f[2].revents) guest();
                const qint64 t = ticks();
                for (size_t i = 3; i < f.size(); i++) {
                    Mate &m = *mates[i - 3];
                    if (m.fd < 0) continue;
                    if (m.at == Mate::Calling && f[i].revents) {
                        int e = 0;
                        socklen_t l = sizeof e;
                        if (::getsockopt(m.fd, SOL_SOCKET, SO_ERROR, &e, &l) || e) { close(m); continue; }
                        open(m);
                    } else if (f[i].revents & (POLLIN | POLLHUP | POLLERR) && !hear(m)) { close(m); continue; }
                    if (m.at == Mate::Open && t - m.beat > 20000) m.out.number(0), m.beat = t;
                    if (t - m.heard > (m.at == Mate::Open ? 60000 : 10000) || (m.at != Mate::Greeting && !m.out.send(m.fd))) { close(m); continue; }
                    if (m.full && m.out.size() < Room) m.full = false, line("room " + m.who);
                }
                if (!plugin.send(x->fd) || plugin.size() > 2 * TooMuch) return;
            }
        }
    };
    static void thread(std::shared_ptr<Shared> x)
    {
        {
            Loop l{x, {}, {}, {}, {}, {}, 0, {}};
            l.run(), x->over = true;
            for (auto &m : l.mates) l.close(*m);
        }
        if (!x->leaving) x->said("gone");
        ::shutdown(x->fd, SHUT_RDWR);
        for (int i = 0; ::waitpid(pid_t(x->pid), nullptr, WNOHANG) == 0; i++) {
            if (i == 100) ::kill(pid_t(x->pid), SIGKILL);
            ::usleep(10000);
        }
    }
public:
    PluginLink() = default;
    PluginLink(const PluginLink &) = delete;
    ~PluginLink() { x->leaving = true, nudge(*x); }
    // both are called from the thread
    bool start(const QString &program, const QString &data, bool network, Said said, Met met)
    {
        x->wake = ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK), x->said = std::move(said), x->met = std::move(met);
        if (x->wake < 0 || !PluginRun::launch(program, data, network, x->fd, x->pid)) return false;
        std::thread(thread, x).detach();
        return true;
    }
    bool over() const { return x->over; }
    void tell(const QString &l) { order({Order::Line, {}, l, 0, 0, {}}); }
    QByteArray take(char kind)
    {
        std::lock_guard<std::mutex> g(x->lock);
        return x->newest[kind].second = false, x->newest[kind].first;
    }
    // The port where friends call this plugin, 0 when there is none
    quint16 door(quint32 ip)
    {
        sockaddr_in a{};
        socklen_t n = sizeof a;
        a.sin_family = AF_INET, a.sin_addr.s_addr = ip;
        if (x->door < 0) {
            int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
            if (fd < 0 || ::bind(fd, reinterpret_cast<sockaddr *>(&a), sizeof a) || ::listen(fd, 16)) return fd < 0 ? 0 : (::close(fd), 0);
            x->door = fd; // the thread sees it with the next order
        }
        return ::getsockname(x->door, reinterpret_cast<sockaddr *>(&a), &n) ? 0 : ntohs(a.sin_port);
    }
    void expect(const QString &who, const QString &name, quint32 ip, const QByteArray &token) { order({Order::Expect, who, name, ip, 0, token}); }
    void call(const QString &who, const QString &name, quint32 ip, quint16 port, const QByteArray &token) { order({Order::Call, who, name, ip, port, token}); }
    void drop(const QString &who) { order({Order::Drop, who, {}, 0, 0, {}}); }
#endif
};
