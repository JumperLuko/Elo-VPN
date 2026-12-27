// Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The screen of Windows, with Windows.Graphics.Capture: any monitor or window,
// also games and what the graphics card draws, on Windows 10 version 1903 or
// newer. The sound comes from WASAPI (sound_win.h): all that the PC plays
// without Elo, so that nobody hears their own voice back, or only one program.
#include "capture.h"
#include "audio.h"
#include <QtWidgets>
#include <atomic>
#include <thread>
#include <windows.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <dxgi1_2.h>
#include <roapi.h>
#define ____FIReference_1_boolean_INTERFACE_DEFINED__ // here boolean is a BYTE, which is declared already
#include <windows.graphics.capture.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.h>
#include <winstring.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
namespace cap = ABI::Windows::Graphics::Capture;
namespace dx = ABI::Windows::Graphics::DirectX;

// from windows.graphics.directx.direct3d11.interop.h, which this compiler lacks
struct DECLSPEC_UUID("A9B3D012-3DF2-4EE3-B8D1-8695F457D3C1") DxgiAccess : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetInterface(REFIID iid, void **p) = 0;
};
static const IID DxgiAccessId = {0xA9B3D012, 0x3DF2, 0x4EE3, {0xB8, 0xD1, 0x86, 0x95, 0xF4, 0x57, 0xD3, 0xC1}};
// from newer headers: Windows 11 24H2 brings at most 60 pictures a second unless it is asked for more
struct DECLSPEC_UUID("67C0EA62-1F85-5061-925A-239BE0AC09CB") CaptureInterval : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_MinUpdateInterval(INT64 *) = 0; // in units of 100 ns
    virtual HRESULT STDMETHODCALLTYPE put_MinUpdateInterval(INT64) = 0;
};
static const IID CaptureIntervalId = {0x67C0EA62, 0x1F85, 0x5061, {0x92, 0x5A, 0x23, 0x9B, 0xE0, 0xAC, 0x09, 0xCB}};
static bool portuguese()
{
    QByteArray l = qgetenv("LANG");
    return l.isEmpty() ? PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_PORTUGUESE : l.startsWith("pt");
}
static QString T(const char *en, const char *por) { return QString::fromUtf8(portuguese() ? por : en); }

