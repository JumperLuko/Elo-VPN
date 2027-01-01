// SPDX-License-Identifier: GPL-3.0-or-later

#include "screen_codec.h"
#include "card.h"
#include "shades.h"
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <libyuv/convert.h>
#include <libyuv/convert_argb.h>
#include <libyuv/convert_from.h>
#include <libyuv/scale.h>
#include <poll.h>
#include <spawn.h>
#include <string>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <thread>
#include <utility>
#include <unistd.h>

static double now_ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static std::string beside_me(const char *name) // these programs are next to the window
{
    if (const char *t = ::getenv("CARD_PRETEND"); t && !strcmp(name, "enlace-card")) return t; // the tests: a card that is only pretended
    char p[4096];
    ssize_t n = ::readlink("/proc/self/exe", p, sizeof p);
    std::string s(p, size_t(std::max<ssize_t>(0, n)));
    return s.substr(0, s.rfind('/') + 1) + name;
}
static bool there(const char *name) { return !::access(beside_me(name).c_str(), X_OK); }

enum { Failures = 2, PictureTime = 1000, OpenTime = 5000, Silent = 900 };
static std::atomic<int> failed{0};          // since the window opened: a card that fails again is left alone
static std::atomic<int> without{0};         // the codecs that this card does not make
static std::atomic<bool> wanted{true}, deaf{false}; // deaf: this driver does not hear of another rate
std::function<void(bool)> ScreenEncoder::stuck;
// H.264 looks worse than VP9, and it was the one that hung a card with its
// driver. It is opened, so that another Enlace may send it, but only the tests make it
static int sent() { static const int all = CARD_AV1 | CARD_HEVC | (::getenv("CARD_H264") ? CARD_H264 : 0); return all; }

