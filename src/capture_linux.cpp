// Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The screen of Linux with Wayland: the ScreenCast portal asks the person and
// hands over a connection to PipeWire, which brings the pictures. The sound
// comes from the PipeWire of the session: Elo joins the programs that play
// something to a stream of its own, all but itself, so that nobody hears their
// own voice back. Where PulseAudio does the sound, it listens to the output.
#include "capture.h"
#include "audio.h"
#include "talk_apps.h"
#include <QtCore>
#include <QtDBus>
#include <QtGui/QGuiApplication>
#include <QtGui/QScreen>
#include <algorithm>
#include <cstring>
#include <deque>
#include <map>
#include <thread>
#include <fcntl.h>
#include <unistd.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wshadow"
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <spa/param/video/format-utils.h>
#pragma GCC diagnostic pop

#define PORTAL "org.freedesktop.portal.Desktop"
#define CAST "org.freedesktop.portal.ScreenCast"
#define REMOTE "org.freedesktop.portal.RemoteDesktop"
static constexpr uint32_t MetaTurn = 8; // SPA_META_VideoTransform, newer than the oldest headers Elo builds with
static bool portuguese() { return QLocale().language() == QLocale::Portuguese || qgetenv("LANG").startsWith("pt"); }
static QString T(const char *en, const char *por) { return QString::fromUtf8(portuguese() ? por : en); }
static void pipewire() { static bool once = (pw_init(nullptr, nullptr), true); (void)once; }

