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
#include <algorithm>
#include <cstring>
#include <map>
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
        if (!(loop = pw_thread_loop_new("elo-sound", nullptr)) || !(context = pw_context_new(pw_thread_loop_get_loop(loop), nullptr, 0))) return false;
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
            PW_KEY_APP_NAME, "Elo", PW_KEY_NODE_NAME, "elo-screen", PW_KEY_NODE_AUTOCONNECT, "false", PW_KEY_NODE_LATENCY, "480/48000", "state.restore-props", "false", nullptr));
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
            if (who != "Elo") nodes[id] = who, ask(id, type), join();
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

// ---------------------------------------------------------------- the picture
class LinuxCapture : public QObject, public Capture {
    Q_OBJECT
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
        next();
    }
    void speed(int fps) override
    {
        rate = fps;
        if (!stream || fixed) return;
        pw_thread_loop_lock(loop);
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
    // CreateSession, SelectSources, Start: each one answers later, with a signal
    void next()
    {
        static const char *const names[] = {"CreateSession", "SelectSources", "Start"};
        QString token = QString("elo%1_%2").arg(QCoreApplication::applicationPid()).arg(QRandomGenerator::global()->generate());
        QVariantMap o{{"handle_token", token}};
        request = "/org/freedesktop/portal/desktop/request/" + bus.baseService().mid(1).replace('.', '_') + "/" + token;
        bus.connect(PORTAL, request, "org.freedesktop.portal.Request", "Response", this, SLOT(answer(uint, QVariantMap)));
        QDBusMessage m = QDBusMessage::createMethodCall(PORTAL, "/org/freedesktop/portal/desktop", CAST, names[step]);
        QList<QVariant> a;
        if (step == 0) o["session_handle_token"] = token;
        else a << QVariant::fromValue(QDBusObjectPath(session));
        if (step == 1) {
            uint cursors = property("AvailableCursorModes"), kinds = property("AvailableSourceTypes");
            o["types"] = kinds & 3 ? kinds & 3 : 1u; // a screen or a window
            o["multiple"] = false;
            if (cursors & 2) o["cursor_mode"] = 2u;  // drawn in the picture
        }
        if (step == 2) a << QString();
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
    static uint property(const char *n)
    {
        QDBusMessage m = QDBusMessage::createMethodCall(PORTAL, "/org/freedesktop/portal/desktop", "org.freedesktop.DBus.Properties", "Get");
        m << QString(CAST) << QString(n);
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
        if (step == 0) {
            session = r["session_handle"].toString(); // a string, whatever the documentation once said
            if (session.isEmpty()) session = r["session_handle"].value<QDBusObjectPath>().path();
            bus.connect(PORTAL, session, "org.freedesktop.portal.Session", "Closed", this, SLOT(closed()));
        }
        if (step < 2) return ++step, next();
        uint node = 0;
        bool found = false;
        const QDBusArgument streams = r["streams"].value<QDBusArgument>();
        if (streams.currentType() == QDBusArgument::ArrayType) for (streams.beginArray(); !streams.atEnd() && !found;) {
            QVariantMap p;
            streams.beginStructure(), streams >> node >> p, streams.endStructure();
            found = true, is_window = p["source_type"].toUInt() == 2;
        }
        if (!found) return fail(missing());
        QDBusMessage m = QDBusMessage::createMethodCall(PORTAL, "/org/freedesktop/portal/desktop", CAST, "OpenPipeWireRemote");
        m << QVariant::fromValue(QDBusObjectPath(session)) << QVariantMap();
        QDBusReply<QDBusUnixFileDescriptor> fd = bus.call(m, QDBus::Block, 5000);
        if (!fd.isValid() || !fd.value().isValid() || !connect_to(fcntl(fd.value().fileDescriptor(), F_DUPFD_CLOEXEC, 5), node)) return fail(T("PipeWire did not hand over the picture.", "O PipeWire não entregou a imagem."));
        if (ready) ready(is_window);
    }
private:
    // what this side can take: any size, and as many pictures a second as were asked for
    const spa_pod *offer(spa_pod_builder &pod) const
    {
        spa_rectangle size = SPA_RECTANGLE(1920, 1080), least = SPA_RECTANGLE(1, 1), most = SPA_RECTANGLE(16384, 16384);
        spa_fraction any = SPA_FRACTION(0, 1), fast = SPA_FRACTION(uint32_t(fixed ? +Top : rate.load()), 1), slow = SPA_FRACTION(1, 1);
        return static_cast<spa_pod *>(spa_pod_builder_add_object(&pod, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat,
            SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video), SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
            SPA_FORMAT_VIDEO_format, SPA_POD_CHOICE_ENUM_Id(5, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_RGBx, SPA_VIDEO_FORMAT_RGBA),
            SPA_FORMAT_VIDEO_size, SPA_POD_CHOICE_RANGE_Rectangle(&size, &least, &most),
            SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&any),
            SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_CHOICE_RANGE_Fraction(&fast, &slow, &fast)));
    }
    bool connect_to(int fd, uint32_t node)
    {
        pipewire();
        if (fd < 0) return false;
        const QString desk = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
        fixed = !(desk.contains("KDE") || desk.contains("GNOME")) || bus.interface()->isServiceRegistered("org.freedesktop.impl.portal.desktop.wlr").value();
        if (!(loop = pw_thread_loop_new("elo-screen", nullptr)) || !(context = pw_context_new(pw_thread_loop_get_loop(loop), nullptr, 0))) return ::close(fd), false;
        if (!(core = pw_context_connect_fd(context, fd, nullptr, 0))) return false; // it closes the descriptor itself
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
        if (fixed) alarm = pw_loop_add_timer(pw_thread_loop_get_loop(loop), [](void *d, uint64_t) { static_cast<LinuxCapture *>(d)->picture(); }, this);
        uint8_t b[2048];
        spa_pod_builder pod = SPA_POD_BUILDER_INIT(b, sizeof b);
        const spa_pod *params[] = {offer(pod)};
        return !pw_stream_connect(stream, PW_DIRECTION_INPUT, node, pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS), params, 1) && !pw_thread_loop_start(loop);
    }
    void agreed(uint32_t id, const spa_pod *p)
    {
        if (id != SPA_PARAM_Format || !p || spa_format_video_raw_parse(p, &format) < 0) return;
        uint8_t b[1024];
        spa_pod_builder pod = SPA_POD_BUILDER_INIT(b, sizeof b);
        // plain memory: every desktop can write there, whatever the graphics card
        const spa_pod *params[] = {
            static_cast<spa_pod *>(spa_pod_builder_add_object(&pod, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers, SPA_PARAM_BUFFERS_buffers, SPA_POD_CHOICE_RANGE_Int(4, 2, 8),
                SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int((1 << SPA_DATA_MemFd) | (1 << SPA_DATA_MemPtr)))),
            static_cast<spa_pod *>(spa_pod_builder_add_object(&pod, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type, SPA_POD_Id(SPA_META_Header), SPA_PARAM_META_size, SPA_POD_Int(sizeof(spa_meta_header)))),
            static_cast<spa_pod *>(spa_pod_builder_add_object(&pod, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type, SPA_POD_Id(SPA_META_VideoCrop), SPA_PARAM_META_size, SPA_POD_Int(sizeof(spa_meta_region)))),
            static_cast<spa_pod *>(spa_pod_builder_add_object(&pod, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type, SPA_POD_Id(MetaTurn), SPA_PARAM_META_size, SPA_POD_Int(sizeof(uint32_t))))};
        pw_stream_update_params(stream, params, 4);
    }
    static qint64 now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ll + t.tv_nsec; }
    // a little more than asked for, so that a screen of about that speed loses none
    qint64 gap() const { return 900000000 / rate; }
    void came()
    {
        while (pw_buffer *n = pw_stream_dequeue_buffer(stream)) { // the newest one
            if (held) pw_stream_queue_buffer(stream, held);
            held = n;
        }
        qint64 wait = due - now();
        if (!alarm || wait < gap() / 4) return picture();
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
        if (d.data && !bad && stride >= int(format.size.width) * 4 && uint64_t(d.chunk->offset) + uint64_t(stride) * format.size.height <= d.maxsize)
            put(static_cast<uint8_t *>(d.data) + d.chunk->offset + size_t(y) * size_t(stride) + size_t(x) * 4, w, h, stride,
                format.format == SPA_VIDEO_FORMAT_RGBx || format.format == SPA_VIDEO_FORMAT_RGBA, turn ? int(*turn & 3) : 0);
        pw_stream_queue_buffer(stream, b);
    }
};
Capture *Capture::make() { return new LinuxCapture; }
bool Capture::possible(QString *) { return true; } // the portal says it when there is none
#include "capture_linux.moc"
