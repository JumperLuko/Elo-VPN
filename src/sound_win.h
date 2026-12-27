/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */

// What the programs of Windows play, for a shared screen. Each program is heard
// by itself, with the process loopback of WASAPI (Windows 10 since version
// 2004), so that Elo and the talk apps stay out, or only one program comes in.
// Windows does two things to that sound, and both are undone here:
//   - asked for two channels, it gives what an output of 5.1 or 7.1 plays (many
//     headsets are one for Windows) at a fifth of the volume. So all eight are
//     asked for, and joined here;
//   - while a call goes on in Discord or another, it lowers everything else to
//     an eighth, also in what is heard here. The meter of each program still
//     tells how loud it was before that.
// Included by audio.cpp.
#pragma once
#include "talk_apps.h"
#include <atomic>
#include <audioclient.h>
#include <audiopolicy.h>
#include <chrono>
#include <cmath>
#include <deque>
#include <functional>
#include <future>
#include <map>
#include <mmdeviceapi.h>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <tlhelp32.h>
#include <utility>
#include <vector>
#include <wrl/client.h>

namespace programs {
using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;
using Time = Clock::time_point;
using namespace std::chrono_literals;

struct Com { // every thread here is of the free kind
    HRESULT r = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~Com() { if (SUCCEEDED(r)) CoUninitialize(); }
};
// IAudioMeterInformation, which the headers of this compiler only name
struct Meter : public IUnknown { virtual HRESULT STDMETHODCALLTYPE GetPeakValue(float *peak) = 0; };
static const IID MeterId = {0xC02216F6, 0x8C67, 0x4B5B, {0x9D, 0x00, 0xD0, 0x08, 0xE7, 0x3E, 0x00, 0x64}};

// What is heard here has a place of its own in the mixer of Windows, always at
// 100%: who turns Elo down there wants the voices lower, not what goes out.
static const GUID Own = {0x6a1d6f3e, 0x2b0c, 0x4e57, {0x9c, 0x41, 0x5e, 0x10, 0x73, 0xd2, 0xb8, 0x0f}};
static constexpr const wchar_t *OwnName = L"6a1d6f3e-2b0c-4e57-9c41-5e1073d2b80f";

inline std::string utf8(const std::wstring &w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(std::max(0, n)), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
inline std::string low(std::string s) { for (char &c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }

// Sound cannot wait for its turn, and a heavy game takes the whole processor.
// These threads do little, every 10 ms, and that comes first.
inline void soon() { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); }

// ------------------------------------------------------------- one program
// What it plays, with all that it started: 48 kHz, two channels.
class Tap {
    struct Ready : public IActivateAudioInterfaceCompletionHandler, public IAgileObject {
        std::atomic<ULONG> n{1};
        HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        virtual ~Ready() { CloseHandle(event); }
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID i, void **p) override
        {
            if (i == __uuidof(IAgileObject)) *p = static_cast<IAgileObject *>(this);
            else if (i == __uuidof(IUnknown) || i == __uuidof(IActivateAudioInterfaceCompletionHandler)) *p = static_cast<IActivateAudioInterfaceCompletionHandler *>(this);
            else return *p = nullptr, E_NOINTERFACE;
            return AddRef(), S_OK;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++n; }
        ULONG STDMETHODCALLTYPE Release() override { ULONG left = --n; if (!left) delete this; return left; }
        HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation *) override { SetEvent(event); return S_OK; }
    };
    struct Ask { int kind; DWORD program; int all_but; }; // AUDIOCLIENT_ACTIVATION_PARAMS
    HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr); // something came, or it is time to stop
    std::thread work;
    std::atomic<bool> stop{false}, over{false};
    static HRESULT open(DWORD program, bool wide, HANDLE event, ComPtr<IAudioClient> &client, ComPtr<IAudioCaptureClient> &capture)
    {
        using Activate = HRESULT(WINAPI *)(LPCWSTR, REFIID, PROPVARIANT *, IActivateAudioInterfaceCompletionHandler *, IActivateAudioInterfaceAsyncOperation **);
        HMODULE m = LoadLibraryExW(L"mmdevapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        FARPROC p = m ? GetProcAddress(m, "ActivateAudioInterfaceAsync") : nullptr;
        Activate activate = nullptr;
        memcpy(&activate, &p, sizeof p);
        if (!activate) return E_NOTIMPL;
        Ask ask{1, program, 0};
        PROPVARIANT v{};
        v.vt = VT_BLOB, v.blob.cbSize = sizeof ask, v.blob.pBlobData = reinterpret_cast<BYTE *>(&ask);
        ComPtr<IActivateAudioInterfaceAsyncOperation> op;
        ComPtr<IUnknown> u;
        auto *ready = new Ready;
        HRESULT r = activate(L"VAD\\Process_Loopback", __uuidof(IAudioClient), &v, ready, &op), inner = E_FAIL;
        if (SUCCEEDED(r)) r = WaitForSingleObject(ready->event, 3000) ? E_FAIL : op->GetActivateResult(&inner, &u);
        if (SUCCEEDED(r)) r = inner;
        ready->Release();
        if (SUCCEEDED(r)) r = u.As(&client);
        // FL FR C LFE BL BR SL SR, as floats; or the two that every Windows can give
        WAVEFORMATEXTENSIBLE f{};
        f.Format = {WAVE_FORMAT_EXTENSIBLE, 8, 48000, 48000 * 32, 32, 32, 22}, f.Samples.wValidBitsPerSample = 32, f.dwChannelMask = 0x63f;
        f.SubFormat = {3 /* IEEE float */, 0, 0x10, {0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71}};
        if (!wide) f.Format = {WAVE_FORMAT_PCM, 2, 48000, 192000, 4, 16, 0};
        if (SUCCEEDED(r)) r = client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK, 200000, 0, &f.Format, &Own);
        if (SUCCEEDED(r)) r = client->SetEventHandle(event);
        if (SUCCEEDED(r)) r = client->GetService(__uuidof(IAudioCaptureClient), reinterpret_cast<void **>(capture.GetAddressOf()));
        return SUCCEEDED(r) ? client->Start() : r;
    }