class Beside {
    pid_t pid = 0;
    int fd = -1;
    double asked = 0;
    bool card = false, silent = false;
    // A card that hangs is reset by the system after about two seconds, and the
    // whole desktop may go with it. So it is written down before that, and the
    // card stays off until the person wants it again.
    void tell(bool b) { silent = b; if (ScreenEncoder::stuck) ScreenEncoder::stuck(b); }
public:
    uint8_t *memory = nullptr;
    ~Beside() { close(); if (memory) ::munmap(memory, CARD_MEMORY); }
    uint8_t *picture() const { return memory + CARD_BYTES; }
    bool on() const { return pid > 0; }
    void close()
    {
        if (fd >= 0) ::close(fd);
        if (pid > 0) { ::kill(pid, SIGKILL); while (::waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {} }
        pid = 0, fd = -1;
        if (std::exchange(silent, false)) wanted = false; // it never answered
    }
    bool open(const char *name, const char *how)
    {
        close(), card = !strcmp(name, "enlace-card");
        if (memory) ::munmap(memory, CARD_MEMORY), memory = nullptr;
        int of = ::memfd_create("enlace-card", MFD_CLOEXEC | MFD_ALLOW_SEALING), s[2]; // it costs only what is written in it
        if (of < 0) return false;
        // it can never become smaller under this program
        void *p = ::ftruncate(of, CARD_MEMORY) || ::fcntl(of, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL) ? MAP_FAILED : ::mmap(nullptr, CARD_MEMORY, PROT_READ | PROT_WRITE, MAP_SHARED, of, 0);
        if (p == MAP_FAILED || ::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, s)) { if (p != MAP_FAILED) ::munmap(p, CARD_MEMORY); ::close(of); return false; }
        memory = static_cast<uint8_t *>(p);
        int far = ::fcntl(of, F_DUPFD_CLOEXEC, 10), other = ::fcntl(s[1], F_DUPFD_CLOEXEC, 10); // far from 0 to 3, where they go in the other process
        ::close(of), ::close(s[1]);
        posix_spawn_file_actions_t f;
        posix_spawnattr_t a;
        sigset_t none, every;
        sigemptyset(&none), sigfillset(&every);
        posix_spawn_file_actions_init(&f), posix_spawnattr_init(&a);
        posix_spawn_file_actions_adddup2(&f, other, 0), posix_spawn_file_actions_adddup2(&f, other, 1), posix_spawn_file_actions_addopen(&f, 2, "/dev/null", O_WRONLY, 0), posix_spawn_file_actions_adddup2(&f, far, 3);
        posix_spawnattr_setflags(&a, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF), posix_spawnattr_setsigmask(&a, &none), posix_spawnattr_setsigdefault(&a, &every);
        // of the environment only what chooses the driver. Nothing is kept on the disk
        std::vector<std::string> keep{"MESA_SHADER_CACHE_DISABLE=true"};
        for (const char *k : {"LIBVA_DRIVER_NAME", "LIBVA_DRIVERS_PATH", "CARD_CRASH", "CARD_HANG", "CARD_SLOW"}) if (const char *v = ::getenv(k)) keep.push_back(std::string(k) + "=" + v);
        std::vector<char *> env;
        for (auto &k : keep) env.push_back(k.data());
        env.push_back(nullptr);
        const std::string exe = beside_me(name);
        const char *args[] = {name, how, "3", nullptr};
        int e = ::posix_spawn(&pid, exe.c_str(), &f, &a, const_cast<char **>(args), env.data());
        posix_spawn_file_actions_destroy(&f), posix_spawnattr_destroy(&a);
        ::close(far), ::close(other), fd = s[0];
        if (e) pid = 0, close();
        return !e;
    }
    bool ask(const card_ask &q) { return asked = now_ms(), on() && ::send(fd, &q, sizeof q, MSG_NOSIGNAL) == ssize_t(sizeof q); }
    // 1: it answered, 0: not yet, -1: it is gone
    int hear(card_say &s, int ms)
    {
        const double end = now_ms() + ms;
        for (size_t got = 0; on();) {
            pollfd p{fd, POLLIN, 0};
            const double until = card && !silent ? std::min(end, asked + Silent) : end;
            int r = ::poll(&p, 1, std::max(0, int(std::ceil(until - now_ms()))));
            if (r < 0 && errno == EINTR) continue;
            if (!r && card && !silent && now_ms() >= asked + Silent) tell(true);
            if (!r && now_ms() < end) continue;
            if (!r && !got) return 0;
            ssize_t k = r > 0 ? ::recv(fd, reinterpret_cast<char *>(&s) + got, sizeof s - got, 0) : 0;
            if (k <= 0) break;
            if ((got += size_t(k)) == sizeof s) return silent ? tell(false) : void(), 1; // only slow
        }
        return close(), -1;
    }
    bool does(const card_ask &q, card_say &s, int ms) { return ask(q) && hear(s, ms) == 1 && s.what == q.what; }
};
// three planes, with room for what the SIMD code reads past the end
struct Lines {
    std::vector<uint8_t> all;
    int w = 0, h = 0;
    void size(int nw, int nh) { if (nw != w || nh != h) w = nw, h = nh, all.assign(size_t(w) * size_t(h) * 3 / 2 + 64, 0); }
    uint8_t *y() { return all.data(); }
    uint8_t *u() { return y() + size_t(w) * size_t(h); }
    uint8_t *v() { return u() + size_t(w) * size_t(h) / 4; }
};

// ---- who shows
struct ScreenEncoder::State {
    std::unique_ptr<VideoEncoder> vp9 = std::make_unique<VideoEncoder>();
    std::unique_ptr<Beside> card;
    Lines whole, small;
    int height = 1080, fps = 30, kbit = 4000;
    int others = 0;                         // what everybody opens
    int codec = 0, w = 0, h = 0;            // of the card, while it is in use
    int asked = 0, aw = 0, ah = 0, af = 0;  // it was asked to begin, with these
    bool full = true;
    int none = 0, nw_none = 0, nh_none = 0;  // what it does not make in this size
    double asked_at = 0;
    double since = 0; int64_t bytes = 0; int opened_at = 0; // whether the card keeps to the rate