// ------------------------------------------------------------------ the sound
class Listener {
public:
    std::function<void(const int16_t *, unsigned)> *out;
    std::string only; // the program, or empty for all
    bool quiet = false; // all but the programs people talk with
    ~Listener()
    {
        if (!loop) return;
        pw_thread_loop_stop(loop);
        for (auto &l : links) pw_proxy_destroy(l.second);
        known.clear();
        if (stream) pw_stream_destroy(stream);
        if (registry) pw_proxy_destroy(reinterpret_cast<pw_proxy *>(registry));
        if (core) pw_core_disconnect(core);
        if (context) pw_context_destroy(context);
        pw_thread_loop_destroy(loop);
    }
    // false when PipeWire does not do the sound of this session
    bool start()
    {
        pipewire();
        if (!(loop = pw_thread_loop_new("enlace-sound", nullptr)) || !(context = pw_context_new(pw_thread_loop_get_loop(loop), nullptr, 0))) return false;
        if (!(core = pw_context_connect(context, nullptr, 0))) return false;
        static const pw_core_events said = [] { pw_core_events e{}; e.version = PW_VERSION_CORE_EVENTS; e.done = [](void *d, uint32_t id, int seq) {
            auto *me = static_cast<Listener *>(d);
            if (id == PW_ID_CORE && seq == me->asked) me->answered = true, pw_thread_loop_signal(me->loop, false);
        }; return e; }();
        static const pw_registry_events news = [] { pw_registry_events e{}; e.version = PW_VERSION_REGISTRY_EVENTS;
            e.global = [](void *d, uint32_t id, uint32_t, const char *type, uint32_t, const spa_dict *p) { static_cast<Listener *>(d)->came(id, type, p); };
            e.global_remove = [](void *d, uint32_t id) { static_cast<Listener *>(d)->went(id); }; return e; }();
        static const pw_stream_events heard = [] { pw_stream_events e{}; e.version = PW_VERSION_STREAM_EVENTS;
            e.state_changed = [](void *d, pw_stream_state, pw_stream_state now, const char *) {
                auto *me = static_cast<Listener *>(d);
                if (now >= PW_STREAM_STATE_PAUSED) me->mine = pw_stream_get_node_id(me->stream), me->join();
            };
            e.process = [](void *d) { static_cast<Listener *>(d)->hear(); }; return e; }();
        pw_core_add_listener(core, &core_hook, &said, this);
        registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
        pw_registry_add_listener(registry, &registry_hook, &news, this);
        asked = pw_core_sync(core, PW_ID_CORE, 0);
        if (pw_thread_loop_start(loop)) return false;
        pw_thread_loop_lock(loop);
        timespec limit;
        pw_thread_loop_get_time(loop, &limit, 1500 * SPA_NSEC_PER_MSEC);
        while (!answered && !pw_thread_loop_timed_wait_full(loop, &limit)) {}
        bool ok = answered && sinks && out && open(&heard);
        pw_thread_loop_unlock(loop);
        return ok;
    }
    std::vector<QString> names()
    {
        std::vector<QString> l;
        if (!loop) return l;
        pw_thread_loop_lock(loop);
        for (auto &n : nodes) if (QString s = QString::fromStdString(n.second); std::find(l.begin(), l.end(), s) == l.end()) l.push_back(s);
        pw_thread_loop_unlock(loop);
        return l;
    }
private:
    struct Port { uint32_t node; std::string channel; };
    pw_thread_loop *loop = nullptr;
    pw_context *context = nullptr;
    pw_core *core = nullptr;
    pw_registry *registry = nullptr;
    pw_stream *stream = nullptr;
    spa_hook core_hook{}, registry_hook{}, stream_hook{};
    int asked = 0, sinks = 0;
    bool answered = false;
    uint32_t mine = PW_ID_ANY;
    // What the list of PipeWire does not say: the real program behind a name.
    // The voices of Discord, for one, call themselves "WEBRTC VoiceEngine".
    struct Known {
        Listener *me = nullptr;
        pw_proxy *proxy = nullptr;
        spa_hook hook{};
        bool told = false, talk = false;
        uint32_t client = PW_ID_ANY; // of a node
        ~Known() { if (proxy) spa_hook_remove(&hook), pw_proxy_destroy(proxy); }
    };
    std::map<uint32_t, std::unique_ptr<Known>> known; // nodes that play, and the clients
    std::map<uint32_t, std::string> nodes;               // that play something, and which program it is
    std::map<uint32_t, Port> outs, ins;
    std::map<std::pair<uint32_t, uint32_t>, pw_proxy *> links;
    static std::string value(const spa_dict *p, const char *k) { const char *v = p ? spa_dict_lookup(p, k) : nullptr; return v ? v : ""; }
    bool open(const pw_stream_events *events)
    {
        uint8_t b[1024];
        spa_pod_builder pod = SPA_POD_BUILDER_INIT(b, sizeof b);
        spa_audio_info_raw how{};
        how.format = SPA_AUDIO_FORMAT_S16, how.rate = 48000, how.channels = 2, how.position[0] = SPA_AUDIO_CHANNEL_FL, how.position[1] = SPA_AUDIO_CHANNEL_FR;
        const spa_pod *params[] = {spa_format_audio_raw_build(&pod, SPA_PARAM_EnumFormat, &how)};
        stream = pw_stream_new(core, "Elo screen", pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, "Screen",
            PW_KEY_APP_NAME, "Enlace", PW_KEY_NODE_NAME, "enlace-screen", PW_KEY_NODE_AUTOCONNECT, "false", PW_KEY_NODE_LATENCY, "480/48000", "state.restore-props", "false", nullptr));
        if (!stream) return false;
        pw_stream_add_listener(stream, &stream_hook, events, this);
        return !pw_stream_connect(stream, PW_DIRECTION_INPUT, PW_ID_ANY, pw_stream_flags(PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_RT_PROCESS), params, 1);
    }
    // Many programs are the same "electron" for the system: the command says which one
    static bool talk_command(const std::string &pid)
    {
        if (pid.empty() || pid.find_first_not_of("0123456789") != std::string::npos) return false;
        QFile f(QString::fromStdString("/proc/" + pid + "/cmdline"));
        if (!f.open(QIODevice::ReadOnly)) return false;
        const QList<QByteArray> args = f.readAll().split('\0');
        if (!args[0].mid(args[0].lastIndexOf('/') + 1).startsWith("electron")) return false; // a number from inside a sandbox can be anybody's
        for (QByteArray a : args) {
            if (a.startsWith("--user-data-dir=")) a = a.mid(16);
            else if (a.startsWith("--app-path=")) a = a.mid(11);
            if (!a.startsWith('/')) continue;
            const QList<QByteArray> parts = a.split('/');
            for (qsizetype i = qMax<qsizetype>(0, parts.size() - 2); i < parts.size(); i++) if (talk_app(parts[i].toStdString())) return true;
        }
        return false;
    }
    static bool talks(const spa_dict *p)
    {
        for (const char *k : {"application.process.binary", PW_KEY_APP_NAME, PW_KEY_APP_ID, PW_KEY_APP_ICON_NAME, PW_KEY_NODE_NAME, "pipewire.access.portal.app_id"})
            if (talk_app(value(p, k))) return true;
        return talk_command(value(p, "application.process.id"));
    }
    void ask(uint32_t id, const char *type)
    {
        if (!quiet || known.count(id)) return;
        auto k = std::make_unique<Known>();
        bool node = !strcmp(type, PW_TYPE_INTERFACE_Node);
        k->me = this;
        k->proxy = static_cast<pw_proxy *>(pw_registry_bind(registry, id, type, node ? PW_VERSION_NODE : PW_VERSION_CLIENT, 0));
        if (!k->proxy) return;
        static const pw_node_events of_node = [] { pw_node_events e{}; e.version = PW_VERSION_NODE_EVENTS;
            e.info = [](void *d, const pw_node_info *i) { static_cast<Known *>(d)->me->learn(static_cast<Known *>(d), i->props); }; return e; }();
        static const pw_client_events of_client = [] { pw_client_events e{}; e.version = PW_VERSION_CLIENT_EVENTS;
            e.info = [](void *d, const pw_client_info *i) { static_cast<Known *>(d)->me->learn(static_cast<Known *>(d), i->props); }; return e; }();
        if (node) pw_node_add_listener(reinterpret_cast<pw_node *>(k->proxy), &k->hook, &of_node, k.get());
        else pw_client_add_listener(reinterpret_cast<pw_client *>(k->proxy), &k->hook, &of_client, k.get());
        known[id] = std::move(k);
    }
    void learn(Known *k, const spa_dict *p)
    {
        if (!p) return;
        std::string c = value(p, PW_KEY_CLIENT_ID);
        if (!c.empty()) k->client = uint32_t(strtoul(c.c_str(), nullptr, 10));
        k->told = true, k->talk = k->talk || talks(p);
        if (k->talk) for (auto l = links.begin(); l != links.end();) { // it said so only later
            auto o = outs.find(l->first.first);
            if (o == outs.end() || allowed(o->second.node)) { ++l; continue; }
            pw_proxy_destroy(l->second), l = links.erase(l);
        }
        join();
    }
    // nobody is heard before it is known who it is
    bool allowed(uint32_t node)
    {
        if (!quiet) return true;
        auto n = known.find(node);
        if (n == known.end() || !n->second->told || n->second->talk) return false;
        if (n->second->client == PW_ID_ANY) return true;
        auto c = known.find(n->second->client);
        return c != known.end() && c->second->told && !c->second->talk;
    }
    void came(uint32_t id, const char *type, const spa_dict *p)
    {
        if (!strcmp(type, PW_TYPE_INTERFACE_Client)) return ask(id, type);
        if (!strcmp(type, PW_TYPE_INTERFACE_Node)) {
            std::string what = value(p, PW_KEY_MEDIA_CLASS), who = value(p, PW_KEY_APP_NAME);
            if (what == "Audio/Sink") sinks++;
            if (what != "Stream/Output/Audio") return;
            if (who.empty()) who = value(p, PW_KEY_NODE_DESCRIPTION);
            if (who.empty()) who = value(p, PW_KEY_NODE_NAME);
            if (who != "Enlace") nodes[id] = who, ask(id, type), join();
        } else if (!strcmp(type, PW_TYPE_INTERFACE_Port)) {
            uint32_t node = uint32_t(strtoul(value(p, PW_KEY_NODE_ID).c_str(), nullptr, 10));
            if (value(p, PW_KEY_FORMAT_DSP).find("audio") == std::string::npos || value(p, PW_KEY_PORT_MONITOR) == "true") return;
            (value(p, PW_KEY_PORT_DIRECTION) == "out" ? outs : ins)[id] = {node, value(p, PW_KEY_AUDIO_CHANNEL)};
            join();
        }
    }
    void went(uint32_t id)
    {
        nodes.erase(id), outs.erase(id), ins.erase(id), known.erase(id);
        for (auto l = links.begin(); l != links.end();) {
            if (l->first.first != id && l->first.second != id) { ++l; continue; }
            pw_proxy_destroy(l->second), l = links.erase(l);
        }
    }
    // left to left, right to right, and what is on neither side to both
    void join()
    {
        if (mine == PW_ID_ANY) return;
        for (auto &o : outs) for (auto &i : ins) {
            auto n = nodes.find(o.second.node);
            if (i.second.node != mine || n == nodes.end() || (!only.empty() && n->second != only) || !allowed(n->first) || links.count({o.first, i.first})) continue;
            const std::string &c = o.second.channel;
            bool left = !c.empty() && c.back() == 'L', right = !c.empty() && c.back() == 'R', to_left = i.second.channel == "FL";
            if ((left && !to_left) || (right && to_left)) continue;
            std::string a = std::to_string(o.second.node), b = std::to_string(o.first), d = std::to_string(mine), e = std::to_string(i.first);
            pw_properties *p = pw_properties_new(PW_KEY_LINK_OUTPUT_NODE, a.c_str(), PW_KEY_LINK_OUTPUT_PORT, b.c_str(), PW_KEY_LINK_INPUT_NODE, d.c_str(), PW_KEY_LINK_INPUT_PORT, e.c_str(), nullptr);
            auto *l = static_cast<pw_proxy *>(pw_core_create_object(core, "link-factory", PW_TYPE_INTERFACE_Link, PW_VERSION_LINK, &p->dict, 0));
            pw_properties_free(p);
            if (l) links[{o.first, i.first}] = l;
        }
    }
    void hear()
    {
        pw_buffer *b = pw_stream_dequeue_buffer(stream);
        if (!b) return;
        const spa_data &d = b->buffer->datas[0];
        if (d.data && d.chunk->size && d.chunk->offset + d.chunk->size <= d.maxsize) (*out)(reinterpret_cast<const int16_t *>(static_cast<uint8_t *>(d.data) + d.chunk->offset), d.chunk->size / 4);
        pw_stream_queue_buffer(stream, b);
    }
};
class LinuxHearing : public Hearing {
    std::unique_ptr<Listener> listener;
    std::unique_ptr<ScreenSound> monitor;
public:
    bool hear(const QString &what, quintptr, QString *why) override
    {
        if (what.isEmpty()) return listener.reset(), monitor.reset(), true;
        auto l = std::make_unique<Listener>();
        l->out = &out, l->quiet = what == NoTalk, l->only = what == All || l->quiet ? std::string() : what.toStdString();
        if (l->start()) return monitor.reset(), listener = std::move(l), true;
        // the output of PulseAudio has everybody in it: better no sharing than the voices of others by surprise
        if (what == NoTalk) {
            if (why) *why = T("Leaving out the talk apps needs PipeWire for the sound. Choose another sound.", "Deixar de fora os apps de conversa precisa do PipeWire no som. Escolha outra opção de som.");
            return false;
        }
        listener.reset();
        if (monitor) return true;
        monitor = std::make_unique<ScreenSound>();
        monitor->raw = [this](const int16_t *pcm, unsigned n) { out(pcm, n); };
        monitor->listen();
        return true;
    }
};
Hearing *Hearing::make() { return new LinuxHearing; }
std::vector<Hearing::Program> Hearing::programs()
{
    Listener l;
    l.out = nullptr; // only looks
    l.start();
    auto n = l.names();
    std::sort(n.begin(), n.end(), [](const QString &a, const QString &b) { return a.localeAwareCompare(b) < 0; });
    std::vector<Program> all;
    for (const QString &p : n) all.push_back({p, p});
    return all;
}
std::vector<Capture::Target> Capture::targets() { return {}; }