public:
    using Heard = std::function<void(const float *pcm, unsigned frames, float peak)>;
    ~Tap() { close(), CloseHandle(event); }
    void close()
    {
        stop = true, SetEvent(event);
        if (work.joinable()) work.join();
        stop = over = false;
    }
    bool ended() const { return over; } // by itself, as when the sound of Windows starts again
    bool listen(DWORD program, Heard f)
    {
        close();
        auto good = std::make_shared<std::promise<bool>>();
        auto answer = good->get_future();
        work = std::thread([this, program, good, f = std::move(f)] {
            Com com;
            soon();
            {
                ComPtr<IAudioClient> client;
                ComPtr<IAudioCaptureClient> capture;
                bool wide = true, on = SUCCEEDED(open(program, true, event, client, capture));
                if (!on) capture.Reset(), client.Reset(), wide = false, on = SUCCEEDED(open(program, false, event, client, capture));
                good->set_value(on);
                std::vector<float> two;
                for (HRESULT r = S_OK; on && !stop && SUCCEEDED(r);) {
                    WaitForSingleObject(event, 50);
                    BYTE *b;
                    UINT32 n;
                    DWORD flags;
                    while (!stop && SUCCEEDED(r = capture->GetNextPacketSize(&n)) && n && SUCCEEDED(r = capture->GetBuffer(&b, &n, &flags, nullptr, nullptr))) {
                        two.assign(size_t(n) * 2, 0);
                        float peak = 0;
                        if (flags & AUDCLNT_BUFFERFLAGS_SILENT) {}
                        else if (wide) peak = join(reinterpret_cast<const float *>(b), n, two.data());
                        else for (size_t i = 0; i < two.size(); i++) two[i] = reinterpret_cast<const int16_t *>(b)[i] / 32768.f, peak = std::max(peak, std::fabs(two[i]));
                        capture->ReleaseBuffer(n);
                        f(two.data(), n, peak);
                    }
                }
                if (on) client->Stop();
                over = true;
            } // these go before the rest of COM does
        });
        return answer.get();
    }
    // Eight channels in two. What is in front stays as it is, the rest joins it
    // at the usual levels. Says how loud the loudest channel was.
    static float join(const float *in, unsigned n, float *out)
    {
        float peak = 0;
        for (; n--; in += 8, out += 2) {
            for (int i = 0; i < 8; i++) peak = std::max(peak, std::fabs(in[i]));
            float middle = in[2] * .7071f + in[3] * .3162f;
            out[0] = in[0] + middle + (in[4] + in[6]) * .7071f, out[1] = in[1] + middle + (in[5] + in[7]) * .7071f;
        }
        return peak;
    }
};

