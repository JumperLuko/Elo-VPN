// SPDX-License-Identifier: GPL-3.0-or-later
// The picture of a shared screen from one side to the other, with a card that
// is only pretended (see src/card.c): who starts with what, what happens when
// the card stops, and when what comes is not a picture at all. Each case runs
// in a process of its own, because a card that failed is remembered.
#include "../src/card.h"
#include "../src/card_picture.h"
#include "../src/screen_codec.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <functional>
#include <string>
#include <sys/mman.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

static int bad;
static void ok(const char *n, bool v, const std::string &x = "") { bad += !v; printf("%s card: %s%s%s\n", v ? "PASS" : "FAIL", n, x.empty() ? "" : "  ", x.c_str()), fflush(stdout); }
struct Scene {
    int w, h;
    std::vector<uint8_t> px;
    bool noise = false;
    Scene(int w_, int h_) : w(w_), h(h_), px(size_t(w_) * h_ * 4) {}
    Picture at(int n)
    {
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            uint8_t *p = &px[(size_t(y) * w + x) * 4];
            p[0] = uint8_t(255 * x / w), p[1] = uint8_t(255 * y / h), p[2] = uint8_t(((x + n * 4) / 40 + y / 40) % 2 ? 200 : 40), p[3] = 255;
            if (noise) p[1] = uint8_t(90 + ((x * 7919 + y * 104729 + n * 31) * 2654435761u >> 26)); // not more, or the encoder cannot make it small enough
        }
        return {px.data(), w, h, w * 4, false};
    }
};
// as the desktop leaves it on the card: in the middle of something larger, with
// rows that have a gap at the end. The pretended card takes any file for one
static int out, refused; // the buffers that did not come back yet
static std::shared_ptr<CardPicture> on_card(Picture &p, bool rgb = false)
{
    auto c = std::make_shared<CardPicture>();
    c->x = 24, c->y = 10, c->all_w = p.w + 50, c->all_h = p.h + 30, c->row = c->all_w * 4 + 96, c->offset = 4096;
    const size_t all = size_t(c->offset) + size_t(c->row) * size_t(c->all_h);
    c->fd = memfd_create("picture", MFD_CLOEXEC);
    auto *m = ftruncate(c->fd, off_t(all)) ? MAP_FAILED : mmap(nullptr, all, PROT_READ | PROT_WRITE, MAP_SHARED, c->fd, 0);
    if (m == MAP_FAILED) abort();
    memset(m, 0xff, all);
    for (int y = 0; y < p.h; y++) for (int x = 0; x < p.w; x++) {
        uint8_t *o = static_cast<uint8_t *>(m) + c->offset + size_t(c->y + y) * size_t(c->row) + size_t(c->x + x) * 4;
        const uint8_t *i = p.data + size_t(y) * size_t(p.stride) + size_t(x) * 4;
        o[0] = i[rgb ? 2 : 0], o[1] = i[1], o[2] = i[rgb ? 0 : 2];
    }
    munmap(m, all);
    out++, c->back = [] { out--; }, c->refuse = [] { refused++; };
    return p.data = nullptr, p.stride = 0, p.rgb = rgb, p.card = c.get(), c;
}
static double alike(const std::vector<uint8_t> &a, const std::vector<uint8_t> &b)
{
    double e = 0;
    size_t n = 0;
    for (size_t i = 0; i < a.size(); i++) if (i % 4 != 3) { double d = double(a[i]) - b[i]; e += d * d, n++; }
    return e > 0 ? 10 * std::log10(255. * 255. * double(n) / e) : 100;
}
// one side and the other, without a network between them
struct Two {
    ScreenEncoder enc;
    ScreenDecoder dec;
    Scene scene;
    std::vector<uint8_t> bytes, seen;
    int n = 0, last = 0, sent = 0;
    size_t all = 0;
    bool full = false, answers = true, there = false; // there: the pictures are on the card
    std::shared_ptr<CardPicture> card;
    Two(int w, int h, bool quick = false, int height = 1080, int fps = 30) : dec(quick), scene(w, h) { enc.goal(height, fps, 6000); }
    void hello() { dec.asked(); }
    bool step()
    {
        Picture p = scene.at(n++);
        if (char c = answers ? dec.says() : 0) enc.opens(c - '0'), enc.restart();
        if (card = nullptr; there && !refused) card = on_card(p, n & 1); // a refused one comes in memory from then on
        if (!enc.encode(p, n * 33, bytes, full)) return false;
        if (bytes.empty()) return true;
        sent++, all += bytes.size(), last = enc.codec();
        return dec.decode(bytes.data(), bytes.size());
    }
    double looks() // libx265, which pretends to be the card, holds two pictures back. No card does
    {
        if (last == CARD_HEVC) scene.at(n - 3);
        const int w = dec.width(), h = dec.height();
        if (w != scene.w || h != scene.h) return -1;
        seen.assign(scene.px.size(), 0);
        return dec.draw(seen.data(), w * 4, w, h) ? alike(scene.px, seen) : -2;
    }
    bool until(int codec, int most = 200) { while (most--) { if (!step()) return false; if (last == codec && dec.codec() == codec) return true; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } return false; }
};
static std::string num(double x) { char b[40]; snprintf(b, sizeof b, "%.1f", x); return b; }
static void apart(const char *name, std::function<void()> f)
{
    fflush(stdout);
    pid_t p = fork();
    if (!p) { alarm(120), f(), fflush(stdout); _exit(bad > 100 ? 100 : bad); }
    int st = 0;
    waitpid(p, &st, 0);
    if (WIFSIGNALED(st)) ok(name, false, "it ended with signal " + std::to_string(WTERMSIG(st)));
    else bad += WEXITSTATUS(st);
}

