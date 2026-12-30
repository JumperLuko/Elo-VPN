// Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The controllers on Windows, from the one in the hand to the one that a game
// sees: t_pads_win. The first are made with ViGEmBus too, so it has to be there:
// one of an Xbox 360, which comes in through XInput, and one of a PlayStation 4,
// which comes in through its HID device. What no such driver makes, the ones of
// a PlayStation 5 and Bluetooth, is checked with the bytes that they send.
#include "../src/hands_win.cpp"
#include <chrono>
#include <cstdio>
#include <cmath>
static int bad = 0;
static void ok(const char *what, bool y, const std::string &more = "") { printf("%s pads: %s  %s\n", y ? "PASS" : "FAIL", what, more.c_str()), fflush(stdout), bad += !y; }
static bool until(const std::function<bool()> &f, int ms = 4000) { for (ULONGLONG e = GetTickCount64() + ULONGLONG(ms); GetTickCount64() < e; Sleep(1)) if (f()) return true; return f(); }

// one in the hand of the person
struct Fake {
    HANDLE bus = vigem::open();
    ULONG serial = 0;
    bool four;
    std::thread ear;
    std::atomic<int> strong{-1}, weak{-1};
    std::atomic<bool> stop{false};
    explicit Fake(bool ds4) : four(ds4)
    {
        for (ULONG s = 40; bus && s < 60 && !serial; s++) {
            vigem::New n{{sizeof n, s}, ds4 ? 2ul : 0ul, USHORT(ds4 ? 0x054c : 0x045e), USHORT(ds4 ? 0x05c4 : 0x028e)};
            if (vigem::ask(bus, vigem::Plug, &n, sizeof n)) serial = s;
        }
        vigem::Head h{sizeof h, serial};
        if (serial) vigem::ask(bus, vigem::Ready, &h, sizeof h, 5000);
        ear = std::thread([this] {
            while (!stop && serial) {
                struct { vigem::Head h; UCHAR b[8]; } s{{ULONG(four ? 16 : 12), serial}, {}};
                Event e;
                OVERLAPPED o{};
                DWORD got;
                o.hEvent = e.h;
                if (!DeviceIoControl(bus, four ? vigem::code(0x203, FILE_WRITE_DATA) : DWORD(vigem::Shakes), &s, s.h.size, &s, s.h.size, nullptr, &o) && GetLastError() != ERROR_IO_PENDING) { Sleep(100); continue; }
                while (WaitForSingleObject(e.h, 100) != WAIT_OBJECT_0) if (stop) CancelIoEx(bus, &o);
                if (!GetOverlappedResult(bus, &o, &got, TRUE)) continue;
                strong = four ? s.b[1] : s.b[0], weak = four ? s.b[0] : s.b[1];
            }
        });
    }
    ~Fake() { stop = true; vigem::Head h{sizeof h, serial}; if (serial) vigem::ask(bus, vigem::Unplug, &h, sizeof h); ear.join(); if (bus) CloseHandle(bus); }
    void put(const PadState &p)
    {
        if (!four) { vigem::State s{{sizeof s, serial}, {p.buttons, p.lt, p.rt, p.lx, p.ly, p.rx, p.ry}}; vigem::ask(bus, vigem::Report, &s, sizeof s); return; }
        #pragma pack(push, 1)
        struct { vigem::Head h; BYTE lx, ly, rx, ry; WORD keys; BYTE special, lt, rt; BYTE pad[3]; } s{{sizeof s, serial}, 0, 0, 0, 0, 0, 0, p.lt, p.rt, {}};
        #pragma pack(pop)
        auto to = [](int v, bool up) { int b = (v + 32768) >> 8; return BYTE(up ? 255 - b : b); };
        s.lx = to(p.lx, false), s.ly = to(p.ly, true), s.rx = to(p.rx, false), s.ry = to(p.ry, true);
        const int x = !!(p.buttons & PadState::Right) - !!(p.buttons & PadState::Left), y = !!(p.buttons & PadState::Down) - !!(p.buttons & PadState::Up);
        static const WORD cross[3][3] = {{7, 0, 1}, {6, 8, 2}, {5, 4, 3}};
        s.keys = cross[y + 1][x + 1];
        static const struct { uint16_t is; WORD bit; } k[] = {{PadState::X, 0x10}, {PadState::A, 0x20}, {PadState::B, 0x40}, {PadState::Y, 0x80}, {PadState::LB, 0x100}, {PadState::RB, 0x200}, {PadState::Back, 0x1000}, {PadState::Start, 0x2000}, {PadState::LS, 0x4000}, {PadState::RS, 0x8000}};
        for (auto &a : k) if (p.buttons & a.is) s.keys |= a.bit;
        s.special = p.buttons & PadState::Guide ? 1 : 0;
        vigem::ask(bus, vigem::code(0x202, FILE_WRITE_DATA), &s, sizeof s);
    }
};
static void sony()
{
    // USB of a DualSense: sticks, triggers, a counter, the buttons
    PadState p;
    uint8_t five[64] = {1, 0, 255, 255, 0, 200, 10, 77, 0x20 | 1, 1 | 0x20, 1};
    ok("DualSense, cable", of_sony(p, five, 64, true, false) && p.lx == -32767 && p.ly == -32767 && p.rx == 32767 && p.ry == 32767 && p.lt == 200 && p.rt == 10 && p.buttons == (PadState::A | PadState::Up | PadState::Right | PadState::LB | PadState::Start | PadState::Guide));
    uint8_t air[78] = {0x31, 0x10, 127, 128, 127, 128, 1, 2, 9, 0x80 | 8, 0x40, 0};
    ok("DualSense, Bluetooth, all of it", of_sony(p = {}, air, 78, true, true) && !p.lx && !p.ly && !p.rx && !p.ry && p.lt == 1 && p.rt == 2 && p.buttons == (PadState::Y | PadState::LS));
    uint8_t less[78] = {1, 0, 127, 128, 255, 0x40 | 4, 2, 0, 5, 6};
    ok("DualSense, Bluetooth, the short one", of_sony(p = {}, less, 78, true, true) && p.lx == -32767 && !p.ly && p.ry == -32767 && p.lt == 5 && p.rt == 6 && p.buttons == (PadState::B | PadState::Down | PadState::RB));
    uint8_t four[547] = {0x11, 0xc0, 0, 255, 0, 127, 127, 0x10 | 6, 0x10, 0, 255, 0};
    ok("DualShock 4, Bluetooth, all of it", of_sony(p = {}, four, 547, false, true) && p.lx == 32767 && p.ly == 32767 && p.lt == 255 && !p.rt && p.buttons == (PadState::X | PadState::Left | PadState::Back));
    ok("anything else is not one", !of_sony(p, five, 5, true, false) && !of_sony(p, less + 1, 70, false, true) && !of_sony(p, four, 11, false, true));
    uint8_t b[78];
    // the sum at the end as Linux makes it: over the 0xa2 that Bluetooth puts before
    ok("the rumble: DualSense and DualShock 4, cable", to_sony(b, true, false, 200, 100) == 48 && b[0] == 2 && b[1] == 3 && b[3] == 100 && b[4] == 200 && to_sony(b, false, false, 200, 100) == 32 && b[0] == 5 && b[1] == 1 && b[4] == 100 && b[5] == 200);
    ok("the rumble, Bluetooth", to_sony(b, true, true, 200, 100) == 78 && b[0] == 0x31 && b[2] == 0x10 && b[3] == 3 && b[5] == 100 && b[6] == 200 && to_sony(b, false, true, 200, 100) == 78 && b[0] == 0x11 && b[1] == 0xc0 && b[3] == 1 && b[6] == 100 && b[7] == 200);
    printf("INFO sum %02x%02x%02x%02x\n", b[74], b[75], b[76], b[77]);
}
int main()
{
    sony();
    ok("this PC can have the controllers of a friend", PadsOut::possible());
    if (!PadsOut::possible()) return bad;
    using Get = DWORD(WINAPI *)(DWORD, XINPUT_STATE *);
    auto get = look_up<Get>(L"xinput1_4.dll", "XInputGetState");
    auto shake = look_up<DWORD(WINAPI *)(DWORD, XINPUT_VIBRATION *)>(L"xinput1_4.dll", "XInputSetState");
    std::mutex m;
    std::unique_ptr<PadsIn> in;
    std::atomic<int> places{0};
    std::unique_ptr<PadsOut> out(PadsOut::make([&](int n, uint8_t s, uint8_t w) { std::lock_guard<std::mutex> g(m); if (in) in->shake(n, s, w); }));
    std::unique_ptr<PadsIn> made(PadsIn::make([&](int n, const PadState &p) {
        uint8_t b[13] = {};
        p.write(b), places |= 1 << n, out->set(n, PadState::read(b));
    }));
    { std::lock_guard<std::mutex> g(m); in = std::move(made); }
    for (bool four : {false, true}) {
        printf("--- %s\n", four ? "DualShock 4, cable" : "Xbox 360, cable");
        auto hand = std::make_unique<Fake>(four);
        ok("one in the hand", hand->serial);
        PadState rest;
        rest.on = true, hand->put(rest);
        int at = -1;
        XINPUT_STATE s{};
        // the friend's is the one that Elo knows as such
        const ULONGLONG t0 = GetTickCount64();
        if (getenv("LOOK")) for (int k = 0; k < 40; k++) {
            printf("INFO %5d ms: theirs %x, news from %x;", int(GetTickCount64() - t0), theirs.load(), places.load());
            for (int i = 0; i < 4; i++) if (DWORD e = get(DWORD(i), &s)) printf(" %d:%lu", i, e); else printf(" %d:on %lu", i, s.dwPacketNumber);
            printf("\n"), Sleep(150);
        }
        const bool there = until([&] { for (int i = 0; i < 4; i++) if (theirs >> i & 1 && !get(DWORD(i), &s)) at = i; return at >= 0; }, 20000); // the first one ever takes Windows a while
        ok("a game finds the one of the friend", there, "place " + std::to_string(at) + " after " + std::to_string(GetTickCount64() - t0) + " ms");
        if (at < 0) continue;
        Sleep(300);
        std::string wrong;
        std::vector<double> took;
        for (uint16_t bit = 1; bit; bit = uint16_t(bit << 1)) {
            if (bit == 0x800 || bit == PadState::Guide) continue; // not one, and not for games
            PadState p = rest;
            p.buttons = bit;
            LARGE_INTEGER f, a, b;
            QueryPerformanceFrequency(&f), QueryPerformanceCounter(&a), hand->put(p);
            for (ULONGLONG e = GetTickCount64() + 1000; GetTickCount64() < e && (get(DWORD(at), &s) || s.Gamepad.wButtons != bit);) YieldProcessor();
            QueryPerformanceCounter(&b);
            if (s.Gamepad.wButtons == bit) took.push_back(double(b.QuadPart - a.QuadPart) * 1000 / double(f.QuadPart));
            else wrong += " " + std::to_string(bit) + "=" + std::to_string(s.Gamepad.wButtons);
        }
        std::sort(took.begin(), took.end());
        ok("every button in its place", wrong.empty(), wrong + (took.empty() ? "" : "half under " + std::to_string(took[took.size() / 2]).substr(0, 4) + " ms"));
        wrong.clear();
        for (int k = 0; k < 10; k++) {
            PadState p = rest;
            const int v = k % 2 ? -32768 : 32767;
            if (k < 2) p.lx = int16_t(v); else if (k < 4) p.ly = int16_t(v); else if (k < 6) p.rx = int16_t(v); else if (k < 8) p.ry = int16_t(v); else if (k == 8) p.lt = 255; else p.rt = 255;
            hand->put(p);
            auto near_ = [](int a, int b) { return std::abs(a - b) < 400; };
            if (!until([&] { return !get(DWORD(at), &s) && near_(s.Gamepad.sThumbLX, p.lx) && near_(s.Gamepad.sThumbLY, p.ly) && near_(s.Gamepad.sThumbRX, p.rx) && near_(s.Gamepad.sThumbRY, p.ry) && s.Gamepad.bLeftTrigger == p.lt && s.Gamepad.bRightTrigger == p.rt; }, 1000)) wrong += " " + std::to_string(k) + ":" + std::to_string(s.Gamepad.sThumbLX) + "," + std::to_string(s.Gamepad.sThumbLY) + "," + std::to_string(s.Gamepad.sThumbRX) + "," + std::to_string(s.Gamepad.sThumbRY);
        }
        hand->put(rest), ok("the sticks and the triggers", wrong.empty(), wrong);
        XINPUT_VIBRATION v{0xffff, 0x8000};
        shake(DWORD(at), &v);
        bool up = until([&] { return hand->strong > 240 && hand->weak > 112 && hand->weak < 144; }, 1500);
        ok("the rumble of the game comes to the hand", up, std::to_string(hand->strong) + " " + std::to_string(hand->weak));
        v = {0, 0}, shake(DWORD(at), &v), up = until([&] { return !hand->strong && !hand->weak; }, 1500);
        ok("and ends", up, std::to_string(hand->strong) + " " + std::to_string(hand->weak));
        hand.reset(), ok("unplugged: the game loses it too", until([&] { return get(DWORD(at), &s) != 0; }, 6000));
        Sleep(500);
    }
    ok("the ones of a friend never go back to the friend", places == 1, std::to_string(places));
    { std::lock_guard<std::mutex> g(m); made = std::move(in); }
    made.reset(), out.reset();
    ok("nothing stays plugged in afterwards", until([&] { XINPUT_STATE s; for (int i = 0; i < 4; i++) if (!get(DWORD(i), &s)) return false; return !theirs; }, 3000));
    return bad;
}