// ------------------------------------------------- the mouse and the keyboard
// Where the desktop has the RemoteDesktop portal, it moves them itself, with
// the same yes of the person that shows the screen.
class PortalHands : public control::Hands {
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QDBusObjectPath session;
    const bool kde;
    std::mutex lock;
    uint node = 0;
    QSizeF space, size;         // in what the place of the mouse is counted, and how large the screen is for programs
    QPointF is;                 // where the mouse is, 0 to 1
    bool known = false;
    QElapsedTimer moved;
    int left_x = 0, left_y = 0; // of a step of the wheel
    // The portal answers several calls at the same time: two that go out together
    // can arrive the other way round, and a capital letter becomes a small one.
    // Each one waits for the answer to the one before, some 0.2 ms, in a thread of
    // its own. Meanwhile the movements become one.
    enum What { At, By, Button, Axis, Step, Key };
    struct Order { What what; double a, b; };
    std::deque<Order> orders;
    std::condition_variable news;
    std::thread work;
    bool stop = false;
    void say(What what, double a, double b) // with the lock
    {
        if (!orders.empty() && orders.back().what == what && what <= By) {
            Order &o = orders.back();
            o.a = what == By ? o.a + a : a, o.b = what == By ? o.b + b : b;
        } else if (orders.size() < 500) orders.push_back({what, a, b});
        news.notify_one();
    }
    void run()
    {
        std::unique_lock<std::mutex> g(lock);
        for (int bad = 0; bad < 3;) {
            while (!stop && orders.empty()) news.wait_for(g, std::chrono::minutes(1)); // the plain wait() needs a newer libstdc++ than the one of Alma 9
            if (orders.empty()) return; // what is held was let go of before that
            Order o = orders.front();
            orders.pop_front();
            if (o.what == At) {
                if (size.isEmpty() || space.isEmpty()) continue;
                // GNOME counts in the points of the picture, but its portal refuses all
                // that is not inside the size for programs: with a scale of 200% that is
                // three quarters of the screen. There the mouse goes on from where it is.
                const QPointF to(qBound(0., o.a, 1.), qBound(0., o.b, 1.)), most((size.width() - 1) / space.width(), (size.height() - 1) / space.height());
                const QPointF near(qMin(to.x(), most.x()), qMin(to.y(), most.y()));
                const bool all = near == to || (to.x() - near.x()) * space.width() + (to.y() - near.y()) * space.height() < 2; // the last point does not count
                if (all || !known) o.a = near.x() * space.width(), o.b = near.y() * space.height(), is = near, known = true, call(g, o, bad);
                if (!all) o = {By, (to.x() - is.x()) * size.width(), (to.y() - is.y()) * size.height()}, is = to, call(g, o, bad);
                moved.start();
                continue;
            }
            if (o.what == By) known = false, moved.start();
            call(g, o, bad);
        }
    }
    void call(std::unique_lock<std::mutex> &g, const Order &o, int &bad)
    {
        static const char *const names[] = {"NotifyPointerMotionAbsolute", "NotifyPointerMotion", "NotifyPointerButton", "NotifyPointerAxis", "NotifyPointerAxisDiscrete", "NotifyKeyboardKeycode"};
        QDBusMessage m = QDBusMessage::createMethodCall(PORTAL, "/org/freedesktop/portal/desktop", REMOTE, names[o.what]);
        QList<QVariant> a{QVariant::fromValue(session), QVariantMap()};
        if (o.what == At) a << node << o.a << o.b;
        else if (o.what == By || o.what == Axis) a << o.a << o.b;
        else if (o.what == Step) a << uint(o.a) << int(o.b);
        else a << int(o.a) << uint(o.b);
        m.setArguments(a), m.setAutoStartService(false);
        g.unlock();
        bool late = bus.call(m, QDBus::Block, 1000).errorName() == "org.freedesktop.DBus.Error.NoReply";
        g.lock(), bad = late ? bad + 1 : 0; // a portal that stopped does not hold the window for long
    }
    static int whole(int &left, int more) { left += more; int n = left / 120; left -= n * 120; return n; }
public:
    PortalHands(const QString &s, bool kde_) : session(s), kde(kde_) { work = std::thread([this] { run(); }); }
    ~PortalHands() override
    {
        { std::lock_guard<std::mutex> g(lock); stop = true; }
        news.notify_one(), work.join();
    }
    void look_at(uint n, QSizeF in, QSizeF s) { std::lock_guard<std::mutex> g(lock); node = n, space = in, size = s, known = false; }
    // the desktop says where the mouse is: somebody there moves it too
    void found(double x, double y) { std::lock_guard<std::mutex> g(lock); if (!moved.isValid() || moved.hasExpired(200)) is = {x, y}, known = true; }
    void at(double x, double y) override { std::lock_guard<std::mutex> g(lock); say(At, x, y); }
    void by(int dx, int dy) override { std::lock_guard<std::mutex> g(lock); say(By, dx, dy); }
    void button(int n, bool on) override { std::lock_guard<std::mutex> g(lock); say(Button, 0x110 + n, on); }
    void key(int code, bool on, bool again) override { std::lock_guard<std::mutex> g(lock); if (!again) say(Key, code, on); } // the desktop repeats it itself
    void wheel(int dx, int dy) override
    {
        std::lock_guard<std::mutex> g(lock);
        // a step of KDE is one point, which nobody would see: there it goes as a movement of 10, what programs take for one step
        if (kde) return say(Axis, dx / 12., dy / -12.);
        if (int n = whole(left_y, dy)) say(Step, 0, n);
        if (int n = whole(left_x, dx)) say(Step, 1, n);
    }
};
Capture *wayland_capture(); // where there is no such portal: hands_linux.cpp