int main()
{
    char me[4096] = {};
    if (::readlink("/proc/self/exe", me, sizeof me - 1) < 1) return 1;
    setenv("CARD_PRETEND", (std::string(me).substr(0, std::string(me).rfind('/')) + "/elo-card").c_str(), 1);
    apart("an Elo", [] {
        Two t(640, 360);
        bool v = true;
        for (int i = 0; i < 20; i++) v = v && t.step() && !t.last;
        ok("who does not answer gets VP9", v && t.looks() > 28, num(t.looks()) + " dB");
    });
    for (bool quick : {false, true}) apart("codecs", [quick] {
        for (int codec : {CARD_AV1, CARD_HEVC, CARD_H264}) {
            Two t(1280, 720, quick, 1080, codec == CARD_H264 ? 500 : 30); // H.264 only when the processor cannot keep up
            t.hello(), t.step(), t.enc.opens(codec);
            bool in = t.until(codec);
            for (int i = 0; i < 15 && in; i++) in = t.step();
            ok((std::string(codec_name(codec)) + (quick ? ", opened by the processor" : ", opened by the card")).c_str(), in && t.last == codec && t.dec.on_card() == !quick && t.looks() > 28, num(t.looks()) + " dB");
            if (codec != CARD_AV1) continue;
            t.enc.opens(0), t.step();
            ok("somebody with an Elo came: VP9 from the next picture on, and it is a full one", !t.last && t.full && !t.dec.codec() && t.looks() > 25, num(t.looks()) + " dB");
            t.enc.opens(CARD_CODECS), in = t.until(CARD_AV1);
            ok("and left: the card again", in && t.looks() > 25);
        }
    });
    apart("shades", [] { // what is almost gray, as most of a desktop is, must not come back green
        for (int codec : {0, int(CARD_AV1)}) for (bool rgb : {false, true}) {
            Two t(640, 360, true);
            for (int i = 0; i < 640 * 360; i++) {
                const int c = i / 640 / 30 * 12 + i % 640 / 80 % 4 * 28, of[3] = {c + i % 640 / 40 % 2, c, c + i % 640 / 160 % 2}; // squares of 40 x 30
                for (int k = 0; k < 3; k++) t.scene.px[size_t(i) * 4 + size_t(k)] = uint8_t(std::min(255, of[k]));
            }
            Picture p{t.scene.px.data(), 640, 360, 640 * 4, rgb};
            if (codec) t.enc.opens(codec);
            t.enc.goal(1080, 30, 30000);
            for (int i = 0; i < 200 && (i < 20 || t.enc.codec() != codec || i % 20); i++) if (t.enc.encode(p, i * 33, t.bytes, t.full) && !t.bytes.empty()) t.dec.decode(t.bytes.data(), t.bytes.size()), std::this_thread::sleep_for(std::chrono::milliseconds(codec ? 5 : 0));
            t.seen.assign(640 * 360 * 4, 0), t.dec.draw(t.seen.data(), 640 * 4, 640, 360);
            double off[3] = {};
            for (size_t i = 0; i < t.seen.size(); i++) if (i % 4 < 3) off[i % 4] += double(t.seen[i]) - t.scene.px[rgb ? i / 4 * 4 + 2 - i % 4 : i];
            std::string how;
            double most = 0;
            for (double &x : off) x /= 640 * 360, most = std::max(most, std::abs(x)), how += num(x * 10) + " ";
            ok((std::string("grays stay gray, ") + codec_name(codec) + (rgb ? ", red first" : "")).c_str(), t.dec.codec() == codec && most < .4, how + "tenths of a step (blue green red)");
        }
    });
    apart("sizes", [] {
        Two t(1080, 1922); // on its side, and not a size that a codec likes
        t.hello(), t.until(CARD_AV1);
        for (int i = 0; i < 5; i++) t.step();
        ok("a screen on its side, as it is", t.dec.width() == 1080 && t.dec.height() == 1922 && t.looks() > 28, std::to_string(t.dec.width()) + " x " + std::to_string(t.dec.height()));
        t.enc.goal(720, 30, 4000), t.step();
        ok("a smaller goal in the middle", t.last == CARD_AV1 && t.full && t.dec.width() == 720 && t.dec.height() == 1280, std::to_string(t.dec.width()) + " x " + std::to_string(t.dec.height()));
        t.scene = Scene(1367, 901), t.step(), t.step();
        ok("another window, of an odd size", t.last == CARD_AV1 && t.dec.width() > 700 && t.dec.height() == 720, std::to_string(t.dec.width()) + " x " + std::to_string(t.dec.height()));
        std::vector<uint8_t> b(333 * 251 * 4 + 64);
        ok("drawn in any size", t.dec.draw(b.data(), 333 * 4, 333, 251) && b[100]);
        bool full;
        ok("the same picture again", t.enc.again(9999, t.bytes, full) && !full && t.dec.decode(t.bytes.data(), t.bytes.size()));
        ScreenEncoder::use(0), t.step();
        ok("turned off in the middle", !t.last && t.full && !ScreenEncoder::possible());
    });
    apart("rate", [] {
        Two t(640, 360, true, 1080, 240);
        t.scene.noise = true, t.hello(), t.step(), t.enc.opens(CARD_H264);
        bool in = t.until(CARD_H264);
        for (int i = 0; i < 60; i++) t.step();
        t.all = 0;
        for (int i = 0; i < 120; i++) t.step();
        size_t before = t.all;
        t.enc.rate(1500);
        for (int i = 0; i < 120; i++) t.step();
        t.all = 0;
        for (int i = 0; i < 120; i++) t.step();
        ok("less connection, without a full picture", in && t.last == CARD_H264 && t.all < before * 2 / 3, std::to_string(before / 1024) + " kB, then " + std::to_string(t.all / 1024) + ", " + codec_name(t.last));
    });
    apart("there", [] {
        for (int codec : {0, int(CARD_AV1), int(CARD_HEVC)}) {
            Two t(1278, 718);
            t.there = true, t.hello(), t.step(), t.enc.opens(codec);
            bool in = t.until(codec);
            for (int i = 0; i < 15 && in; i++) in = t.step();
            ok((std::string("a picture that is on the card, ") + codec_name(codec)).c_str(), in && t.last == codec && t.looks() > 28, num(t.looks()) + " dB");
            t.enc.goal(360, 30, 4000);
            for (int i = 0; i < 4; i++) t.step(); // see looks()
            ok("and smaller", t.last == codec && t.dec.height() == 360 && t.dec.width() == 640, std::to_string(t.dec.width()) + " x " + std::to_string(t.dec.height()));
            Picture p = t.scene.at(t.n);
            const std::vector<uint8_t> was = t.scene.px;
            t.card = on_card(p, true);
            const bool got = t.enc.bring(p, 1278, 718);
            size_t wrong = 0;
            if (got) for (int y = 0; y < 718; y++) for (int x = 0; x < 1278 * 4; x++) wrong += x % 4 < 3 && p.data[y * p.stride + x] != was[size_t(y) * 1278 * 4 + size_t(x)];
            ok("and read back, point by point", got && !wrong && !p.rgb && !p.card, std::to_string(wrong) + " wrong");
            t.card = nullptr;
            ok("the desktop got every buffer back", !out && !refused);
        }
        Two t(640, 360);
        t.there = true, t.hello(), t.until(CARD_AV1), t.enc.opens(0), t.step();
        ok("somebody with an Elo came: VP9 with what the card reads", !t.last && t.full && t.looks() > 25, num(t.looks()) + " dB");
        t.enc.opens(CARD_CODECS);
        ok("and left", t.until(CARD_AV1) && t.looks() > 25);
        Picture p = t.scene.at(1);
        auto c = on_card(p);
        c->row = 640;
        ok("one that is not as it says is refused, and nothing stops", t.enc.encode(p, 5000, t.bytes, t.full) && t.bytes.empty() && refused == 1 && t.step() && t.last == CARD_AV1 && ScreenEncoder::possible());
        t.there = false, refused = 0, t.enc.opens(0), t.step(), t.step(), t.there = true;
        ScreenEncoder::use(0), t.step();
        ok("turned off in the middle: refused, and the next one is VP9", refused == 1 && t.bytes.empty() && t.step() && !t.last && t.looks() > 25);
    });
    setenv("CARD_REFUSE", "1", 1);
    apart("refuse", [] {
        for (int codec : {0, int(CARD_AV1)}) {
            Two t(640, 360);
            refused = 0, t.there = true, t.hello(), t.step(), t.enc.opens(codec);
            bool in = t.until(codec);
            for (int i = 0; i < 5 && in; i++) in = t.step();
            ok((std::string("a card that cannot take it from there: in memory, ") + codec_name(codec)).c_str(), in && refused == 1 && !out && t.last == codec && t.looks() > 25 && ScreenEncoder::possible(), num(t.looks()) + " dB");
        }
    });
    unsetenv("CARD_REFUSE");
    setenv("CARD_CRASH", "10", 1);
    for (bool there : {false, true}) apart("crash", [there] {
        Two t(1280, 720);
        t.there = there, t.hello();
        bool in = t.until(CARD_AV1), v = in;
        int left = 0;
        for (int i = 0; i < 120 && v; i++) { int was = t.last; v = t.step() && (t.bytes.empty() || t.looks() > 22); if (was && !t.last) left++; std::this_thread::sleep_for(std::chrono::milliseconds(3)); }
        ok("the driver crashes: VP9 from the same picture on, and after the second time for good", v && left == 2 && !t.last && !ScreenEncoder::possible() && refused == there, std::to_string(left) + (there ? " times, with pictures on the card" : " times"));
    });
    unsetenv("CARD_CRASH"), setenv("CARD_HANG", "10", 1);
    apart("hang", [] {
        Two t(1280, 720);
        t.hello();
        bool v = t.until(CARD_AV1);
        double worst = 0;
        for (int i = 0; i < 40 && v; i++) { auto a = std::chrono::steady_clock::now(); v = t.step(); worst = std::max(worst, std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count()); }
        ok("the driver hangs: a second, only once, and VP9 goes on", v && !t.last && worst < 2 && !ScreenEncoder::possible(), num(worst) + " s");
    });
    unsetenv("CARD_HANG");
    apart("harm", [] {
        for (int codec : {CARD_AV1, CARD_HEVC, CARD_H264}) for (bool quick : {false, true}) {
            Two t(640, 360, quick, 1080, codec == CARD_H264 ? 500 : 30);
            t.hello(), t.step(), t.enc.opens(codec);
            bool in = t.until(codec), v = true;
            uint32_t s = 7;
            std::string told;
            t.answers = false;
            for (int i = 0; i < 60; i++) {
                Picture p = t.scene.at(i);
                t.enc.restart(), t.enc.encode(p, 100000 + i * 33, t.bytes, t.full);
                if (t.bytes.size() < 6 || t.bytes[0] & 0x80) { v = false; break; }
                for (int k = 0; k < 1 + i / 4; k++) s = s * 1664525 + 1013904223, t.bytes[5 + (s >> 8) % (t.bytes.size() - 5)] = uint8_t(s >> 20);
                if (i % 9 == 8) t.bytes.resize(6 + (s >> 4) % (t.bytes.size() - 6));
                v = v && t.dec.decode(t.bytes.data(), t.bytes.size());
                if (char c = t.dec.says()) told += c;
                t.seen.assign(640 * 360 * 4, 0), t.dec.draw(t.seen.data(), 640 * 4, 640, 360);
            }
            ok((std::string(codec_name(codec)) + " with mistakes" + (quick ? " in the processor" : " in the card") + ": nothing stops, and it says what it still opens").c_str(), in && v && told.size() < 5, told.empty() ? "nothing to say" : told);
        }
        ScreenDecoder d;
        std::vector<uint8_t> odd{0x47, 0, 64, 0, 64, 1, 2, 3}, zero{0x41, 0, 0, 0, 0, 1, 2, 3}, tiny{0x41}, other{0x10, 0, 64, 0, 64, 1};
        ok("a head that no Enlace writes ends it", !d.decode(odd.data(), odd.size()) && !d.decode(zero.data(), zero.size()) && !d.decode(tiny.data(), 1) && !d.decode(other.data(), other.size()) && !d.decode(nullptr, 0));
    });
    return printf("%s\n", bad ? "FAIL card" : "PASS card"), bad ? 1 : 0;
}