// -------------------------------------------------------------- who is there
struct Process { DWORD parent; std::wstring name; ULONGLONG born; };
using Processes = std::map<DWORD, Process>;
inline Processes processes()
{
    Processes all;
    HANDLE h = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W e{};
    e.dwSize = sizeof e;
    for (BOOL ok = h != INVALID_HANDLE_VALUE && Process32FirstW(h, &e); ok; ok = Process32NextW(h, &e)) {
        ULONGLONG born = 0;
        if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID)) {
            FILETIME c, x, k, u;
            if (GetProcessTimes(p, &c, &x, &k, &u)) born = ULONGLONG(c.dwHighDateTime) << 32 | c.dwLowDateTime;
            CloseHandle(p);
        }
        all[e.th32ProcessID] = {e.th32ParentProcessID, e.szExeFile, born};
    }
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    return all;
}
// who started it, who started that one... A number is used again after a
// program ends, so a "parent" that is younger is somebody else.
inline std::vector<DWORD> above(const Processes &all, DWORD id)
{
    std::vector<DWORD> up;
    for (auto p = all.find(id); p != all.end() && up.size() < 32;) {
        auto q = all.find(p->second.parent);
        if (q == all.end() || q->first == p->first || (p->second.born && q->second.born > p->second.born)) break;
        up.push_back(q->first), p = q;
    }
    return up;
}
inline bool talks(const Processes &all, DWORD id)
{
    auto p = all.find(id);
    if (p == all.end()) return true; // nobody is heard before it is known who it is
    if (talk_app(utf8(p->second.name))) return true;
    if (_wcsicmp(p->second.name.c_str(), L"msedgewebview2.exe")) return false; // the pages inside other programs
    for (DWORD a : above(all, id)) if (talk_app(utf8(all.at(a).name))) return true;
    return false;
}
// this window, its sounds and its tray icon
inline bool is_elo(const Processes &all, DWORD id)
{
    auto p = all.find(id);
    return id == GetCurrentProcessId() || (p != all.end() && (!_wcsicmp(p->second.name.c_str(), L"elo.exe") || !_wcsicmp(p->second.name.c_str(), L"elo-window.exe")));
}

// What a program plays in one output, as the mixer of Windows shows it.
struct Session { DWORD id; bool plays; float level; ComPtr<Meter> meter; };
class Outputs {
    struct News : public IAudioSessionNotification { // somebody new plays
        HANDLE event;
        std::atomic<ULONG> n{1};
        explicit News(HANDLE e) : event(e) {}
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID i, void **p) override
        {
            if (i != __uuidof(IUnknown) && i != __uuidof(IAudioSessionNotification)) return *p = nullptr, E_NOINTERFACE;
            return *p = static_cast<IAudioSessionNotification *>(this), AddRef(), S_OK;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++n; }
        ULONG STDMETHODCALLTYPE Release() override { return --n; } // lives as long as the Outputs
        HRESULT STDMETHODCALLTYPE OnSessionCreated(IAudioSessionControl *) override { return SetEvent(event), S_OK; }
    } news;
    std::map<std::wstring, ComPtr<IAudioSessionManager2>> known;
