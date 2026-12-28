// Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// How much of a connection a shared screen takes. The two ends of a screen
// talk through a router made here, with a certain speed and a queue, like the
// one of a home: what waits in that queue also delays everybody else there.
//   t_pace            the numbers of each choice, and the calm ones on a slow line
//   t_pace MBIT TAKE [PAUSE]   one line, to look at: TAKE is 0, 1 or 2, PAUSE the
//                     milliseconds that a Wi-Fi stops now and then
#define main t_screen_main
#include "t_screen.cpp"
#undef main
struct Router {
    double mbit;
    int pause, queue = 256 << 10; // bytes that fit
    std::atomic<bool> stop{false};
    std::vector<double> waits;    // milliseconds, one for each piece that went by
    qint64 bytes = 0;
    void run(int from, int to)
    {
        struct Piece { qint64 at; QByteArray b; };
        std::deque<Piece> q;
        int held = 0;
        QElapsedTimer t;
        t.start();
        double free_at = 0;
        qint64 next_pause = 900000;
        fcntl(from, F_SETFL, O_NONBLOCK);
        while (!stop) {
            qint64 now = t.nsecsElapsed() / 1000;
            char b[1400];
            while (held < queue) {
                ssize_t n = ::recv(from, b, sizeof b, 0);
                if (n <= 0) { if (!n) stop = true; break; }
                q.push_back({now, QByteArray(b, int(n))}), held += int(n);
            }
            if (pause && now > next_pause) free_at = qMax(free_at, double(now)) + pause * 1000, next_pause = now + 700000 + QRandomGenerator::global()->bounded(900000);
            while (!q.empty() && double(now) >= free_at) {
                Piece &p = q.front();
                free_at = qMax(free_at, double(now) - 2000) + p.b.size() * 8 / mbit;
                ::send(to, p.b.constData(), size_t(p.b.size()), MSG_NOSIGNAL);
                waits.push_back(double(now - p.at) / 1000), held -= int(p.b.size()), bytes += p.b.size();
                q.pop_front();
            }
            QThread::usleep(300);
        }
    }
};
struct Seen { int kbit = 0, fps = 0; double half = 0, most = 0; };
// before: the choice until the picture went out for a while, when it changes to TAKE while it goes on
static Seen through(double mbit, int take, int pause, int limit, int seconds, int before = -1)
{
    auto door = [](quint16 &port) {
        int s = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in a{};
        a.sin_family = AF_INET, a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t n = sizeof a;
        ::bind(s, reinterpret_cast<sockaddr *>(&a), n), ::listen(s, 1), ::getsockname(s, reinterpret_cast<sockaddr *>(&a), &n), port = ntohs(a.sin_port);
        return s;
    };
    quint16 at_router, at_friend;
    int r = door(at_router), f = door(at_friend);
    fcntl(f, F_SETFL, O_NONBLOCK);
    auto mine = std::make_shared<ScreenJob>(), his = std::make_shared<ScreenJob>();
    mine->token = his->token = QByteArray(16, 'x');
    mine->share = before < 0 ? take : before, mine->limit = limit, his->view_w = 1920, his->view_h = 1080;
    std::shared_ptr<Capture> c(new Made);
    c->ready = [](bool) {};
    Capture::Want w;
    w.fps = 30, c->start(w), mine->shows(c);
    Router down{mbit, pause};
    std::thread watch([&] { watch_screen(his, f, htonl(INADDR_LOOPBACK)); }), show([&] { send_screen(mine, htonl(INADDR_LOOPBACK), at_router); }), router([&] {
        int a = ::accept(r, nullptr, nullptr), b = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in to{};
        to.sin_family = AF_INET, to.sin_addr.s_addr = htonl(INADDR_LOOPBACK), to.sin_port = htons(at_friend);
        ::connect(b, reinterpret_cast<sockaddr *>(&to), sizeof to);
        std::thread back([&] { char x[64]; for (ssize_t n; (n = ::recv(b, x, sizeof x, 0)) > 0;) QThread::msleep(5), ::send(a, x, size_t(n), MSG_NOSIGNAL); });
        down.run(a, b);
        ::shutdown(a, SHUT_RDWR), ::shutdown(b, SHUT_RDWR), back.join(), ::close(a), ::close(b);
    });
    QThread::sleep(5); // it finds its speed
    if (before >= 0) mine->share = take, QThread::sleep(before < take ? 5 : 1);
    size_t from = down.waits.size();
    qint64 was = down.bytes;
    int fps = 0;
    for (int i = 0; i < seconds; i++) QThread::sleep(1), fps += his->rate;
    Seen o;
    o.kbit = int((down.bytes - was) * 8 / 1000 / seconds), o.fps = fps / seconds;
    mine->stop = his->stop = true, down.stop = true, show.join(), watch.join(), router.join(), ::close(r);
    std::vector<double> l(down.waits.begin() + long(from), down.waits.end());
    std::sort(l.begin(), l.end());
    if (!l.empty()) o.half = l[l.size() / 2], o.most = l[l.size() * 95 / 100];
    return o;
}
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    qputenv("FAST", "1"); // as costly as a game
    auto text = [](const Seen &s) { return QString("%1 kbit/s, %2 fps, half wait %3 ms and 19 of 20 under %4 ms").arg(s.kbit).arg(s.fps).arg(s.half, 0, 'f', 0).arg(s.most, 0, 'f', 0); };
    if (argc > 2) return printf("%s Mbit/s, choice %s: %s\n", argv[1], argv[2], text(through(atof(argv[1]), atoi(argv[2]), argc > 3 ? atoi(argv[3]) : 0, 0, 15)).toUtf8().constData()), 0;
    auto b = [](int take, int limit = 0) { Budget x; x.take = take, x.limit = limit; return x; };
    OK("full is what it was", b(Full).most(1080, 30) == 9776 && b(Full).most(1080, 120) == 33104 && b(Full).most(4320, 120) == 40000 && !b(Full).all(1080, 30));
    OK("balanced takes half, light a quarter", b(Balanced).most(1080, 30) == 4888 && b(Light).most(1080, 30) == 2444);
    OK("two may have it all, more people share it", b(Balanced).each(1080, 30, 1) == 4888 && b(Balanced).each(1080, 30, 2) == 4888 && b(Balanced).each(1080, 30, 4) == 2444 && b(Full).each(1080, 30, 8) == 9776);
    OK("the limit is for all together", b(Full, 5000).each(1080, 60, 1) == 5000 && b(Full, 5000).each(1080, 60, 5) == 1000 && b(Balanced, 50000).each(1080, 30, 4) == 2444);
    Seen even = through(20, Balanced, 0, 0, 8), tight = through(20, Full, 0, 2000, 8), slow = through(4, Balanced, 0, 0, 10), wifi = through(40, Balanced, 90, 0, 14);
    OK("balanced stays under its most", even.kbit > 2500 && even.kbit < 5600 && even.fps > 15, text(even));
    OK("the limit holds", tight.kbit > 1000 && tight.kbit < 2400, text(tight));
    OK("a slow line keeps room for others", slow.half < 80 && slow.kbit > 1200, text(slow));
    OK("a Wi-Fi that stops now and then does not spoil it", wifi.kbit > 2200, text(wifi));
    Seen less = through(20, Light, 0, 0, 5, Full), more = through(20, Full, 0, 0, 5, Light);
    OK("less of the connection while it goes on", less.kbit > 800 && less.kbit < 2800 && less.fps > 10, text(less));
    OK("and more again", more.kbit > 3000, text(more));
    return bad;
}