    int best(int nw, int nh)
    {
        if (nw != nw_none || nh != nh_none) none = 0;
        return wanted && failed < Failures ? sent() & others & ~without & ~none : 0;
    }
    void leave() { codec = asked = 0, w = h = 0, full = true, card.reset(); } // VP9 from now on
    void broke(int n = 1) { failed += n, leave(); }
    // the size that goes out: the same as in VideoEncoder
    bool size_of(const Picture &p, int &nw, int &nh) const
    {
        nw = p.w & ~1, nh = p.h & ~1;
        if (nw < 16 || nh < 16 || nw > 16384 || nh > 16384) return false;
        if (int most = height * 32 / 9; std::min(nw, nh) > height || std::max(nw, nh) > most) fit_picture(nw, nh, nw > nh ? most : height, nw > nh ? height : most, nw, nh);
        nw = std::max(16, nw), nh = std::max(16, nh);
        return true;
    }
    void begin(int codecs, int nw, int nh)
    {
        if (int64_t(nw) * nh > CARD_POINTS) return;
        if (!card) card = std::make_unique<Beside>();
        if (!card->on() && !card->open("enlace-card", "send")) return broke();
        if (!card->ask({'O', uint32_t(codecs), uint32_t(nw), uint32_t(nh), uint32_t(fps), uint32_t(kbit), 0, 0})) return broke();
        asked = codecs, aw = nw, ah = nh, af = fps, asked_at = now_ms(), opened_at = kbit;
    }
    // VP9 goes on until the card is ready
    void look(int nw, int nh, bool wait)
    {
        card_say r{};
        if (!asked) return;
        int k = card->hear(r, wait ? OpenTime : 0);
        if (!k && now_ms() - asked_at < OpenTime) return;
        if (k < 1) return broke();
        // It was asked for the better ones first. What it does not make in a usual size it never makes
        int missing = asked & (r.what == 'X' ? CARD_CODECS : int(r.codec) - 1);
        none |= missing, nw_none = aw, nh_none = ah;
        if (aw >= 1280 && ah >= 720 && aw * ah <= 1920 * 1088) without |= missing;
        if (r.what == 'X' || !(r.codec & uint32_t(asked & others))) return leave();
        asked = 0;
        if (aw != nw || ah != nh || af != fps) { begin(int(r.codec), nw, nh); return wait ? look(nw, nh, true) : void(); }
        codec = int(r.codec), w = nw, h = nh, full = true, since = 0, bytes = 0;
        vp9 = std::make_unique<VideoEncoder>(), vp9->goal(height, fps, kbit); // its memory goes back
    }
    void put(const Picture &p)
    {
        const int pw = p.w & ~1, ph = p.h & ~1;
        uint8_t *y = card->picture(), *uv = y + size_t(w) * size_t(h);
        if (pw == w && ph == h) return exact_shades(p, w, h, y, w, uv, uv + 1, w, 2, true);
        whole.size(pw, ph);
        exact_shades(p, pw, ph, whole.y(), pw, whole.u(), whole.v(), pw / 2, 1, true);
        small.size(w, h);
        libyuv::I420Scale(whole.y(), pw, whole.u(), pw / 2, whole.v(), pw / 2, pw, ph, small.y(), w, small.u(), w / 2, small.v(), w / 2, w, h, libyuv::kFilterBox);
        libyuv::I420ToNV12(small.y(), w, small.u(), w / 2, small.v(), w / 2, y, w, uv, w, w, h);
    }
    bool press(std::vector<uint8_t> &out, bool &key) // false: the card failed
    {
        card_say r{};
        out.clear(), key = false;
        const double t = now_ms();
        if (!card->does({'E', uint32_t(codec), uint32_t(w), uint32_t(h), uint32_t(fps), uint32_t(kbit), 0, full}, r, PictureTime) || r.size > CARD_BYTES)
            return broke(now_ms() - t < PictureTime ? 1 : Failures), false; // one that hangs holds everything up: it gets no second chance
        if (!r.size) return true;
        key = r.full, full = full && !key;
        const uint8_t head[5] = {uint8_t(codec | (key ? CARD_FULL : 0)), uint8_t(w >> 8), uint8_t(w), uint8_t(h >> 8), uint8_t(h)};
        out.reserve(r.size + 5), out.insert(out.end(), head, head + 5), out.insert(out.end(), card->memory, card->memory + r.size);
        keeps(r.size);
        return true;
    }
    // A driver may ignore another rate in the middle: then it begins again with
    // the new one, which costs a full picture, but never the connection.
    void keeps(uint32_t n)
    {
        const double t = now_ms();
        if (!since) since = t, bytes = 0;
        bytes += n;
        if (t - since < 2000) return;
        const double went = double(bytes) * 8 / (t - since);
        since = 0;
        if (kbit < opened_at * 3 / 4 && went > kbit * 1.5) deaf = true;
        if (deaf && std::abs(kbit - opened_at) > opened_at / 4) begin(codec, w, h), codec = 0, look(aw, ah, true);
    }
};
ScreenEncoder::ScreenEncoder() : s(new State) {}
ScreenEncoder::~ScreenEncoder() = default;
bool ScreenEncoder::use(int on) { if (on > 0) failed = 0; return on < 0 ? wanted.load() : (wanted = on != 0); }
bool ScreenEncoder::possible() { return wanted && failed < Failures && (sent() & ~without) && here(); }
bool ScreenEncoder::here()
{
    if (!there("enlace-card")) return false;
    if (::getenv("CARD_PRETEND")) return true;
    for (int i = 128; i < 136; i++) if (!::access(("/dev/dri/renderD" + std::to_string(i)).c_str(), R_OK | W_OK)) return true;
    return false;
}
void ScreenEncoder::opens(int codecs)
{
    s->others = codecs & CARD_CODECS;
    if (s->codec && !(s->codec & s->others)) s->leave();
}
int ScreenEncoder::codec() const { return s->codec; }
void ScreenEncoder::goal(int height, int fps, int kbit)
{
    if (height == s->height && fps == s->fps) return rate(kbit);
    s->height = height, s->fps = fps, s->kbit = kbit, s->vp9->goal(height, fps, kbit);
}
void ScreenEncoder::rate(int kbit) { s->kbit = kbit, s->vp9->rate(kbit); }
void ScreenEncoder::restart() { s->full = true, s->vp9->restart(); }
int ScreenEncoder::width() const { return s->codec ? s->w : s->vp9->width(); }
int ScreenEncoder::height() const { return s->codec ? s->h : s->vp9->height(); }
bool ScreenEncoder::encode(const Picture &p, int64_t ms, std::vector<uint8_t> &out, bool &full)
{
    int w, h;
    if (!s->size_of(p, w, h)) return out.clear(), false;
    if (!s->codec && !s->asked) if (int k = s->best(w, h)) s->begin(k, w, h);
    if (s->codec && (!wanted || w != s->w || h != s->h || s->fps != s->af)) { // another size, or the person turned it off
        const int k = s->codec;
        s->codec = 0;
        if (wanted) s->begin(k, w, h), s->look(w, h, true);
        else s->leave();
    } else s->look(w, h, false);
    if (s->codec) {
        s->put(p);
        if (s->press(out, full)) return true;
    }
    return s->vp9->encode(p, ms, out, full);
}
bool ScreenEncoder::again(int64_t ms, std::vector<uint8_t> &out, bool &full)
{
    if (!s->codec) return s->vp9->again(ms, out, full);
    s->press(out, full); // when it failed, VP9 waits for a new picture: see width()
    return true;
}