public:
    explicit Outputs(HANDLE event = nullptr) : news(event) {}
    ~Outputs() { for (auto &k : known) k.second->UnregisterSessionNotification(&news); }
    std::vector<Session> sessions()
    {
        std::vector<Session> who;
        std::set<std::wstring> now;
        ComPtr<IMMDeviceEnumerator> all;
        ComPtr<IMMDeviceCollection> some;
        UINT n = 0;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void **>(all.GetAddressOf())))) return who;
        if (SUCCEEDED(all->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &some))) some->GetCount(&n);
        for (UINT i = 0; i < n; i++) {
            ComPtr<IMMDevice> d;
            ComPtr<IAudioSessionEnumerator> l;
            LPWSTR name = nullptr;
            int k = 0;
            if (FAILED(some->Item(i, &d)) || FAILED(d->GetId(&name))) continue;
            std::wstring id = name;
            CoTaskMemFree(name), now.insert(id);
            auto &m = known[id];
            bool fresh = !m;
            if (fresh && FAILED(d->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(m.ReleaseAndGetAddressOf())))) { known.erase(id); continue; }
            if (FAILED(m->GetSessionEnumerator(&l))) { known.erase(id); continue; } // the sound of Windows started again: ask anew next time
            l->GetCount(&k);
            if (fresh && news.event) m->RegisterSessionNotification(&news); // it only tells after somebody asked for the list
            for (int j = 0; j < k; j++) {
                ComPtr<IAudioSessionControl> c;
                ComPtr<IAudioSessionControl2> c2;
                ComPtr<ISimpleAudioVolume> v;
                AudioSessionState state = AudioSessionStateExpired;
                Session s{0, false, 1, {}};
                BOOL mute = FALSE;
                if (FAILED(l->GetSession(j, &c)) || FAILED(c->GetState(&state)) || state == AudioSessionStateExpired || FAILED(c.As(&c2)) || FAILED(c2->GetProcessId(&s.id)) || !s.id) continue;
                if (SUCCEEDED(c.As(&v))) v->GetMasterVolume(&s.level), v->GetMute(&mute);
                if (LPWSTR full = nullptr; s.id == GetCurrentProcessId() && (mute || s.level < 1) && SUCCEEDED(c2->GetSessionIdentifier(&full))) {
                    if (std::wstring n = full; std::transform(n.begin(), n.end(), n.begin(), towlower), n.find(OwnName) != n.npos) v->SetMasterVolume(1, nullptr), v->SetMute(FALSE, nullptr);
                    CoTaskMemFree(full);
                }
                if (mute) s.level = 0;
                c->QueryInterface(MeterId, reinterpret_cast<void **>(s.meter.GetAddressOf()));
                s.plays = state == AudioSessionStateActive, who.push_back(std::move(s));
            }
        }
        for (auto k = known.begin(); k != known.end();) {
            if (now.count(k->first)) { ++k; continue; }
            k->second->UnregisterSessionNotification(&news), k = known.erase(k);
        }
        return who;
    }
};