// The functions of the system that older versions of Windows do not have are
// looked for when they are needed: Elo itself has to start there too.
template <class F> static F look_up(const wchar_t *dll, const char *name)
{
    HMODULE m = LoadLibraryExW(dll, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    FARPROC p = m ? GetProcAddress(m, name) : nullptr;
    F f = nullptr;
    static_assert(sizeof f == sizeof p, "a function");
    memcpy(&f, &p, sizeof p);
    return f;
}
template <class I> static ComPtr<I> factory(const wchar_t *name, REFIID iid)
{
    static auto get = look_up<decltype(&RoGetActivationFactory)>(L"combase.dll", "RoGetActivationFactory");
    static auto make = look_up<decltype(&WindowsCreateStringReference)>(L"combase.dll", "WindowsCreateStringReference");
    ComPtr<I> r;
    HSTRING_HEADER h;
    HSTRING s;
    if (get && make && SUCCEEDED(make(name, UINT32(wcslen(name)), &h, &s))) get(s, iid, reinterpret_cast<void **>(r.GetAddressOf()));
    return r;
}
#define FACTORY(I, name) factory<I>(name, __uuidof(I))
static const wchar_t *const ItemName = L"Windows.Graphics.Capture.GraphicsCaptureItem", *const PoolName = L"Windows.Graphics.Capture.Direct3D11CaptureFramePool",
                     *const SessionName = L"Windows.Graphics.Capture.GraphicsCaptureSession";

struct Apartment { // Qt made this thread one of the old kind; the others are free
    HRESULT r = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~Apartment() { if (SUCCEEDED(r)) CoUninitialize(); }
};
bool Capture::possible(QString *why)
{
    boolean yes = FALSE;
    std::thread([&] {
        Apartment a;
        auto s = FACTORY(cap::IGraphicsCaptureSessionStatics, SessionName);
        auto i = FACTORY(IGraphicsCaptureItemInterop, ItemName);
        auto p = FACTORY(cap::IDirect3D11CaptureFramePoolStatics2, PoolName);
        if (!s || !i || !p || FAILED(s->IsSupported(&yes))) yes = FALSE;
    }).join();
    if (!yes && why) *why = T("Sharing the screen needs Windows 10 version 1903 or newer.", "Compartilhar a tela precisa do Windows 10 versão 1903 ou mais novo.");
    return yes;
}

// ------------------------------------------------------------ what can be shown
static QImage shrink(HDC from, int x, int y, int w, int h, HWND window)
{
    if (w < 1 || h < 1) return {};
    HDC mem = CreateCompatibleDC(from);
    BITMAPINFO b{};
    void *bits = nullptr;
    b.bmiHeader.biSize = sizeof b.bmiHeader, b.bmiHeader.biWidth = w, b.bmiHeader.biHeight = -h, b.bmiHeader.biPlanes = 1, b.bmiHeader.biBitCount = 32;
    HBITMAP map = CreateDIBSection(mem, &b, DIB_RGB_COLORS, &bits, nullptr, 0);
    QImage r;
    if (map && bits) {
        HGDIOBJ old = SelectObject(mem, map);
        BOOL ok = window ? PrintWindow(window, mem, 2 /* PW_RENDERFULLCONTENT */) : BitBlt(mem, 0, 0, w, h, from, x, y, SRCCOPY);
        GdiFlush();
        if (ok) r = QImage(static_cast<uchar *>(bits), w, h, w * 4, QImage::Format_RGB32).scaled(320, 180, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        SelectObject(mem, old);
    }
    if (map) DeleteObject(map);
    DeleteDC(mem);
    return r;
}
static BOOL CALLBACK add_monitor(HMONITOR m, HDC, LPRECT, LPARAM p)
{
    auto *l = reinterpret_cast<std::vector<Capture::Target> *>(p);
    MONITORINFO i{};
    i.cbSize = sizeof i;
    if (!GetMonitorInfoW(m, &i)) return TRUE;
    const RECT &r = i.rcMonitor;
    HDC screen = GetDC(nullptr);
    Capture::Target t{reinterpret_cast<quintptr>(m), false, {}, shrink(screen, r.left, r.top, r.right - r.left, r.bottom - r.top, nullptr)};
    ReleaseDC(nullptr, screen);
    t.name = T("Screen %1", "Tela %1").arg(l->size() + 1) + QString("  ·  %1 × %2").arg(r.right - r.left).arg(r.bottom - r.top);
    if (i.dwFlags & MONITORINFOF_PRIMARY) l->insert(l->begin(), t);
    else l->push_back(t);
    return TRUE;
}
static BOOL CALLBACK add_window(HWND w, LPARAM p)
{
    wchar_t name[200];
    DWORD pid = 0, hidden = 0;
    RECT r;
    LONG_PTR look = GetWindowLongPtrW(w, GWL_EXSTYLE);
    GetWindowThreadProcessId(w, &pid);
    if (!IsWindowVisible(w) || IsIconic(w) || pid == GetCurrentProcessId() || GetAncestor(w, GA_ROOT) != w || (look & WS_EX_TOOLWINDOW) || (GetWindow(w, GW_OWNER) && !(look & WS_EX_APPWINDOW))) return TRUE;
    if (SUCCEEDED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &hidden, sizeof hidden)) && hidden) return TRUE;
    if (IsHungAppWindow(w) || !InternalGetWindowText(w, name, 200) || !*name || !GetWindowRect(w, &r) || r.right - r.left < 60 || r.bottom - r.top < 60) return TRUE;
    wchar_t kind[64] = L"";
    GetClassNameW(w, kind, 64);
    if (!wcscmp(kind, L"Progman") || !wcscmp(kind, L"WorkerW")) return TRUE; // the desktop itself
    HDC dc = GetDC(nullptr);
    reinterpret_cast<std::vector<Capture::Target> *>(p)->push_back({reinterpret_cast<quintptr>(w), true, QString::fromWCharArray(name), shrink(dc, 0, 0, r.right - r.left, r.bottom - r.top, w)});
    ReleaseDC(nullptr, dc);
    return TRUE;
}
std::vector<Capture::Target> Capture::targets()
{
    std::vector<Target> all;
    EnumDisplayMonitors(nullptr, nullptr, add_monitor, reinterpret_cast<LPARAM>(&all));
    for (size_t i = 0; i < all.size(); i++) all[i].name.replace(QRegularExpression("\\d+(?=  )"), QString::number(i + 1));
    EnumWindows(add_window, reinterpret_cast<LPARAM>(&all));
    return all;
}