// ---- who watches
struct ScreenDecoder::State {
    VideoDecoder vp9;
    std::unique_ptr<Beside> beside;
    bool quick, card = false;               // card: it is enlace-card and not enlace-media
    bool open = false;                      // the last picture is in the memory of the other program
    int no_card = 0, no = 0;                // the codecs that did not open, there and at all
    int codec = 0, w = 0, h = 0, row = 0, high = 0;
    bool nv12 = false, lost = true;         // lost: only a full picture helps now
    char tell = 0;
    mutable Lines planes, small;
    double took = 0, came = 0, gap = 0;
    int seen = 0;
    explicit State(bool q) : quick(q) {}
    int mine() const { return there("enlace-media") ? CARD_CODECS & ~no : 0; }
    void ask_full() { tell = char('0' + mine()), lost = true, beside.reset(), took = gap = came = 0, seen = 0; }
    bool start(int k)
    {
        card = !quick && wanted && !(no_card & k) && failed < Failures && there("enlace-card");
        beside = std::make_unique<Beside>();
        return beside->open(card ? "enlace-card" : "enlace-media", card ? "watch" : "live");
    }
    void bad(int k) // what opened it did not: the next way, from a full picture on
    {
        (card ? no_card : no) |= k, ask_full();
    }
    // the card gives its picture back later than the processor would. When it
    // does not keep up with what comes, the processor takes over
    void watch(double t)
    {
        const double n = now_ms();
        if (came) gap += (std::min(n - came, 200.) - gap) / 60, took += (t - took) / 60, seen++;
        came = n;
        if (card && seen > 120 && took > gap * .6) bad(codec); // the rest of the time is to draw it
    }
};
ScreenDecoder::ScreenDecoder(bool quick) : s(new State(quick)) {}
ScreenDecoder::~ScreenDecoder() = default;
void ScreenDecoder::asked() { s->tell = char('0' + s->mine()); }
char ScreenDecoder::says() { return std::exchange(s->tell, char(0)); }
int ScreenDecoder::codec() const { return s->open ? s->codec : 0; }
bool ScreenDecoder::on_card() const { return s->open && s->card; }
int ScreenDecoder::width() const { return s->open ? s->w : s->vp9.width(); }
int ScreenDecoder::height() const { return s->open ? s->h : s->vp9.height(); }
bool ScreenDecoder::decode(const uint8_t *data, size_t n)
{
    if (!n) return false;
    if (data[0] & 0x80) { // VP9
        if (s->open || s->beside) s->open = false, s->lost = true, s->beside.reset();
        return s->vp9.decode(data, n);
    }
    const int k = data[0] & CARD_CODECS, w = n > 5 ? data[1] << 8 | data[2] : 0, h = n > 5 ? data[3] << 8 | data[4] : 0;
    if ((data[0] & ~(CARD_CODECS | CARD_FULL)) || !k || (k & (k - 1)) || w < 16 || h < 16 || n - 5 > size_t(CARD_BYTES - 64)) return false; // not an Enlace
    if (s->no & k) return true;                        // it was told already
    if (s->lost && !(data[0] & CARD_FULL)) return true; // from before the full one that was asked for
    if (k != s->codec) s->beside.reset();
    s->codec = k;
    if (!s->beside && !s->start(k)) return s->bad(k), true;
    const double t = now_ms();
    card_say r{};
    memcpy(s->beside->memory, data + 5, n - 5);
    const bool first = s->lost;
    if (!s->beside->does({'D', uint32_t(k), 0, 0, 0, 0, uint32_t(n - 5), 0}, r, first ? OpenTime : PictureTime) && r.what != 'N') return s->open = false, s->bad(k), true;
    if (r.what == 'N') return s->lost = false, true;
    // nothing that the other program says is taken as it is
    if (r.w < uint32_t(w) || r.h < uint32_t(h) || r.w > 16384 || r.h > 16384 || r.row < r.w || r.row > 16384 || r.row % 2 || uint64_t(r.row) * (r.h + (r.h + 1) / 2) > uint64_t(CARD_POINTS) / 2 * 3)
        return s->open = false, s->bad(k), true;
    s->w = w, s->h = h, s->row = int(r.row), s->high = int(r.h), s->nv12 = r.nv12, s->open = true, s->lost = false;
    if (!first) s->watch(now_ms() - t);
    return true;
}
bool ScreenDecoder::draw(uint8_t *out, int stride, int w, int h) const
{
    if (!s->open) return s->vp9.draw(out, stride, w, h);
    if (!s->beside || w < 2 || h < 2) return false;
    const uint8_t *y = s->beside->picture(), *u = y + size_t(s->row) * size_t(s->high), *v = u + size_t(s->row / 2) * size_t((s->high + 1) / 2);
    int sy = s->row, su = sy / 2, sv = su;
    if (s->nv12) {
        const int cw = (s->w + 1) / 2, ch = (s->h + 1) / 2;
        s->planes.size(cw * 2, ch * 2);
        if (libyuv::NV12ToI420(y, sy, u, sy, s->planes.y(), cw * 2, s->planes.u(), cw, s->planes.v(), cw, s->w, s->h)) return false;
        y = s->planes.y(), u = s->planes.u(), v = s->planes.v(), sy = cw * 2, su = sv = cw;
    }
    if (w != s->w || h != s->h) {
        const int cw = (w + 1) / 2, ch = (h + 1) / 2;
        s->small.size(cw * 2, ch * 2);
        if (libyuv::I420Scale(y, sy, u, su, v, sv, s->w, s->h, s->small.y(), cw * 2, s->small.u(), cw, s->small.v(), cw, w, h, w < s->w ? libyuv::kFilterBox : libyuv::kFilterBilinear)) return false;
        y = s->small.y(), u = s->small.u(), v = s->small.v(), sy = cw * 2, su = sv = cw;
    }
    return !libyuv::J420ToARGB(y, sy, u, su, v, sv, out, stride, w, h);
}