// ---------------------------------------------------------- the names of them
struct Player { std::string key, name; bool plays; };
inline std::wstring file_of(DWORD id)
{
    wchar_t path[1024] = L"";
    DWORD n = 1024;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (p && !QueryFullProcessImageNameW(p, 0, path, &n)) *path = 0;
    if (p) CloseHandle(p);
    return path;
}
// what a program says about itself: "Google Chrome"
inline std::wstring described(const std::wstring &path)
{
    DWORD zero = 0, n = path.empty() ? 0 : GetFileVersionInfoSizeW(path.c_str(), &zero);
    std::vector<BYTE> b(n);
    if (!n || !GetFileVersionInfoW(path.c_str(), 0, n, b.data())) return {};
    struct { WORD language, page; } *t = nullptr;
    wchar_t *text = nullptr, where[80];
    UINT size = 0;
    if (!VerQueryValueW(b.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void **>(&t), &size) || size < sizeof *t) return {};
    swprintf(where, 80, L"\\StringFileInfo\\%04x%04x\\FileDescription", t->language, t->page);
    return VerQueryValueW(b.data(), where, reinterpret_cast<void **>(&text), &size) && size > 1 ? std::wstring(text, wcsnlen(text, size)) : std::wstring();
}
// Whose window it is. The frame around a program of the Store belongs to
// Windows, and the program is inside.
struct Owner { DWORD id, inside; };
inline BOOL CALLBACK inside(HWND c, LPARAM p)
{
    auto *l = reinterpret_cast<Owner *>(p);
    wchar_t kind[64] = L"";
    DWORD id = 0;
    GetWindowThreadProcessId(c, &id), GetClassNameW(c, kind, 64);
    if (id == l->id || wcscmp(kind, L"Windows.UI.Core.CoreWindow")) return TRUE;
    l->inside = id;
    return FALSE;
}
inline DWORD owner(HWND w)
{
    Owner l{0, 0};
    GetWindowThreadProcessId(w, &l.id), EnumChildWindows(w, inside, reinterpret_cast<LPARAM>(&l));
    return l.inside ? l.inside : l.id;
}
struct Titled { DWORD id; std::wstring title; };
inline BOOL CALLBACK titled(HWND w, LPARAM p)
{
    auto *l = reinterpret_cast<Titled *>(p);
    wchar_t name[200];
    if (!IsWindowVisible(w) || owner(w) != l->id || GetWindow(w, GW_OWNER) || !InternalGetWindowText(w, name, 200) || !*name) return TRUE;
    l->title = name;
    return FALSE;
}
inline std::wstring window_of(DWORD id)
{
    Titled l{id, {}};
    EnumWindows(titled, reinterpret_cast<LPARAM>(&l));
    return l.title;
}
// How a person calls it. Mostly what the file says, but a game made with Java or
// with a known engine is known by its window, and a short title that is part of
// the other is better: "Roblox", not "Roblox Game Client".
inline std::string called(DWORD id, const std::wstring &file)
{
    std::string said = utf8(described(file_of(id))), title = utf8(window_of(id)), is = low(said);
    while (!said.empty() && said.back() == ' ') said.pop_back();
    bool vague = said.empty() || is.find("java") != is.npos || is.find("jdk") != is.npos || is.find("python") != is.npos || is.find("unreal") != is.npos || is.find("bootstrap") != is.npos || is.find("electron") != is.npos || is.find("love") == 0;
    if (!title.empty() && title.size() < 60 && (vague || is.find(low(title)) != is.npos)) return title;
    if (!said.empty() && said.size() < 60) return said;
    std::string s = utf8(file);
    return s.size() > 4 && low(s.substr(s.size() - 4)) == ".exe" ? s.substr(0, s.size() - 4) : s;
}
// who has something open to play, first the ones that play now
inline std::vector<Player> players()
{
    std::vector<Player> l;
    std::thread([&] { // the thread of the interface belongs to another kind
        Com com;
        Outputs outputs;
        const Processes all = processes();
        wchar_t windows[MAX_PATH] = L"";
        GetWindowsDirectoryW(windows, MAX_PATH);
        for (const Session &s : outputs.sessions()) {
            if (is_elo(all, s.id) || talks(all, s.id)) continue;
            const std::wstring &file = all.at(s.id).name;
            std::string key = low(utf8(file));
            if (relay_app(key) || (!s.plays && !_wcsnicmp(file_of(s.id).c_str(), windows, wcslen(windows)))) continue;
            auto was = std::find_if(l.begin(), l.end(), [&](const Player &p) { return p.key == key; });
            if (was == l.end()) l.push_back({key, called(s.id, file), s.plays});
            else was->plays |= s.plays;
        }
    }).join();
    std::sort(l.begin(), l.end(), [](const Player &a, const Player &b) { return a.plays != b.plays ? a.plays : _stricmp(a.name.c_str(), b.name.c_str()) < 0; });
    return l;
}

// ----------------------------------------------------------------- all of them
// Listens to each program that was asked for and adds them up. One thread looks
// for who comes and goes, another adds, and each program has its own.
class Mixer {
    static constexpr unsigned Step = 480; // 10 ms
    static constexpr float Cut = 7.943f;  // 18 dB: how much Windows lowers the others during a call
    static constexpr float Least = .003f; // below this it is silence
    struct Level { Time at; float peak; bool judge = false; };
    struct Source {
        std::mutex lock; // of the next three
        std::deque<float> held;
        std::deque<Level> came;        // how loud what came was
        std::vector<Session> sessions; // the meters of the program
        // only for who adds them up
        bool playing = false, cut = false;
        float gain = 1, usual = 1;
        std::deque<Level> said, apart; // what the meter said, and how many times more that was than what came
        Time ask{}, high{};
        Tap from; // the last one, so that it stops before the rest goes
    };
    std::mutex lock; // of the next three
    std::map<DWORD, std::shared_ptr<Source>> sources;
    std::string who;
    DWORD root = 0;
    std::thread look, add;
    std::atomic<bool> stop{false}, on{false};
    HANDLE news = CreateEventW(nullptr, FALSE, FALSE, nullptr); // look now