// ---------------------------------------------------------------- the picture
#include "capture_grab.h"
class LinuxCapture : public QObject, public Capture {
    Q_OBJECT
    enum { Create, Devices, Sources, Begin };
    struct Node { uint id; QSize size; QPoint place; };
    std::vector<Node> nodes;
    int at = 0;
    bool far = false; // the RemoteDesktop portal is there
    std::shared_ptr<PortalHands> moves;
    QSize drawn; // points of the picture
    Want want;
    QDBusConnection bus = QDBusConnection::sessionBus();
    QString session, request;
    int step = 0, serial = 0;
    bool is_window = false, told = false;
    pw_thread_loop *loop = nullptr;
    pw_context *context = nullptr;
    pw_core *core = nullptr;
    pw_stream *stream = nullptr;
    spa_hook hook{};
    spa_video_info_raw format{};
    std::atomic<int> rate{30};
    // The portal of wlroots ends when the speed changes in the middle, and of
    // others it is not known. There as many come as the screen has, from the
    // start, and what is too much is left where it is.
    bool fixed = false;
    enum { Top = 120 };
    pw_buffer *held = nullptr; // the newest one, until its time comes
    spa_source *alarm = nullptr;
    qint64 due = 0;
    std::unique_ptr<Grab> grab; // capture_grab.h: the pictures come from the graphics card
    spa_source *again = nullptr;
public:
    ~LinuxCapture() override
    {
        if (loop) pw_thread_loop_stop(loop);
        if (stream) pw_stream_destroy(stream);
        if (core) pw_core_disconnect(core);
        if (context) pw_context_destroy(context);
        if (loop) pw_thread_loop_destroy(loop);
        if (!request.isEmpty()) bus.asyncCall(QDBusMessage::createMethodCall(PORTAL, request, "org.freedesktop.portal.Request", "Close"));
        if (!session.isEmpty()) bus.asyncCall(QDBusMessage::createMethodCall(PORTAL, session, "org.freedesktop.portal.Session", "Close"));
    }
    void start(const Want &w) override
    {
        want = w, rate = w.fps;
        // so that the question says who is asking; Qt does it only since 6.10, and older portals do not know it
        QDBusMessage m = QDBusMessage::createMethodCall(PORTAL, "/org/freedesktop/portal/desktop", "org.freedesktop.host.portal.Registry", "Register");
        m << QGuiApplication::desktopFileName() << QVariantMap(), bus.send(m);
        far = w.away && (property("AvailableDeviceTypes", REMOTE) & 3) == 3;
        if (w.away) watch_screens();
        if (gnome() && !w.settle && Grab::wanted()) if (grab = std::make_unique<Grab>(); !grab->open()) grab.reset();
        next();
    }
    std::shared_ptr<control::Hands> hands() override { return moves; }
    QList<QSize> screens() override { QList<QSize> l; for (const Node &n : nodes) l << n.size; return l; }
    int screen() override { return at; }
    static QString asks()
    {
        if ((property("AvailableDeviceTypes", REMOTE) & 3) != 3 || (property("version", REMOTE) >= 2 && !file().value("remote/portal").toString().isEmpty())) return {};
        if (gnome() && QGuiApplication::screens().size() > 1) return T("Next, your desktop asks too. There, turn on “Allow Remote Interaction”, mark each screen that your friend may see and press Share.", "Em seguida o seu ambiente também pergunta. Ali, ligue “Permitir interação remota”, marque cada tela que o seu amigo pode ver e clique em Compartilhar.");
        if (gnome()) return T("Next, your desktop asks too. There, turn on “Allow Remote Interaction”, choose the screen and press Share.", "Em seguida o seu ambiente também pergunta. Ali, ligue “Permitir interação remota”, escolha a tela e clique em Compartilhar.");
        return T("Next, your desktop asks too. Allow it there.", "Em seguida o seu ambiente também pergunta. Permita ali.");
    }
    static bool chosen(bool again) // only GNOME has them to be marked
    {
        if (!gnome() || QGuiApplication::screens().size() < 2 || !asks().isEmpty()) return false;
        if (again) file().remove("remote/portal");
        return true;
    }
    void screen(int n) override
    {
        if (n < 0 || n >= int(nodes.size()) || n == at || !loop) return;
        pw_thread_loop_lock(loop);
        at = n, last() = name_of(nodes[size_t(n)]), drawn = {};
        bool ok = renew();
        pw_thread_loop_unlock(loop);
        if (!ok) return end();
        none_yet(), aim();
    }
    void speed(int fps) override
    {
        rate = fps;
        if (!stream || fixed) return;
        pw_thread_loop_lock(loop);
        if (grab) return pw_thread_loop_unlock(loop); // see grabs()
        uint8_t b[2048];
        spa_pod_builder pod = SPA_POD_BUILDER_INIT(b, sizeof b);
        const spa_pod *params[] = {offer(pod)};
        pw_stream_update_params(stream, params, 1);
        pw_thread_loop_unlock(loop);
    }
private:
    void fail(const QString &why) { if (!told) told = true, QMetaObject::invokeMethod(this, [this, why] { if (failed) failed(why); }, Qt::QueuedConnection); }
    void end() { if (!told) told = true, QMetaObject::invokeMethod(this, [this] { if (over) over(); }, Qt::QueuedConnection); }
    static QString missing() { return T("This desktop has no screen sharing for Wayland. Install its xdg-desktop-portal.", "Este ambiente não tem compartilhamento de tela no Wayland. Instale o xdg-desktop-portal dele."); }
    static bool gnome() { return qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("GNOME"); }
    static bool kde() { return qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("KDE"); }
    // the desktop keeps the yes of the person: it gives a word for the next time, each one good for once
    static QSettings &file() { static QSettings f("enlace", "enlace"); return f; }
    bool as_before = false; // it was given such a word
    void remember(QVariantMap &o)
    {
        const QString t = file().value("remote/portal").toString();
        o["persist_mode"] = 2u;
        if (as_before = !t.isEmpty(); as_before) o["restore_token"] = t;
    }
    // where the mouse goes to: KDE counts in the points that programs see, the others in those of the picture
    void aim()
    {
        if (!moves || nodes.empty()) return;
        const Node &n = nodes[size_t(at)];
        moves->look_at(n.id, !gnome() || drawn.isEmpty() ? n.size : drawn, n.size);
    }
    // The portal tells how large a screen is once, at the start. When that is not
    // true any more, the mouse would go to the wrong place: a new one has to be
    // asked for, which the desktop gives without a question.
    QTimer calm;
    QList<QRect> before;
    static QList<QRect> layout() { QList<QRect> l; for (QScreen *s : QGuiApplication::screens()) l << s->geometry(); return l; }
    static QString name_of(const Node &n) { for (QScreen *s : QGuiApplication::screens()) if (s->geometry().topLeft() == n.place) return s->name(); return {}; }
    static QString &last() { static QString n; return n; } // the one that was seen, when another capture takes over
    bool fits() const
    {
        if (layout() != before) return false;
        if (!want.again) for (const Node &n : nodes) for (const QRect &r : before) if (r.topLeft() == n.place && r.size() != n.size) return false;
        return true;
    }
    void watch_screens()
    {
        before = layout(), calm.setSingleShot(true), calm.setInterval(400);
        connect(&calm, &QTimer::timeout, this, [this] { if (!nodes.empty() && !fits() && stale) before = layout(), stale(); });
        auto look = [this](QScreen *s) { connect(s, &QScreen::geometryChanged, &calm, qOverload<>(&QTimer::start)); };
        for (QScreen *s : QGuiApplication::screens()) look(s);
        connect(qApp, &QGuiApplication::screenAdded, this, [this, look](QScreen *s) { look(s), calm.start(); });
        connect(qApp, &QGuiApplication::screenRemoved, &calm, qOverload<>(&QTimer::start));
    }
    // CreateSession, SelectDevices, SelectSources, Start: each one answers later, with a signal
    void next()
    {
        static const char *const names[] = {"CreateSession", "SelectDevices", "SelectSources", "Start"};
        if (step == Devices && !far) step++;
        QString token = QString("enlace%1_%2").arg(QCoreApplication::applicationPid()).arg(QRandomGenerator::global()->generate());
        QVariantMap o{{"handle_token", token}};
        request = "/org/freedesktop/portal/desktop/request/" + bus.baseService().mid(1).replace('.', '_') + "/" + token;
        bus.connect(PORTAL, request, "org.freedesktop.portal.Request", "Response", this, SLOT(answer(uint, QVariantMap)));
        QDBusMessage m = QDBusMessage::createMethodCall(PORTAL, "/org/freedesktop/portal/desktop", far && step != Sources ? REMOTE : CAST, names[step]);
        QList<QVariant> a;
        if (step == Create) o["session_handle_token"] = token;
        else a << QVariant::fromValue(QDBusObjectPath(session));
        if (step == Devices) {
            o["types"] = 3u; // always both: KDE only remembers the answer to the very same question. What the friend may use is decided here
            if (property("version", REMOTE) >= 2) remember(o);
        }
        if (step == Sources) {
            uint cursors = property("AvailableCursorModes"), kinds = property("AvailableSourceTypes");
            o["types"] = want.away ? 1u : kinds & 3 ? kinds & 3 : 1u; // a screen or a window
            o["multiple"] = want.away; // each screen apart, to change between them
            if (want.away && cursors & 5) {
                o["cursor_mode"] = cursors & 4 ? 4u : 1u;
                point([](Pointer &p) { p.apart = true; });
            } else if (cursors & 2) o["cursor_mode"] = 2u;  // drawn in the picture
            if (want.away && !far && property("version") >= 4) remember(o);
        }
        if (step == Begin) a << QString();
        a << o, m.setArguments(a);
        // the person may take as long as they like to choose
        auto *w = new QDBusPendingCallWatcher(bus.asyncCall(m, 600000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
            c->deleteLater();
            QDBusPendingReply<QDBusObjectPath> r = *c;
            if (r.isError()) return fail(step ? r.error().message() : missing());
            if (r.value().path() == request) return; // portals from before 0.9 use another path
            request = r.value().path();
            bus.connect(PORTAL, request, "org.freedesktop.portal.Request", "Response", this, SLOT(answer(uint, QVariantMap)));
        });
    }
public:
    static uint property(const char *n, const char *of = CAST)
    {
        QDBusMessage m = QDBusMessage::createMethodCall(PORTAL, "/org/freedesktop/portal/desktop", "org.freedesktop.DBus.Properties", "Get");
        m << QString(of) << QString(n);
        QDBusReply<QVariant> r = QDBusConnection::sessionBus().call(m, QDBus::Block, 3000);
        return r.isValid() ? r.value().toUInt() : 0;
    }
private slots:
    void closed() { session.clear(), end(); } // stopped from the desktop
    void answer(uint code, const QVariantMap &r)
    {
        bus.disconnect(PORTAL, request, "org.freedesktop.portal.Request", "Response", this, SLOT(answer(uint, QVariantMap)));
        request.clear();
        if (code) return fail(code == 1 ? QString() : T("The desktop refused to share the screen.", "O ambiente recusou compartilhar a tela."));
        if (step == Create) {
            session = r["session_handle"].toString(); // a string, whatever the documentation once said
            if (session.isEmpty()) session = r["session_handle"].value<QDBusObjectPath>().path();
            bus.connect(PORTAL, session, "org.freedesktop.portal.Session", "Closed", this, SLOT(closed()));
        }
        if (step < Begin) return ++step, next();
        if (want.away) file().setValue("remote/portal", r["restore_token"].toString()), file().sync();
        std::vector<QPoint> places;
        const QDBusArgument streams = r["streams"].value<QDBusArgument>();
        if (streams.currentType() == QDBusArgument::ArrayType) for (streams.beginArray(); !streams.atEnd();) {
            QVariantMap p;
            Node n{};
            streams.beginStructure(), streams >> n.id >> p, streams.endStructure();
            if (nodes.empty()) is_window = p["source_type"].toUInt() == 2;
            QPoint where(0, 0);
            if (p.contains("position")) p["position"].value<QDBusArgument>() >> where;
            if (p.contains("size")) p["size"].value<QDBusArgument>() >> n.size;
            size_t k = 0; // from left to right
            while (k < places.size() && (places[k].x() < where.x() || (places[k].x() == where.x() && places[k].y() <= where.y()))) k++;
            n.place = where, places.insert(places.begin() + qsizetype(k), where), nodes.insert(nodes.begin() + qsizetype(k), n);
        }
        if (nodes.empty() && as_before) { // GNOME gives none at all when one of the screens of the last time is not there now, and the next time neither: it has to ask
            file().remove("remote/portal");
            bus.disconnect(PORTAL, session, "org.freedesktop.portal.Session", "Closed", this, SLOT(closed()));
            bus.asyncCall(QDBusMessage::createMethodCall(PORTAL, session, "org.freedesktop.portal.Session", "Close"));
            return session.clear(), step = Create, next();
        }
        if (nodes.empty()) return fail(missing());
        if (QScreen *s = QGuiApplication::primaryScreen()) for (size_t i = 0; i < nodes.size(); i++) if (places[i] == s->geometry().topLeft()) at = int(i); // the main one first
        for (size_t i = 0; want.again && !last().isEmpty() && i < nodes.size(); i++) if (name_of(nodes[i]) == last()) at = int(i);
        last() = name_of(nodes[size_t(at)]);
        uint node = nodes[size_t(at)].id;
        if (far && (r["devices"].toUInt() & 3)) moves = std::make_shared<PortalHands>(session, kde()), aim();
        if (far && !moves) { // GNOME asks for that with a switch of its own, which is off at first
            file().remove("remote/portal");
            return fail(T("The desktop shows the screen but does not allow the mouse and the keyboard. Try again and turn on “Allow Remote Interaction” in its question.",
                          "O ambiente mostra a tela, mas não liberou o mouse e o teclado. Tente de novo e ligue “Permitir interação remota” na pergunta dele."));
        }
        if (want.settle) return ready ? ready(false) : void(); // that was all
        if (want.away) calm.start();
        QDBusMessage m = QDBusMessage::createMethodCall(PORTAL, "/org/freedesktop/portal/desktop", CAST, "OpenPipeWireRemote");
        m << QVariant::fromValue(QDBusObjectPath(session)) << QVariantMap();
        QDBusReply<QDBusUnixFileDescriptor> fd = bus.call(m, QDBus::Block, 5000);
        if (!fd.isValid() || !fd.value().isValid() || !connect_to(fcntl(fd.value().fileDescriptor(), F_DUPFD_CLOEXEC, 5), node)) return fail(T("PipeWire did not hand over the picture.", "O PipeWire não entregou a imagem."));
        if (ready) ready(is_window);
    }
private:
    // what this side can take: as many pictures a second as were asked for. It says nothing about the size, because KWin 6.8 gives a virtual screen the size that is said here
    const spa_pod *offer(spa_pod_builder &pod) const
    {
        spa_fraction any = SPA_FRACTION(0, 1), fast = SPA_FRACTION(uint32_t(fixed ? +Top : rate.load()), 1), slow = SPA_FRACTION(1, 1);
        return static_cast<spa_pod *>(spa_pod_builder_add_object(&pod, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat,
            SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video), SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
            SPA_FORMAT_VIDEO_format, SPA_POD_CHOICE_ENUM_Id(5, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_RGBx, SPA_VIDEO_FORMAT_RGBA),
            SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&any),
            SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_CHOICE_RANGE_Fraction(&fast, &slow, &fast)));
    }
    bool connect_to(int fd, uint32_t node)
    {
        pipewire();
        if (fd < 0) return false;
        fixed = !(kde() || gnome()) || bus.interface()->isServiceRegistered("org.freedesktop.impl.portal.desktop.wlr").value();
        if (!(loop = pw_thread_loop_new("enlace-screen", nullptr)) || !(context = pw_context_new(pw_thread_loop_get_loop(loop), nullptr, 0))) return ::close(fd), false;
        if (!(core = pw_context_connect_fd(context, fd, nullptr, 0))) return false; // it closes the descriptor itself
        if (grab && !grab->ready()) grab.reset();
        if (grab) again = pw_loop_add_event(pw_thread_loop_get_loop(loop), [](void *d, uint64_t) { auto *c = static_cast<LinuxCapture *>(d); if (c->grab) if (c->grab.reset(); !c->renew()) c->end(); }, this);
        if (fixed || grab) alarm = pw_loop_add_timer(pw_thread_loop_get_loop(loop), [](void *d, uint64_t) { static_cast<LinuxCapture *>(d)->picture(); }, this);
        return look(node) && !pw_thread_loop_start(loop);
    }
    bool renew() // in the thread of PipeWire, or with it locked
    {
        spa_hook_remove(&hook), pw_stream_destroy(stream), stream = nullptr, held = nullptr;
        return look(nodes[size_t(at)].id);
    }
    // On the card, as many a second as the screen has: when fewer are asked for, GNOME
    // paints those that it left for later in the other way, the one that goes wrong.
    // What is too much is left where it is. No limit is a word that older ones do not know
    const spa_pod *grabs(spa_pod_builder &pod, spa_video_format what, bool limit) const
    {
        spa_fraction none = SPA_FRACTION(0, 1), most = SPA_FRACTION(1000, 1), least = SPA_FRACTION(1, 1);
        spa_pod_frame f, c;
        spa_pod_builder_push_object(&pod, &f, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat);
        spa_pod_builder_add(&pod, SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video), SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw), SPA_FORMAT_VIDEO_format, SPA_POD_Id(what), 0);
        spa_pod_builder_prop(&pod, SPA_FORMAT_VIDEO_modifier, SPA_POD_PROP_FLAG_MANDATORY | SPA_POD_PROP_FLAG_DONT_FIXATE);
        spa_pod_builder_push_choice(&pod, &c, SPA_CHOICE_Enum, 0), spa_pod_builder_long(&pod, int64_t(grab->says().ways[0]));
        for (uint32_t i = 0; i < grab->says().n; i++) spa_pod_builder_long(&pod, int64_t(grab->says().ways[i]));
        spa_pod_builder_pop(&pod, &c);
        spa_pod_builder_add(&pod, SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&none), 0);
        if (limit) spa_pod_builder_add(&pod, SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_CHOICE_RANGE_Fraction(&most, &least, &most), 0);
        else spa_pod_builder_add(&pod, SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_Fraction(&none), 0);
        return static_cast<const spa_pod *>(spa_pod_builder_pop(&pod, &f));
    }
    bool look(uint32_t node)
    {
        static const pw_stream_events events = [] { pw_stream_events e{}; e.version = PW_VERSION_STREAM_EVENTS;
            e.state_changed = [](void *d, pw_stream_state old, pw_stream_state now, const char *) {
                if (now == PW_STREAM_STATE_ERROR || (now == PW_STREAM_STATE_UNCONNECTED && old > PW_STREAM_STATE_CONNECTING)) static_cast<LinuxCapture *>(d)->end();
            };
            e.param_changed = [](void *d, uint32_t id, const spa_pod *p) { static_cast<LinuxCapture *>(d)->agreed(id, p); };
            e.remove_buffer = [](void *d, pw_buffer *b) { auto *c = static_cast<LinuxCapture *>(d); if (c->held == b) c->held = nullptr; };
            e.process = [](void *d) { static_cast<LinuxCapture *>(d)->came(); }; return e; }();
        stream = pw_stream_new(core, "Elo screen", pw_properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, "Screen", nullptr));
        if (!stream) return false;
        pw_stream_add_listener(stream, &hook, &events, this);
        uint8_t b[8192];
        spa_pod_builder pod = SPA_POD_BUILDER_INIT(b, sizeof b);
        const spa_pod *params[5];
        uint32_t n = 0;
        if (grab) for (bool limit : {false, true}) for (auto what : {SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRA}) params[n++] = grabs(pod, what, limit); // the first that both can is taken
        params[n++] = offer(pod);
        return !pw_stream_connect(stream, PW_DIRECTION_INPUT, node, pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS), params, n);
    }
    void agreed(uint32_t id, const spa_pod *p)
    {
        if (id != SPA_PARAM_Format || !p || spa_format_video_raw_parse(p, &format) < 0) return;
        if (QSize s(int(format.size.width), int(format.size.height)); s != drawn) QMetaObject::invokeMethod(this, [this, s] { drawn = s, aim(); }, Qt::QueuedConnection);
        uint8_t b[1024];
        spa_pod_builder pod = SPA_POD_BUILDER_INIT(b, sizeof b);
        const int one = int(sizeof(spa_meta_cursor) + sizeof(spa_meta_bitmap)), usual = one + 64 * 64 * 4, least = one + 4, most = one + 512 * 512 * 4;
        const bool there = grab && spa_pod_find_prop(p, nullptr, SPA_FORMAT_VIDEO_modifier);
        if (gnome()) fprintf(stderr, "enlace: the desktop leaves its pictures %s, %u x %u\n", there ? "on the card" : "in memory", format.size.width, format.size.height);
        if (!there) grab.reset(); // it did not want to
        // plain memory: every desktop can write there, whatever the graphics card
        const spa_pod *params[] = {
            static_cast<spa_pod *>(spa_pod_builder_add_object(&pod, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers, SPA_PARAM_BUFFERS_buffers, SPA_POD_CHOICE_RANGE_Int(there ? 8 : 4, there ? 4 : 2, there ? 16 : 8),
                SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int(there ? 1 << SPA_DATA_DmaBuf : (1 << SPA_DATA_MemFd) | (1 << SPA_DATA_MemPtr)))),
            static_cast<spa_pod *>(spa_pod_builder_add_object(&pod, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type, SPA_POD_Id(SPA_META_Header), SPA_PARAM_META_size, SPA_POD_Int(sizeof(spa_meta_header)))),
            static_cast<spa_pod *>(spa_pod_builder_add_object(&pod, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type, SPA_POD_Id(SPA_META_VideoCrop), SPA_PARAM_META_size, SPA_POD_Int(sizeof(spa_meta_region)))),
            static_cast<spa_pod *>(spa_pod_builder_add_object(&pod, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type, SPA_POD_Id(MetaTurn), SPA_PARAM_META_size, SPA_POD_Int(sizeof(uint32_t)))),
            static_cast<spa_pod *>(spa_pod_builder_add_object(&pod, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type, SPA_POD_Id(SPA_META_Cursor), SPA_PARAM_META_size, SPA_POD_CHOICE_RANGE_Int(usual, least, most)))};
        pw_stream_update_params(stream, params, want.away ? 5 : 4);
    }
    // where the pointer is, when it is not in the picture
    void cursor(pw_buffer *b)
    {
        auto *meta = static_cast<spa_meta *>(spa_buffer_find_meta(b->buffer, SPA_META_Cursor));
        if (!want.away || !meta || meta->size < sizeof(spa_meta_cursor) || !format.size.width || !format.size.height) return;
        auto *c = static_cast<const spa_meta_cursor *>(meta->data);
        QImage now;
        bool shown = c->id != 0, looks = false;
        if (shown && c->bitmap_offset >= sizeof(spa_meta_cursor) && c->bitmap_offset + sizeof(spa_meta_bitmap) <= meta->size) {
            auto *m = SPA_PTROFF(c, c->bitmap_offset, const spa_meta_bitmap);
            const uint32_t w = m->size.width, h = m->size.height;
            const QImage::Format f = m->format == SPA_VIDEO_FORMAT_RGBA ? QImage::Format_RGBA8888_Premultiplied : QImage::Format_ARGB32_Premultiplied;
            looks = true;
            if (w > 0 && h > 0 && w <= 512 && h <= 512 && (m->format == SPA_VIDEO_FORMAT_RGBA || m->format == SPA_VIDEO_FORMAT_BGRA) && m->offset && m->stride >= int(w * 4) &&
                uint64_t(c->bitmap_offset) + m->offset + uint64_t(m->stride) * h <= meta->size)
                now = QImage(SPA_PTROFF(m, m->offset, const uint8_t), int(w), int(h), m->stride, f).convertToFormat(QImage::Format_ARGB32);
            if (now.isNull() || clear(now)) shown = false, now = {};
        }
        point([&](Pointer &p) {
            p.seen = shown;
            if (c->id) p.x = double(c->position.x) / format.size.width, p.y = double(c->position.y) / format.size.height;
            if (looks) p.shape++, empty = now.isNull();
            if (!now.isNull()) p.image = now, p.hot = QPoint(c->hotspot.x, c->hotspot.y);
            if (empty) p.seen = false; // it stays hidden until it looks like something again
            if (moves && c->id) moves->found(p.x, p.y);
        });
    }
    bool empty = false;
    static bool clear(const QImage &i)
    {
        for (int y = 0; y < i.height(); y++) for (int x = 0; x < i.width(); x++) if (qAlpha(i.pixel(x, y))) return false;
        return true;
    }
    static qint64 now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ll + t.tv_nsec; }
    // a little more than asked for, so that a screen of about that speed loses none
    qint64 gap() const { return 900000000 / rate; }
    void came()
    {
        while (pw_buffer *n = pw_stream_dequeue_buffer(stream)) { // the newest one
            cursor(n);
            if (held && grab && !n->buffer->datas[0].chunk->size) { pw_stream_queue_buffer(stream, n); continue; } // only the cursor moved: the picture still waits
            if (held) pw_stream_queue_buffer(stream, held);
            held = n;
        }
        qint64 wait = due - now();
        if (!(fixed || grab) || wait < gap() / 4) return picture();
        wait += gap() / 2; // the next one is newer. If none comes, this is how the screen stays
        timespec t{time_t(wait / 1000000000), long(wait % 1000000000)};
        pw_loop_update_timer(pw_thread_loop_get_loop(loop), alarm, &t, nullptr, false);
    }
    void picture()
    {
        pw_buffer *b = std::exchange(held, nullptr);
        if (!b) return;
        due = qMax(due + gap(), now());
        const spa_data &d = b->buffer->datas[0];
        auto *head = static_cast<spa_meta_header *>(spa_buffer_find_meta_data(b->buffer, SPA_META_Header, sizeof(spa_meta_header)));
        auto *crop = static_cast<spa_meta_region *>(spa_buffer_find_meta_data(b->buffer, SPA_META_VideoCrop, sizeof(spa_meta_region)));
        auto *turn = static_cast<uint32_t *>(spa_buffer_find_meta_data(b->buffer, MetaTurn, sizeof(uint32_t)));
        bool bad = (head && (head->flags & SPA_META_HEADER_FLAG_CORRUPTED)) || (d.chunk->flags & SPA_CHUNK_FLAG_CORRUPTED) || !d.chunk->size; // only the cursor moved
        int w = int(format.size.width), h = int(format.size.height), x = 0, y = 0, stride = d.chunk->stride ? d.chunk->stride : w * 4;
        if (crop && crop->region.size.width && crop->region.size.height && crop->region.position.x >= 0 && crop->region.position.y >= 0 &&
            crop->region.position.x + int64_t(crop->region.size.width) <= w && crop->region.position.y + int64_t(crop->region.size.height) <= h)
            x = crop->region.position.x, y = crop->region.position.y, w = int(crop->region.size.width), h = int(crop->region.size.height);
        if (d.type == SPA_DATA_DmaBuf) {
            bool turned = false;
            const grab_ask q{format.modifier, format.size.width, format.size.height, d.chunk->offset, uint32_t(stride), uint32_t(x), uint32_t(y), uint32_t(w), uint32_t(h)};
            const bool got = bad || (grab && !(turn && *turn & 3) && grab->take(int(d.fd), q, &turned));
            if (got && !bad) put(grab->memory, w, h, w * 4, turned);
            pw_stream_queue_buffer(stream, b);
            if (!got && grab) pw_loop_signal_event(pw_thread_loop_get_loop(loop), again); // from the beginning in memory, so that a screen that does not change is shown again
            return;
        }
        if (d.data && !bad && stride >= int(format.size.width) * 4 && uint64_t(d.chunk->offset) + uint64_t(stride) * format.size.height <= d.maxsize)
            put(static_cast<uint8_t *>(d.data) + d.chunk->offset + size_t(y) * size_t(stride) + size_t(x) * 4, w, h, stride,
                format.format == SPA_VIDEO_FORMAT_RGBx || format.format == SPA_VIDEO_FORMAT_RGBA, turn ? int(*turn & 3) : 0);
        pw_stream_queue_buffer(stream, b);
    }
};
Capture *Capture::make(bool away)
{
    Capture *c = away && (LinuxCapture::property("AvailableDeviceTypes", REMOTE) & 3) != 3 ? wayland_capture() : nullptr;
    return c ? c : new LinuxCapture;
}
bool Capture::possible(QString *) { return true; } // the portal says it when there is none
QString Capture::asks() { return LinuxCapture::asks(); }
bool Capture::chosen(bool again) { return LinuxCapture::chosen(again); }
#include "capture_linux.moc"
