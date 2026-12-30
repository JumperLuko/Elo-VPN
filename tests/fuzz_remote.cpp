// Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A PC that is used from far away, against a friend with a hostile program:
// whatever the bytes say, only what is allowed now happens, and nothing stays
// pressed. Built with the sanitizers:
// c++ -std=c++17 -g -fsanitize=address,undefined -o build/fuzz_remote tests/fuzz_remote.cpp
#include "../src/control.h"
#include <cstdio>
#include <cstdlib>
#include <random>
using namespace control;
static std::mt19937 dice(20261230);
static int roll(int n) { return int(dice() % unsigned(n)); }
static int bad, may, keys, moves, pads;
static void wrong(const char *what, int a = 0, int b = 0) { if (bad++ < 10) printf("FAIL %s  %d %d\n", what, a, b); }
struct Strict : Hands {
    bool held[KeysMost] = {}, down[5] = {};
    void need(int what) { if (!(may & what)) wrong("not allowed", what, may); }
    void at(double x, double y) override { need(Mouse), moves++; if (!(x >= 0 && x <= 1 && y >= 0 && y <= 1)) wrong("outside the screen"); }
    void by(int dx, int dy) override { need(Mouse), moves++; if (abs(dx) > 32768 || abs(dy) > 32768) wrong("a leap", dx, dy); }
    void wheel(int dx, int dy) override { need(Mouse), moves++; if (abs(dx) > 1200 || abs(dy) > 1200) wrong("the wheel", dx, dy); }
    void button(int n, bool on) override
    {
        if (n < 0 || n > 4) return wrong("no such button", n);
        if (on) need(Mouse), moves++;
        if (down[n] == on) wrong("a button twice", n, on);
        down[n] = on;
    }
    void key(int code, bool on, bool again) override
    {
        if (code < 1 || code >= KeysMost || !scan_of(code)) return wrong("no such key", code);
        if (code == 116 || code == 142 || code == 143 || code == 152 || code == 205) wrong("a key that turns the PC off", code);
        if (on) need(Keys), keys++;
        if (on ? again != held[code] : !held[code]) wrong("a key twice", code, on);
        held[code] = on;
    }
    bool free(int what) const
    {
        if (what & Keys) for (bool h : held) if (h) return false;
        if (what & Mouse) for (bool d : down) if (d) return false;
        return true;
    }
    ~Strict() override { if (!free(All)) wrong("something stays pressed"); }
};
struct Plugs : PadsOut {
    bool in[PadsMost] = {};
    bool set(int n, const PadState &p) override
    {
        if (n < 0 || n >= PadsMost) return wrong("no such controller", n), false;
        if (p.on) { if (!(may & Pad)) wrong("a controller that is not allowed", n); pads++; }
        else if (!in[n]) wrong("not plugged in", n);
        if (p.on && !roll(400)) return in[n] = false; // this PC cannot any more
        return in[n] = p.on, true;
    }
    bool free() const { for (bool i : in) if (i) return false; return true; }
    ~Plugs() override { if (!free()) wrong("a controller stays plugged in"); }
};
static Plugs *plugs;
PadsOut *PadsOut::make(Shake) { return roll(50) ? plugs = new Plugs : nullptr; }
bool PadsOut::possible() { return true; }

static std::vector<uint8_t> message() // most of them right, or nothing would get far
{
    static const char kinds[] = "mdbwkkkkbggzsqapr";
    std::vector<uint8_t> b;
    const int k = roll(300) ? kinds[roll(int(sizeof kinds) - 1)] : roll(256);
    b.push_back(uint8_t(k));
    for (int i = size_of(uint8_t(k)); i-- > 0;) b.push_back(uint8_t(dice()));
    if (k == 'k' && roll(8)) b[1] = 0, b[3] = uint8_t(roll(3)), b[2] = uint8_t(roll(4) ? roll(20) + 28 : roll(256));
    if ((k == 'b' || k == 'g') && roll(8)) b[1] = uint8_t(roll(6)), b[2] = uint8_t(roll(2));
    return b;
}
int main()
{
    int gone = 0, sent = 0;
    for (int round = 0; round < 5000 && !bad; round++) {
        auto s = std::make_shared<Strict>();
        may = 0, plugs = nullptr;
        Puppet p;
        p.screen = [](int n) { if (n < 0 || n > 255) wrong("screen", n); };
        p.quality = [](int h, int f, int q) { if (h < 0 || h > 65535 || f < 0 || f > 255 || q < 0 || q > 255) wrong("quality"); };
        p.use(s);
        std::vector<uint8_t> all;
        for (int i = 0; i < 300; i++) { auto m = message(); all.insert(all.end(), m.begin(), m.end()), sent++; }
        for (size_t at = 0; at < all.size();) {
            const size_t n = std::min(all.size() - at, size_t(1 + roll(roll(4) ? 40 : 900)));
            const std::vector<uint8_t> piece(all.begin() + long(at), all.begin() + long(at + n)); // of exactly that size, for the sanitizer
            if (!p.feed(piece.data(), n, [](char) {})) { gone++; break; }
            at += n;
            if (!roll(6)) {
                const int now = roll(8);
                may |= now, p.allow(now), may = now;
                if (!s->free(All & ~may) || (!(may & Pad) && plugs && !plugs->free())) wrong("held after it was taken back", may);
            }
            if (!roll(60)) p.release(), s->free(All) ? void() : wrong("held after letting go");
            if (!roll(80)) { p.use(nullptr); if (!s->free(All)) wrong("held in a screen that is gone"); s = std::make_shared<Strict>(), p.use(s); }
        }
    }
    printf("%s %d messages: %d keys, %d of the mouse, %d of the controllers, %d connections ended\n", bad || !keys || !moves || !pads || !gone ? "FAIL" : "PASS", sent, keys, moves, pads, gone);
    // the image of the pointer: what goes in comes out, and nonsense stays inside its size
    int right = 0, refused = 0;
    for (int round = 0; round < 20000; round++) {
        const int points = 1 + roll(roll(9) ? 1024 : 128 * 128), colors = 1 + roll(5);
        std::vector<uint8_t> in(size_t(points) * 4), out(size_t(points) * 4);
        for (int i = 0; i < points; i++) if (!i || !roll(1 << roll(9))) for (int c = 0; c < 4; c++) in[size_t(i) * 4 + size_t(c)] = uint8_t(roll(colors) * 60);
            else memcpy(&in[size_t(i) * 4], &in[size_t(i) * 4 - 4], 4);
        std::vector<uint8_t> z = pack_points(in.data(), points);
        if (!unpack_points(z.data(), z.size(), out.data(), points) || in != out || z.size() > size_t(points) * 5) wrong("another image", points);
        else right++;
        for (int i = 1 + roll(4); i--;) z[size_t(roll(int(z.size())))] = uint8_t(dice());
        if (!roll(3)) z.resize(size_t(roll(int(z.size()) + 1)));
        if (!roll(5)) z.insert(z.end(), size_t(roll(4000)), uint8_t(255));
        z.shrink_to_fit(), refused += !unpack_points(z.data(), z.size(), out.data(), points);
    }
    printf("%s images of a pointer: %d right, %d damaged ones refused\n", bad || !refused ? "FAIL" : "PASS", right, refused);
    return bad != 0;
}