    static float loudest(const std::deque<Level> &l, Time from, Time to)
    {
        float m = 0;
        for (const Level &x : l) if (x.at >= from && x.at <= to) m = std::max(m, x.peak);
        return m;
    }
    static void forget(std::deque<Level> &l, Time before) { while (!l.empty() && l.front().at < before) l.pop_front(); }
    // How much louder this has to be. The meter of a program says how loud it was
    // at most in the last 100 ms, before Windows lowers it, and that comes here
    // some 20 ms later. When what comes is lower by exactly as much as Windows
    // does for a call, it is that. Any other difference is a volume that the
    // program chose for itself, and stays. Nothing gets louder than it was.
    static float lift(Source &s, Time now)
    {
        if (now >= s.ask) {
            s.ask = now + 40ms;
            float top = 0, sum = 0;
            for (auto &x : s.sessions) if (float v = 0; x.meter && SUCCEEDED(x.meter->GetPeakValue(&v))) v *= x.level, sum += v, top = std::max(top, v);
            if (sum > Least) s.said.push_back({now, sum, top > sum * .97f}); // of two at once nothing exact can be told
        }
        for (Level &m : s.said) if (m.judge && now - m.at > 60ms) { // by now all of it came
            m.judge = false;
            if (float heard = loudest(s.came, m.at - 110ms, m.at + 50ms); heard > 0) s.apart.push_back({now, m.peak / heard});
        }
        forget(s.said, now - 400ms), forget(s.came, now - 400ms), forget(s.apart, now - 5s);
        const float most = loudest(s.apart, now - 1500ms, now);
        float to = 1;
        if (!s.cut) {
            auto exact = [&](float usual) { return usual > 0 && std::fabs(most / usual / Cut - 1) < .05f; };
            float before = loudest(s.apart, now - 5s, now - 3s); // the volume that it chose
            s.usual = exact(1) ? 1 : before, s.high = now;
            s.cut = exact(s.usual) && std::count_if(s.apart.begin(), s.apart.end(), [&](const Level &x) { return now - x.at < 1500ms; }) >= 6;
        } else {
            float heard = loudest(s.came, now - 100ms, now) * s.usual, said = loudest(s.said, now - 150ms, now);
            if (said > 0 && heard > 0) to = std::clamp(said * 1.15f / heard, 1.f, Cut);
            else if (heard < Least) to = s.gain; // silence says nothing
            if (to > 1.6f) s.high = now;
            // the call is over, or it was something else
            if (now - s.high > 300ms || most > s.usual * Cut * 1.15f) s.cut = false, s.apart.clear(), to = 1;
        }
        return std::min(to, s.gain * 1.12f);
    }
    static void join(Source &s, std::vector<float> &sum, Time now)
    {
        std::lock_guard<std::mutex> g(s.lock);
        float to = lift(s, now), from = std::exchange(s.gain, to);
        if (!s.playing && s.held.size() < 1440 * 2) return; // 30 ms cover a hiccup
        s.playing = s.held.size() >= Step * 2;
        if (!s.playing) return;
        for (unsigned i = 0; i < Step * 2; i++) sum[i] += s.held[i] * (from + (to - from) * float(i / 2) / float(Step));
        s.held.erase(s.held.begin(), s.held.begin() + Step * 2);
    }
    void mix(const std::function<void(const int16_t *, unsigned)> &f)
    {
        std::vector<float> now(Step * 2), last(Step * 2);
        std::vector<int16_t> out(Step * 2);
        std::vector<std::shared_ptr<Source>> all;
        // too loud together: the volume goes down a moment before, not in the middle
        float need = 1, level = 1;
        Time due = Clock::now();
        while (!stop) {
            Time t = Clock::now();
            if (t < due) { std::this_thread::sleep_for(std::min<Clock::duration>(due - t, 10ms)); continue; }
            if (t - due > 300ms) due = t; // the PC slept
            due += 10ms;
            all.clear(), last.swap(now), std::fill(now.begin(), now.end(), 0.f);
            { std::lock_guard<std::mutex> g(lock); for (auto &s : sources) all.push_back(s.second); }
            for (auto &s : all) join(*s, now, t);
            float peak = 0;
            for (float v : now) peak = std::max(peak, std::fabs(v));
            float next = peak > .98f ? .98f / peak : 1, from = level;
            level = std::min({std::exchange(need, next), next, level * 1.02f});
            for (unsigned i = 0; i < Step * 2; i++) out[i] = int16_t(std::lround(std::clamp(last[i] * (from + (level - from) * float(i / 2) / float(Step)), -1.f, 1.f) * 32767));
            f(out.data(), Step);
        }
    }
    void find(Outputs &outputs, std::map<DWORD, Time> &seen)
    {
        std::string asked;
        DWORD tree;
        { std::lock_guard<std::mutex> g(lock); asked = who, tree = root; }
        const Processes all = processes();
        const std::vector<Session> now = outputs.sessions();
        const bool many = !tree && (asked == "*" || asked == "!talk");
        auto name = [&](DWORD id) { auto p = all.find(id); return p == all.end() ? std::string() : low(utf8(p->second.name)); };
        auto out = [&](DWORD id) { return is_elo(all, id) || (many && relay_app(name(id))) || (many && asked == "!talk" && talks(all, id)); };
        std::set<DWORD> want, shy; // shy: with it would come somebody who has to stay out
        for (auto &p : all) if (out(p.first)) for (DWORD a : above(all, p.first)) shy.insert(a);
        // one that stopped may go on: until a minute later nothing of it gets lost
        Time t = Clock::now();
        for (const Session &s : now) seen[s.id] = t;
        for (auto i = seen.begin(); i != seen.end();) i = all.count(i->first) && t - i->second < 60s ? std::next(i) : seen.erase(i);
        if (tree) { if (all.count(tree)) want.insert(tree); }
        else for (auto &s : seen) if (many || name(s.first) == asked) want.insert(s.first);
        for (auto i = want.begin(); i != want.end();) i = out(*i) || shy.count(*i) ? want.erase(i) : std::next(i);
        // what a program starts already comes with it
        for (auto i = want.begin(); i != want.end();) {
            auto up = above(all, *i);
            i = std::any_of(up.begin(), up.end(), [&](DWORD a) { return want.count(a); }) ? want.erase(i) : std::next(i);
        }
        std::vector<std::shared_ptr<Source>> gone; // they end outside of the lock
        {
            std::lock_guard<std::mutex> g(lock);
            for (auto i = sources.begin(); i != sources.end();) if (want.count(i->first) && !i->second->from.ended()) ++i; else gone.push_back(i->second), i = sources.erase(i);
        }
        for (auto &s : gone) s->from.close();
        for (DWORD id : want) {
            { std::lock_guard<std::mutex> g(lock); if (sources.count(id)) continue; }
            auto s = std::make_shared<Source>();
            Source *p = s.get();
            if (!s->from.listen(id, [p](const float *pcm, unsigned n, float peak) {
                std::lock_guard<std::mutex> g(p->lock);
                p->came.push_back({Clock::now(), peak}), p->held.insert(p->held.end(), pcm, pcm + size_t(n) * 2);
                if (p->held.size() > 9600 * 2) p->held.erase(p->held.begin(), p->held.end() - 2880 * 2); // clocks differ a little
            })) continue; // again at the next look
            std::lock_guard<std::mutex> g(lock);
            sources[id] = std::move(s);
        }
        std::map<DWORD, std::vector<Session>> of;
        for (const Session &s : now) {
            if (want.count(s.id)) { of[s.id].push_back(s); continue; }
            for (DWORD a : above(all, s.id)) if (want.count(a)) { of[a].push_back(s); break; }
        }
        std::lock_guard<std::mutex> g(lock);
        for (auto &s : sources) { std::lock_guard<std::mutex> k(s.second->lock); s.second->sessions = of[s.first]; }
    }
public:
    ~Mixer() { close(), CloseHandle(news); }
    void close()
    {
        stop = true, SetEvent(news);
        if (look.joinable()) look.join();
        if (add.joinable()) add.join();
        sources.clear(), stop = on = false;
    }
    // who: "*" all but Elo, "!talk" also without the talk apps, else one program
    // by the name of its file. tree: only that process, and what it starts. Again
    // while it listens: from now on those. False when this Windows cannot.
    bool listen(const std::string &w, DWORD tree, std::function<void(const int16_t *, unsigned)> f)
    {
        { std::lock_guard<std::mutex> g(lock); who = low(w), root = tree; }
        if (on) return SetEvent(news), true;
        close();
        Tap can;
        if (!can.listen(GetCurrentProcessId(), [](const float *, unsigned, float) {})) return false;
        can.close(), on = true;
        look = std::thread([this] {
            Com com;
            Outputs outputs(news);
            std::map<DWORD, Time> seen; // who played, and when that was seen last
            while (!stop) find(outputs, seen), WaitForSingleObject(news, 1000);
            std::lock_guard<std::mutex> g(lock);
            for (auto &s : sources) s.second->from.close();
        });
        add = std::thread([this, f = std::move(f)] { Com com; soon(), mix(f); });
        return true;
    }
};
} // namespace programs