// ---------------------------------------------------------------- the picture
class WinCapture : public QObject, public Capture {
    Want want;
    std::thread work;
    std::atomic<bool> stop{false};
    std::atomic<int> fps{30};
public:
    ~WinCapture() override
    {
        stop = true;
        if (work.joinable()) work.join();
    }
    void start(const Want &w) override
    {
        want = w, fps = w.fps;
        work = std::thread([this] { run(); });
    }
    void speed(int n) override { fps = n; }
private:
    void tell(std::function<void()> f) { QMetaObject::invokeMethod(this, std::move(f), Qt::QueuedConnection); }
    void run()
    {
        Apartment a;
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext> context;
        ComPtr<IDXGIDevice> dxgi;
        ComPtr<IInspectable> shell;
        ComPtr<dx::Direct3D11::IDirect3DDevice> direct;
        ComPtr<cap::IGraphicsCaptureItem> item;
        ComPtr<cap::IDirect3D11CaptureFramePool> pool;
        ComPtr<cap::IGraphicsCaptureSession> session;
        auto d3d = look_up<decltype(&D3D11CreateDevice)>(L"d3d11.dll", "D3D11CreateDevice");
        auto wrap = look_up<HRESULT(WINAPI *)(IDXGIDevice *, IInspectable **)>(L"d3d11.dll", "CreateDirect3D11DeviceFromDXGIDevice");
        auto items = FACTORY(IGraphicsCaptureItemInterop, ItemName);
        auto pools = FACTORY(cap::IDirect3D11CaptureFramePoolStatics2, PoolName);
        HRESULT r = d3d && wrap && items && pools ? S_OK : E_NOTIMPL;
        if (SUCCEEDED(r) && FAILED(r = d3d(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context)))
            r = d3d(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context);
        if (SUCCEEDED(r)) r = device.As(&dxgi);
        if (SUCCEEDED(r)) r = wrap(dxgi.Get(), &shell);
        if (SUCCEEDED(r)) r = shell.As(&direct);
        HWND window = want.window ? reinterpret_cast<HWND>(want.target) : nullptr;
        if (SUCCEEDED(r)) r = window ? items->CreateForWindow(window, __uuidof(cap::IGraphicsCaptureItem), reinterpret_cast<void **>(item.GetAddressOf()))
                                     : items->CreateForMonitor(reinterpret_cast<HMONITOR>(want.target), __uuidof(cap::IGraphicsCaptureItem), reinterpret_cast<void **>(item.GetAddressOf()));
        ABI::Windows::Graphics::SizeInt32 size{};
        if (SUCCEEDED(r)) r = item->get_Size(&size);
        size.Width = qMax<INT32>(size.Width, 1), size.Height = qMax<INT32>(size.Height, 1);
        const auto format = dx::DirectXPixelFormat_B8G8R8A8UIntNormalized;
        if (SUCCEEDED(r)) r = pools->CreateFreeThreaded(direct.Get(), format, 2, size, &pool);
        if (SUCCEEDED(r)) r = pool->CreateCaptureSession(item.Get(), &session);
        ComPtr<CaptureInterval> five;
        int rate = fps;
        auto often = [&] { if (five) five->put_MinUpdateInterval(qMax(10000, 5000000 / rate)); }; // half of the time between two pictures, so that none is missed
        if (SUCCEEDED(r)) {
            ComPtr<cap::IGraphicsCaptureSession3> three; // Windows 11 can leave the yellow border out
            if (SUCCEEDED(session.As(&three))) three->put_IsBorderRequired(FALSE);
            session.Get()->QueryInterface(CaptureIntervalId, reinterpret_cast<void **>(five.GetAddressOf())), often();
            r = session->StartCapture();
        }
        if (FAILED(r)) {
            QString why = T("Windows did not let Elo capture this (%1).", "O Windows não deixou o Elo capturar isto (%1).").arg(quint32(r), 8, 16, QChar('0'));
            return tell([this, why] { if (failed) failed(why); });
        }
        tell([this] { if (ready) ready(want.window); });
        ComPtr<ID3D11Texture2D> copy;
        D3D11_TEXTURE2D_DESC have{};
        qint64 gap = 1000000 / rate;
        QElapsedTimer clock;
        clock.start();
        qint64 due = 0;
        MONITORINFO mi{};
        mi.cbSize = sizeof mi;
        timeBegin();
        while (!stop) {
            if (rate != fps) rate = fps, gap = 1000000 / rate, due = 0, often();
            qint64 now = clock.nsecsElapsed() / 1000;
            if (now < due) { Sleep(DWORD(std::clamp<qint64>((due - now) / 1000, 1, 15))); continue; }
            if (window ? !IsWindow(window) : !GetMonitorInfoW(reinterpret_cast<HMONITOR>(want.target), &mi)) {
                tell([this] { if (over) over(); });
                break;
            }
            ComPtr<cap::IDirect3D11CaptureFrame> frame, next;
            while (SUCCEEDED(pool->TryGetNextFrame(&next)) && next) shut(frame.Get()), frame = next, next.Reset(); // the newest one
            if (!frame) { // nothing new yet: look again soon, or a picture would wait for a whole turn
                Sleep(rate > 60 ? 1 : 4);
                continue;
            }
            due = qMax(due + gap, now - gap);
            ComPtr<dx::Direct3D11::IDirect3DSurface> surface;
            ComPtr<DxgiAccess> access;
            ComPtr<ID3D11Texture2D> texture;
            ABI::Windows::Graphics::SizeInt32 is{};
            if (SUCCEEDED(frame->get_ContentSize(&is)) && SUCCEEDED(frame->get_Surface(&surface)) &&
                SUCCEEDED(surface.Get()->QueryInterface(DxgiAccessId, reinterpret_cast<void **>(access.GetAddressOf()))) &&
                SUCCEEDED(access->GetInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void **>(texture.GetAddressOf())))) {
                D3D11_TEXTURE2D_DESC t;
                texture->GetDesc(&t);
                if (!copy || t.Width != have.Width || t.Height != have.Height) {
                    have = t;
                    have.Usage = D3D11_USAGE_STAGING, have.BindFlags = 0, have.CPUAccessFlags = D3D11_CPU_ACCESS_READ, have.MiscFlags = 0, have.MipLevels = have.ArraySize = 1;
                    copy.Reset();
                    if (FAILED(device->CreateTexture2D(&have, nullptr, &copy))) copy.Reset();
                }
                D3D11_MAPPED_SUBRESOURCE m;
                if (copy && (context->CopyResource(copy.Get(), texture.Get()), SUCCEEDED(context->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &m)))) {
                    put(static_cast<uint8_t *>(m.pData), int(qMin<UINT>(t.Width, UINT(qMax<INT32>(is.Width, 0)))), int(qMin<UINT>(t.Height, UINT(qMax<INT32>(is.Height, 0)))), int(m.RowPitch), false);
                    context->Unmap(copy.Get(), 0);
                }
            }
            shut(frame.Get());
            if (is.Width > 0 && is.Height > 0 && (is.Width != size.Width || is.Height != size.Height)) { // the window has another size now
                size = is;
                pool->Recreate(direct.Get(), format, 2, size);
            }
        }
        timeEnd();
        shut(session.Get()), shut(pool.Get());
    }
    static void shut(IUnknown *u)
    {
        ComPtr<ABI::Windows::Foundation::IClosable> c;
        if (u && SUCCEEDED(u->QueryInterface(__uuidof(ABI::Windows::Foundation::IClosable), reinterpret_cast<void **>(c.GetAddressOf())))) c->Close();
    }
    // Sleep in steps of a millisecond instead of 16, only meanwhile. Windows 11
    // forgets that, and slows a program down, when its windows are behind a
    // game or minimized, which is how one shares a game.
    static void timeBegin() { if (auto f = look_up<UINT(WINAPI *)(UINT)>(L"winmm.dll", "timeBeginPeriod")) f(1); awake(true); }
    static void timeEnd() { if (auto f = look_up<UINT(WINAPI *)(UINT)>(L"winmm.dll", "timeEndPeriod")) f(1); awake(false); }
    static void awake(bool on)
    {
        struct { ULONG version, control, state; } s{1, on ? 5u : 0u, 0}; // PROCESS_POWER_THROTTLING_STATE: execution speed 1, timer resolution 4
        auto f = look_up<BOOL(WINAPI *)(HANDLE, int, LPVOID, DWORD)>(L"kernel32.dll", "SetProcessInformation");
        if (f && !f(GetCurrentProcess(), 4 /* ProcessPowerThrottling */, &s, sizeof s) && on) s.control = 1, f(GetCurrentProcess(), 4, &s, sizeof s); // Windows 10 only knows the first
    }
};
Capture *Capture::make() { return new WinCapture; }

// ------------------------------------------------------------------ the sound
class WinHearing : public Hearing {
    std::unique_ptr<ScreenSound> listener; // the last one, so that it stops before the rest goes
public:
    bool hear(const QString &what, quintptr window, QString *why) override
    {
        if (what.isEmpty()) return listener.reset(), true;
        unsigned long tree = what == Window ? ScreenSound::owner(reinterpret_cast<void *>(window)) : 0;
        auto l = listener ? nullptr : std::make_unique<ScreenSound>();
        if (l) l->raw = [this](const int16_t *pcm, unsigned n) { out(pcm, n); };
        if ((l ? l : listener)->listen(what.toStdString(), tree)) {
            if (l) listener = std::move(l);
            return true;
        }
        if (why) *why = what == NoTalk ? T("Leaving out the talk apps needs Windows 10 version 2004 or later. Choose another sound.", "Deixar de fora os apps de conversa precisa do Windows 10 versão 2004 ou mais novo. Escolha outra opção de som.")
                      : what == All ? T("Windows did not let Elo hear what this PC plays.", "O Windows não deixou o Elo ouvir o que este PC toca.")
                                    : T("The sound of only one program needs Windows 10 version 2004 or later. Choose another sound.", "O som de só um programa precisa do Windows 10 versão 2004 ou mais novo. Escolha outra opção de som.");
        return false;
    }
};
Hearing *Hearing::make() { return new WinHearing; }
std::vector<Hearing::Program> Hearing::programs()
{
    std::vector<Program> l;
    for (const auto &p : ScreenSound::players()) l.push_back({QString::fromStdString(p.key), QString::fromStdString(p.name)});
    return l;
}
