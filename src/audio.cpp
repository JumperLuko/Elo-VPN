#include "audio.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#ifdef _WIN32
#include <opus.h>
#define MA_ENABLE_WASAPI
#else
#include <opus/opus.h>
#define MA_ENABLE_PULSEAUDIO
#endif
#define MA_ENABLE_ONLY_SPECIFIC_BACKENDS
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>
#include <rnnoise.h>
#ifdef _WIN32
#include "talk_apps.h"
#include <audioclient.h>
#include <audiopolicy.h>
#include <chrono>
#include <deque>
#include <future>
#include <map>
#include <mmdeviceapi.h>
#include <set>
#include <tlhelp32.h>
#include <thread>
#endif

// The noise of the room out of 20 ms of the microphone. RNNoise only knows
// 48 kHz, in pieces of 10 ms: up by three, through it and down again. What
// Elo sends has nothing above 8 kHz, so nothing is lost on the way. It makes
// the voice 12 ms later.
class Quiet {
    static constexpr int By = 3, Taps = 96, In = VoiceAudio::Samples, Up = In * By, Piece = Up / 2;
    std::unique_ptr<DenoiseState, void (*)(DenoiseState *)> net{rnnoise_create(nullptr), rnnoise_destroy};
    float shape[Taps], in[Taps / By + In]{}, up[Taps + Up]{};
public:
    Quiet()
    {
        float sum = 0;
        for (int i = 0; i < Taps; i++) { // a low pass at 7.6 kHz, with a Blackman window
            float x = float(i) - (Taps - 1) / 2.f, w = 6.2831853f * float(i) / (Taps - 1), t = 3.14159265f * x;
            sum += shape[i] = std::sin(t * 2 * 7600 / 48000) / t * (.42f - .5f * std::cos(w) + .08f * std::cos(2 * w));
        }
        for (float &v : shape) v /= sum;
    }
    void clean(int16_t *pcm)
    {
        if (!net) return;
        for (int i = 0; i < In; i++) in[Taps / By + i] = pcm[i];
        for (int i = 0; i < Up; i++) {
            float v = 0;
            for (int k = i % By, at = Taps / By + i / By; k < Taps; k += By) v += shape[k] * in[at--];
            up[Taps + i] = v * By;
        }
        std::copy(in + In, in + In + Taps / By, in);
        for (int i = 0; i < 2; i++) rnnoise_process_frame(net.get(), up + Taps + i * Piece, up + Taps + i * Piece);
        for (int i = 0; i < In; i++) {
            float v = 0;
            for (int k = 0, at = Taps + i * By; k < Taps; k++) v += shape[k] * up[at - k];
            pcm[i] = int16_t(std::lround(std::clamp(v, -32768.f, 32767.f)));
        }
        std::copy(up + Up, up + Up + Taps, up);
    }
};

struct VoiceAudio::State {
    ma_context context{};
    ma_device mic{}, speaker{};
    bool opened = false, micOpen = false, speakerOpen = false;
    OpusEncoder *encoder;
    std::unique_ptr<Quiet> quiet;
    std::mutex in, out;
    bool enabled = false;
    int16_t input[Samples]{}, output[Samples]{};
    unsigned recorded = 0, played = Samples;
    uint32_t seq = 0, sent = 0;
    // At most four pending input frames. The output holds 60 ms before
    // playing, reorders packets and never lets old speech build up. Each
    // person has a decoder and a buffer, and the voices are added up.
    Packet tx[4];
    struct Voice {
        OpusDecoder *decoder;
        Packet rx[10];
        uint32_t expected = 0;
        int prefill = -1, losses = 0, loud = 0;
        Voice() { int err; decoder = opus_decoder_create(Rate, 1, &err); }
        ~Voice() { if (decoder) opus_decoder_destroy(decoder); }
        Voice(const Voice &) = delete;
        Voice &operator=(const Voice &) = delete;
    };
    static constexpr size_t MostVoices = 16;
    std::map<uint32_t, std::unique_ptr<Voice>> voices;
    int loud = 0;                // frames since the microphone heard somebody, counted down
    static bool talks(const int16_t *pcm)
    {
        int64_t e = 0;
        for (unsigned i = 0; i < Samples; i++) e += int32_t(pcm[i]) * pcm[i];
        return e / Samples > 300 * 300;
    }
    State()
    {
        int err;
        encoder = opus_encoder_create(Rate, 1, OPUS_APPLICATION_VOIP, &err);
        if (encoder) {
            opus_encoder_ctl(encoder, OPUS_SET_BITRATE(24000));
            opus_encoder_ctl(encoder, OPUS_SET_COMPLEXITY(4));
        }
    }
    ~State()
    {
        if (micOpen) ma_device_uninit(&mic);
        if (speakerOpen) ma_device_uninit(&speaker);
        if (opened) ma_context_uninit(&context);
        if (encoder) opus_encoder_destroy(encoder);
    }
    bool open()
    {
        if (opened) return true;
        ma_context_config c = ma_context_config_init();
#ifndef _WIN32
        c.pulse.pApplicationName = "Elo";
#endif
        opened = ma_context_init(nullptr, 0, &c, &context) == MA_SUCCESS;
        return opened;
    }
    static std::string key(const ma_device_id &id)
    {
#ifdef _WIN32
        auto *p = reinterpret_cast<const char *>(id.wasapi);
        size_t n = 0;
        while (n < sizeof id.wasapi / sizeof *id.wasapi && id.wasapi[n]) n++;
        return {p, n * sizeof *id.wasapi};
#else
        return id.pulse;
#endif
    }
    ma_device_info *list(bool inputDevice, ma_uint32 &count)
    {
        ma_device_info *a = nullptr, *b = nullptr;
        ma_uint32 na = 0, nb = 0;
        if (!open() || ma_context_get_devices(&context, &a, &na, &b, &nb) != MA_SUCCESS) return nullptr;
        count = inputDevice ? nb : na;
        return inputDevice ? b : a;
    }
};

VoiceAudio::VoiceAudio() : impl(new State) {}
VoiceAudio::~VoiceAudio() = default;
std::vector<VoiceAudio::Device> VoiceAudio::devices(bool input)
{
    std::vector<Device> result;
    ma_uint32 n = 0;
    auto *info = impl->list(input, n);
    for (ma_uint32 i = 0; i < n; i++) result.push_back({State::key(info[i].id), info[i].name});
    return result;
}
bool VoiceAudio::start(bool input, const std::string &id)
{
    auto &s = *impl;
    auto &dev = input ? s.mic : s.speaker;
    bool &ready = input ? s.micOpen : s.speakerOpen;
    if (ready) ma_device_uninit(&dev), ready = false;
    if (!s.open() || !s.encoder) return false;
    ma_device_config config = ma_device_config_init(input ? ma_device_type_capture : ma_device_type_playback);
    config.sampleRate = Rate;
    config.periodSizeInFrames = Samples;
    config.capture.format = config.playback.format = ma_format_s16;
    config.capture.channels = config.playback.channels = 1;
    config.pUserData = this;
    config.dataCallback = [](ma_device *device, void *out, const void *in, ma_uint32 n) {
        auto *call = static_cast<VoiceAudio *>(device->pUserData);
        if (in) call->capture(static_cast<const int16_t *>(in), n);
        if (out) call->play(static_cast<int16_t *>(out), n);
    };
    ma_device_id selected{};
    if (!id.empty()) {
        ma_uint32 n = 0;
        auto *info = s.list(input, n);
        ma_uint32 i = 0;
        while (i < n && State::key(info[i].id) != id) i++;
        if (i == n) return false; // never silently switch to another microphone
        selected = info[i].id;
        if (input) config.capture.pDeviceID = &selected;
        else config.playback.pDeviceID = &selected;
    }
    if (ma_device_init(&s.context, &config, &dev) != MA_SUCCESS) return false;
    ready = true;
    return ma_device_start(&dev) == MA_SUCCESS;
}
bool VoiceAudio::running(bool input) const
{
    auto &s = *impl;
    return (input ? s.micOpen : s.speakerOpen) && ma_device_is_started(input ? &s.mic : &s.speaker);
}
void VoiceAudio::microphone(bool on)
{
    auto &s = *impl;
    std::lock_guard<std::mutex> guard(s.in);
    if (on == s.enabled) return;
    s.enabled = on;
    s.recorded = 0, s.loud = 0;
    s.sent = s.seq;
    if (!on && s.encoder) opus_encoder_ctl(s.encoder, OPUS_RESET_STATE);
}
void VoiceAudio::quiet(bool on)
{
    auto &s = *impl;
    if (on == !!s.quiet) return;
    auto q = on ? std::make_unique<Quiet>() : nullptr;
    std::lock_guard<std::mutex> guard(s.in);
    s.quiet.swap(q);
}
void VoiceAudio::capture(const int16_t *pcm, unsigned count)
{
    auto &s = *impl;
    std::lock_guard<std::mutex> guard(s.in);
    if (!s.enabled || !s.encoder) return;
    while (count) {
        unsigned n = std::min(Samples - s.recorded, count);
        std::copy_n(pcm, n, s.input + s.recorded);
        pcm += n, count -= n, s.recorded += n;
        if (s.recorded != Samples) break;
        s.recorded = 0;
        if (s.quiet) s.quiet->clean(s.input);
        s.loud = State::talks(s.input) ? 15 : std::max(0, s.loud - 1);
        Packet &p = s.tx[s.seq % 4];
        p.seq = s.seq;
        p.size = opus_encode(s.encoder, s.input, Samples, p.data, VOICE_MAX);
        if (p.size > 0) s.seq++;
    }
}
bool VoiceAudio::read(Packet &p)
{
    auto &s = *impl;
    std::lock_guard<std::mutex> guard(s.in);
    if (s.sent == s.seq) return false;
    if (s.seq - s.sent > 4) s.sent = s.seq - 1;
    p = s.tx[s.sent++ % 4];
    return true;
}
void VoiceAudio::receive(const Packet &p, uint32_t who)
{
    if (p.size <= 0 || p.size > VOICE_MAX || opus_packet_get_nb_samples(p.data, p.size, Rate) != Samples) return;
    auto &s = *impl;
    std::lock_guard<std::mutex> guard(s.out);
    auto &slot = s.voices[who];
    if (!slot) {
        if (s.voices.size() > State::MostVoices) return void(s.voices.erase(who));
        slot = std::make_unique<State::Voice>();
    }
    auto &v = *slot;
    int32_t ahead = int32_t(p.seq - v.expected);
    if (v.prefill >= 0 && ahead < 0) return;
    if (v.prefill < 0 || ahead >= 10) {
        for (auto &x : v.rx) x.size = 0;
        v.expected = p.seq, v.prefill = 3, v.losses = 0;
    }
    v.rx[p.seq % 10] = p;
}
void VoiceAudio::forget(uint32_t who)
{
    std::lock_guard<std::mutex> guard(impl->out);
    impl->voices.erase(who);
}
bool VoiceAudio::speaking(uint32_t who) const
{
    std::lock_guard<std::mutex> guard(impl->out);
    auto v = impl->voices.find(who);
    return v != impl->voices.end() && v->second->loud > 0;
}
bool VoiceAudio::speaking() const
{
    std::lock_guard<std::mutex> guard(impl->in);
    return impl->enabled && impl->loud > 0;
}
void VoiceAudio::play(int16_t *pcm, unsigned count)
{
    auto &s = *impl;
    while (count) {
        if (s.played == Samples) {
            int sum[Samples]{};
            int16_t one[Samples];
            std::lock_guard<std::mutex> guard(s.out);
            for (auto &x : s.voices) {
                auto &v = *x.second;
                Packet p;
                bool decode = false;
                if (v.prefill > 0) v.prefill--;
                else if (v.prefill == 0) {
                    Packet &slot = v.rx[v.expected % 10];
                    if (slot.size && slot.seq == v.expected) p = slot, slot.size = 0, v.losses = 0;
                    else if (++v.losses >= 3) v.prefill = -1;
                    v.expected++;
                    decode = v.prefill == 0;
                }
                // Conceal short gaps with Opus. Longer gaps (including mute)
                // start a fresh buffer instead of playing stale frames.
                int n = decode && v.decoder ? opus_decode(v.decoder, p.size ? p.data : nullptr, p.size, one, Samples, 0) : 0;
                v.loud = n == Samples && State::talks(one) ? 15 : std::max(0, v.loud - 1);
                if (n == Samples) for (unsigned i = 0; i < Samples; i++) sum[i] += one[i];
            }
            for (unsigned i = 0; i < Samples; i++) s.output[i] = int16_t(std::clamp(sum[i], -32768, 32767));
            s.played = 0;
        }
        unsigned n = std::min(Samples - s.played, count);
        int gain = volume.load();
        for (unsigned i = 0; i < n; i++) pcm[i] = int16_t(s.output[s.played + i] * gain / 100);
        pcm += n, count -= n, s.played += n;
    }
}

// ------------------------------------------------------------ stereo, 48 kHz
// A device of its own, which hands over or asks for two channels.
struct Stereo {
    ma_context context{};
    ma_device device{};
    bool opened = false, ready = false;
    std::function<void(int16_t *, const int16_t *, unsigned)> work;
    ~Stereo() { close(); }
    void close()
    {
        if (ready) ma_device_uninit(&device), ready = false;
        if (opened) ma_context_uninit(&context), opened = false;
    }
    bool open(ma_device_type type, const std::string &id)
    {
        close();
        ma_context_config c = ma_context_config_init();
#ifndef _WIN32
        c.pulse.pApplicationName = "Elo"; // how capture_linux.cpp leaves it out
#endif
        if (ma_context_init(nullptr, 0, &c, &context) != MA_SUCCESS) return false;
        opened = true;
        ma_device_config d = ma_device_config_init(type);
        d.sampleRate = 48000, d.periodSizeInFrames = 480;
        d.playback.format = d.capture.format = ma_format_s16, d.playback.channels = d.capture.channels = 2;
        d.pUserData = this;
        d.dataCallback = [](ma_device *dev, void *out, const void *in, ma_uint32 n) {
            static_cast<Stereo *>(dev->pUserData)->work(static_cast<int16_t *>(out), static_cast<const int16_t *>(in), n);
        };
        ma_device_id chosen{};
        if (!id.empty() && id.size() < sizeof chosen) {
            memcpy(&chosen, id.data(), id.size());
            (type == ma_device_type_playback ? d.playback.pDeviceID : d.capture.pDeviceID) = &chosen;
        }
        if (ma_device_init(&context, &d, &device) != MA_SUCCESS) return false;
        ready = true;
        return ma_device_start(&device) == MA_SUCCESS;
    }
};

// ---------------------------------------------------------- the sounds of Elo
#define QUOTE_(x) #x
#define QUOTE(x) QUOTE_(x)
#ifdef _WIN32
#define READ_ONLY ".section .rdata,\"dr\"\n"
#else
#define READ_ONLY ".section .rodata,\"a\",@progbits\n"
#endif
#define SYMBOL(name) QUOTE(__USER_LABEL_PREFIX__) #name
#define INSIDE(name, file)                                                    \
    extern "C" const unsigned char name[], name##_end[];                      \
    __asm__(READ_ONLY ".globl " SYMBOL(name) "\n" SYMBOL(name) ":\n.incbin \"" ELO_ASSETS "/sounds/" file "\"\n" \
            ".globl " SYMBOL(name##_end) "\n" SYMBOL(name##_end) ":\n.byte 0\n.text\n");
INSIDE(elo_message, "message.opus")
INSIDE(elo_calling, "calling.opus")
INSIDE(elo_ringing, "ringing.opus")
INSIDE(elo_joined, "joined.opus")
INSIDE(elo_online, "online.opus")

// An Ogg file made by assets/sounds/make.py, never one from outside.
std::vector<int16_t> Chime::samples(What w)
{
    static const unsigned char *const files[][2] = {{elo_message, elo_message_end}, {elo_calling, elo_calling_end}, {elo_ringing, elo_ringing_end}, {elo_joined, elo_joined_end}, {elo_online, elo_online_end}};
    const unsigned char *p = files[w][0], *end = files[w][1];
    std::vector<int16_t> all;
    std::vector<unsigned char> one;
    int err, count = 0;
    size_t skip = 0;
    OpusDecoder *d = opus_decoder_create(48000, 2, &err);
    while (d && end - p >= 27 && !memcmp(p, "OggS", 4)) {
        const unsigned char *lace = p + 27, *data = lace + p[26];
        for (int i = 0; i < p[26]; i++) {
            one.insert(one.end(), data, data + lace[i]), data += lace[i];
            if (lace[i] == 255) continue;
            if (!count && one.size() > 11) skip = size_t(one[10] | one[11] << 8) * 2;
            if (count++ > 1) {
                int16_t pcm[5760 * 2];
                int n = opus_decode(d, one.data(), int(one.size()), pcm, 5760, 0);
                if (n > 0) all.insert(all.end(), pcm, pcm + n * 2);
            }
            one.clear();
        }
        p = data;
    }
    if (d) opus_decoder_destroy(d);
    all.erase(all.begin(), all.begin() + long(std::min(skip, all.size())));
    return all;
}
struct Chime::State {
    std::vector<int16_t> pcm;
    std::atomic<size_t> at{0};
    bool again = false;
    Stereo out; // the last one, so that it closes before what it reads
};
Chime::Chime() : impl(new State) {}
Chime::~Chime() = default;
bool Chime::start(What w, bool again, const std::string &device)
{
    auto &s = *impl;
    s.out.close();
    s.pcm = samples(w), s.at = 0, s.again = again;
    if (s.pcm.empty()) return false;
    s.out.work = [&s](int16_t *out, const int16_t *, unsigned n) {
        size_t at = s.at, size = s.pcm.size();
        for (size_t i = 0; i < size_t(n) * 2; i++) {
            if (at >= size && s.again) at = 0;
            out[i] = at < size ? s.pcm[at] : int16_t(0);
            at++;
        }
        s.at = at;
    };
    return s.out.open(ma_device_type_playback, device) || (!device.empty() && s.out.open(ma_device_type_playback, {}));
}
// a moment after the last sample, which may still be on its way to the speakers
bool Chime::over() const { return !impl->again && impl->at > impl->pcm.size() + 48000 * 2 / 4; }

// ------------------------------------------------- the sound of a shared screen
#ifdef _WIN32
// What one program plays, or everybody else. Windows 10 since version 2004 has
// it; miniaudio asks for it in a way that only works in Store programs.
class Programs {
    struct Ready : IActivateAudioInterfaceCompletionHandler, IAgileObject {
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
    std::thread work;
    std::atomic<bool> stop{false};
    static HRESULT open(DWORD program, bool all_but, HANDLE event, IAudioClient **client, IAudioCaptureClient **capture)
    {
        using Activate = HRESULT(WINAPI *)(LPCWSTR, REFIID, PROPVARIANT *, IActivateAudioInterfaceCompletionHandler *, IActivateAudioInterfaceAsyncOperation **);
        HMODULE m = LoadLibraryExW(L"mmdevapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        FARPROC p = m ? GetProcAddress(m, "ActivateAudioInterfaceAsync") : nullptr;
        Activate activate = nullptr;
        memcpy(&activate, &p, sizeof p);
        if (!activate) return E_NOTIMPL;
        Ask ask{1, program, all_but};
        PROPVARIANT v{};
        v.vt = VT_BLOB, v.blob.cbSize = sizeof ask, v.blob.pBlobData = reinterpret_cast<BYTE *>(&ask);
        IActivateAudioInterfaceAsyncOperation *op = nullptr;
        IUnknown *u = nullptr;
        auto *ready = new Ready;
        HRESULT r = activate(L"VAD\\Process_Loopback", __uuidof(IAudioClient), &v, ready, &op), inner = E_FAIL;
        if (SUCCEEDED(r)) r = WaitForSingleObject(ready->event, 3000) ? E_FAIL : op->GetActivateResult(&inner, &u);
        if (SUCCEEDED(r)) r = inner;
        if (op) op->Release();
        ready->Release();
        if (SUCCEEDED(r)) r = u->QueryInterface(__uuidof(IAudioClient), reinterpret_cast<void **>(client));
        if (u) u->Release();
        WAVEFORMATEX f{WAVE_FORMAT_PCM, 2, 48000, 192000, 4, 16, 0};
        if (SUCCEEDED(r)) r = (*client)->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK, 200000, 0, &f, nullptr);
        if (SUCCEEDED(r)) r = (*client)->SetEventHandle(event);
        if (SUCCEEDED(r)) r = (*client)->GetService(__uuidof(IAudioCaptureClient), reinterpret_cast<void **>(capture));
        return SUCCEEDED(r) ? (*client)->Start() : r;
    }
public:
    ~Programs() { close(); }
    void close()
    {
        stop = true;
        if (work.joinable()) work.join();
        stop = false;
    }
    bool listen(DWORD program, bool all_but, std::function<void(const int16_t *, unsigned)> f)
    {
        close();
        auto good = std::make_shared<std::promise<bool>>();
        auto answer = good->get_future();
        work = std::thread([this, program, all_but, good, f = std::move(f)] {
            HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            IAudioClient *client = nullptr;
            IAudioCaptureClient *capture = nullptr;
            bool on = SUCCEEDED(open(program, all_but, event, &client, &capture));
            good->set_value(on);
            std::vector<int16_t> nothing;
            while (on && !stop) {
                WaitForSingleObject(event, 50);
                BYTE *b;
                UINT32 n;
                DWORD flags;
                while (!stop && SUCCEEDED(capture->GetNextPacketSize(&n)) && n && SUCCEEDED(capture->GetBuffer(&b, &n, &flags, nullptr, nullptr))) {
                    if (flags & AUDCLNT_BUFFERFLAGS_SILENT) nothing.assign(size_t(n) * 2, 0), f(nothing.data(), n);
                    else f(reinterpret_cast<const int16_t *>(b), n);
                    capture->ReleaseBuffer(n);
                }
            }
            if (on) client->Stop();
            if (capture) capture->Release();
            if (client) client->Release();
            CloseHandle(event);
            if (SUCCEEDED(com)) CoUninitialize();
        });
        return answer.get();
    }
};
// All that plays, but Elo and the programs people talk with. Windows can only
// leave out one program, so this listens to each of the others and adds them up.
class Quiet {
    struct Source {
        std::mutex lock;
        std::deque<int16_t> held;
        bool on = false, playing = false;
        Programs from; // the last one, so that it stops before the rest goes
    };
    struct Process { DWORD parent; std::wstring name; ULONGLONG born; };
    using Processes = std::map<DWORD, Process>;
    std::map<DWORD, std::unique_ptr<Source>> sources; // only the thread touches it
    std::thread work;
    std::atomic<bool> stop{false};
    static std::string plain(const std::wstring &w) { std::string s; for (wchar_t c : w) s += c < 128 ? char(c) : '?'; return s; }
    static Processes processes()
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
    static std::vector<DWORD> above(const Processes &all, DWORD id)
    {
        std::vector<DWORD> up;
        for (auto p = all.find(id); p != all.end() && up.size() < 32;) {
            auto q = all.find(p->second.parent);
            if (q == all.end() || q->first == p->first || (p->second.born && q->second.born > p->second.born)) break;
            up.push_back(q->first), p = q;
        }
        return up;
    }
    static bool talks(const Processes &all, DWORD id)
    {
        auto p = all.find(id);
        if (p == all.end()) return true; // nobody is heard before it is known who it is
        if (talk_app(plain(p->second.name))) return true;
        if (_wcsicmp(p->second.name.c_str(), L"msedgewebview2.exe")) return false; // the pages inside other programs
        for (DWORD a : above(all, id)) if (talk_app(plain(all.at(a).name))) return true;
        return false;
    }
    static std::set<DWORD> players()
    {
        std::set<DWORD> who;
        IMMDeviceEnumerator *all = nullptr;
        IMMDeviceCollection *some = nullptr;
        UINT n = 0;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void **>(&all)))) return who;
        if (SUCCEEDED(all->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &some))) some->GetCount(&n);
        for (UINT i = 0; i < n; i++) {
            IMMDevice *d = nullptr;
            IAudioSessionManager2 *m = nullptr;
            IAudioSessionEnumerator *l = nullptr;
            int k = 0;
            if (SUCCEEDED(some->Item(i, &d)) && SUCCEEDED(d->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(&m))) && SUCCEEDED(m->GetSessionEnumerator(&l))) l->GetCount(&k);
            for (int j = 0; j < k; j++) {
                IAudioSessionControl *c = nullptr;
                IAudioSessionControl2 *c2 = nullptr;
                DWORD id = 0;
                AudioSessionState state = AudioSessionStateExpired;
                if (SUCCEEDED(l->GetSession(j, &c)) && SUCCEEDED(c->GetState(&state)) && state != AudioSessionStateExpired &&
                    SUCCEEDED(c->QueryInterface(__uuidof(IAudioSessionControl2), reinterpret_cast<void **>(&c2))) && SUCCEEDED(c2->GetProcessId(&id)) && id) who.insert(id);
                if (c2) c2->Release();
                if (c) c->Release();
            }
            if (l) l->Release();
            if (m) m->Release();
            if (d) d->Release();
        }
        if (some) some->Release();
        all->Release();
        return who;
    }
    void look()
    {
        Processes all = processes();
        std::set<DWORD> who = players(), want, shy; // shy: listening to it would bring somebody who talks, or Elo
        const DWORD me = GetCurrentProcessId();
        for (auto &p : all) if (p.first == me || talks(all, p.first)) for (DWORD a : above(all, p.first)) shy.insert(a);
        for (DWORD id : who) if (id != me && !shy.count(id) && !talks(all, id)) want.insert(id);
        // what a program starts already comes with it
        for (auto i = want.begin(); i != want.end();) {
            auto up = above(all, *i);
            bool inside = std::any_of(up.begin(), up.end(), [&](DWORD a) { return a == me || want.count(a); });
            i = inside ? want.erase(i) : std::next(i);
        }
        for (auto i = sources.begin(); i != sources.end();) i = want.count(i->first) ? std::next(i) : sources.erase(i);
        for (DWORD id : want) if (!sources.count(id)) {
            auto s = std::make_unique<Source>();
            Source *p = s.get();
            s->on = s->from.listen(id, false, [p](const int16_t *pcm, unsigned n) {
                std::lock_guard<std::mutex> g(p->lock);
                p->held.insert(p->held.end(), pcm, pcm + size_t(n) * 2);
                if (p->held.size() > 9600 * 2) p->held.erase(p->held.begin(), p->held.end() - 2880 * 2); // clocks differ a little
            });
            if (s->on) sources[id] = std::move(s); // else again at the next look
        }
    }
public:
    ~Quiet() { close(); }
    void close()
    {
        stop = true;
        if (work.joinable()) work.join();
        stop = false;
    }
    bool listen(std::function<void(const int16_t *, unsigned)> f)
    {
        close();
        Programs can; // this Windows knows how to listen to one program
        if (!can.listen(GetCurrentProcessId(), false, [](const int16_t *, unsigned) {})) return false;
        can.close();
        work = std::thread([this, f = std::move(f)] {
            HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            constexpr unsigned Step = 480;
            std::vector<int> sum(Step * 2);
            std::vector<int16_t> out(Step * 2);
            auto due = std::chrono::steady_clock::now(), next = due;
            while (!stop) {
                auto now = std::chrono::steady_clock::now();
                if (now >= next) look(), next = std::chrono::steady_clock::now() + std::chrono::milliseconds(400);
                if (now < due) { std::this_thread::sleep_for(std::min<std::chrono::steady_clock::duration>(due - now, std::chrono::milliseconds(10))); continue; }
                if (now - due > std::chrono::milliseconds(300)) due = now; // the PC slept
                due += std::chrono::milliseconds(10);
                std::fill(sum.begin(), sum.end(), 0);
                for (auto &s : sources) {
                    std::lock_guard<std::mutex> g(s.second->lock);
                    auto &h = s.second->held;
                    if (!s.second->playing && h.size() < 1440 * 2) continue; // 30 ms cover a hiccup
                    s.second->playing = h.size() >= Step * 2;
                    if (!s.second->playing) continue;
                    for (unsigned i = 0; i < Step * 2; i++) sum[i] += h[i];
                    h.erase(h.begin(), h.begin() + Step * 2);
                }
                for (unsigned i = 0; i < Step * 2; i++) out[i] = int16_t(std::clamp(sum[i], -32768, 32767));
                f(out.data(), Step);
            }
            sources.clear();
            if (SUCCEEDED(com)) CoUninitialize();
        });
        return true;
    }
};
#endif

struct ScreenSound::State {
#ifdef _WIN32
    Programs programs;
    Quiet others;
#endif
    OpusEncoder *encoder = nullptr;
    OpusDecoder *decoder = nullptr;
    std::mutex in, out;
    std::function<void(const uint8_t *, int)> packet;
    int16_t piece[Samples * 2];
    unsigned have = 0;
    int quiet = 0;
    // a ring of a second: starts to play with `want` inside, never holds much more
    std::vector<int16_t> ring = std::vector<int16_t>(size_t(Rate) * 2);
    size_t head = 0, held = 0, want = Rate * 6 / 100;
    bool playing = false;
    Stereo device;
    ~State()
    {
#ifdef _WIN32
        programs.close(), others.close();
#endif
        device.close();
        if (encoder) opus_encoder_destroy(encoder);
        if (decoder) opus_decoder_destroy(decoder);
    }
};
ScreenSound::ScreenSound() : impl(new State) {}
ScreenSound::~ScreenSound() = default;
void ScreenSound::send_to(std::function<void(const uint8_t *, int)> f)
{
    std::lock_guard<std::mutex> guard(impl->in);
    impl->packet = std::move(f), impl->have = 0;
}
void ScreenSound::feed(const int16_t *pcm, unsigned frames)
{
    auto &s = *impl;
    std::lock_guard<std::mutex> guard(s.in);
    if (!s.packet) return;
    if (!s.encoder) {
        int err;
        s.encoder = opus_encoder_create(Rate, 2, OPUS_APPLICATION_AUDIO, &err);
        if (!s.encoder) return;
        opus_encoder_ctl(s.encoder, OPUS_SET_BITRATE(128000)), opus_encoder_ctl(s.encoder, OPUS_SET_COMPLEXITY(5));
    }
    while (frames) {
        unsigned n = std::min(Samples - s.have, frames);
        std::copy_n(pcm, n * 2, s.piece + s.have * 2);
        pcm += n * 2, frames -= n, s.have += n;
        if (s.have != Samples) break;
        s.have = 0;
        bool silent = std::all_of(s.piece, s.piece + Samples * 2, [](int16_t v) { return v > -4 && v < 4; });
        s.quiet = silent ? std::min(s.quiet + 1, 1000) : 0;
        if (s.quiet > 25) continue; // half a second of nothing says it all
        unsigned char o[Most];
        int size = opus_encode(s.encoder, s.piece, Samples, o, Most);
        if (size > 0) s.packet(o, size);
    }
}
bool ScreenSound::listen(unsigned long program, bool all_but)
{
    impl->device.work = [this](int16_t *, const int16_t *in, unsigned n) { if (in) raw ? raw(in, n) : feed(in, n); };
#ifdef _WIN32
    // Windows before version 2004 only knows how to listen to everything
    return impl->programs.listen(DWORD(program), all_but, [this](const int16_t *in, unsigned n) { raw ? raw(in, n) : feed(in, n); }) ||
           (all_but && impl->device.open(ma_device_type_loopback, {}));
#else
    (void)program, (void)all_but;
    return impl->device.open(ma_device_type_capture, "@DEFAULT_MONITOR@");
#endif
}
bool ScreenSound::listen_quiet()
{
#ifdef _WIN32
    return impl->others.listen([this](const int16_t *in, unsigned n) { raw ? raw(in, n) : feed(in, n); });
#else
    return false; // PipeWire does it, in capture_linux.cpp
#endif
}
bool ScreenSound::play(const std::string &device)
{
    impl->device.work = [this](int16_t *out, const int16_t *, unsigned n) { fill(out, n); };
    return impl->device.open(ma_device_type_playback, device) || (!device.empty() && impl->device.open(ma_device_type_playback, {}));
}
void ScreenSound::receive(const uint8_t *data, int n)
{
    auto &s = *impl;
    int err;
    int16_t pcm[Samples * 2];
    if (n < 1 || n > Most || opus_packet_get_nb_samples(data, n, Rate) != Samples) return;
    if (!s.decoder && !(s.decoder = opus_decoder_create(Rate, 2, &err))) return;
    if (opus_decode(s.decoder, data, n, pcm, Samples, 0) != Samples) return;
    std::lock_guard<std::mutex> guard(s.out);
    const size_t all = s.ring.size() / 2;
    if (s.held + Samples > s.want + Rate / 5) { // late sound is worse than a small jump
        size_t drop = s.held + Samples - s.want;
        drop = std::min(drop, s.held);
        s.head = (s.head + drop) % all, s.held -= drop;
    }
    for (size_t i = 0, to = (s.head + s.held) % all; i < Samples; i++, to = (to + 1) % all) s.ring[to * 2] = pcm[i * 2], s.ring[to * 2 + 1] = pcm[i * 2 + 1];
    s.held += Samples;
}
void ScreenSound::fill(int16_t *pcm, unsigned frames)
{
    auto &s = *impl;
    std::lock_guard<std::mutex> guard(s.out);
    const size_t all = s.ring.size() / 2;
    int gain = volume;
    if (!s.playing && s.held >= s.want) s.playing = true;
    for (unsigned i = 0; i < frames; i++, pcm += 2) {
        if (!s.playing || !s.held) {
            // it ran out: next time wait for a little more
            if (s.playing) s.playing = false, s.want = std::min<size_t>(s.want + Rate / 50, Rate * 16 / 100);
            pcm[0] = pcm[1] = 0;
            continue;
        }
        pcm[0] = int16_t(s.ring[s.head * 2] * gain / 100), pcm[1] = int16_t(s.ring[s.head * 2 + 1] * gain / 100);
        s.head = (s.head + 1) % all, s.held--;
    }
}

struct MediaSound::State {
    mutable std::mutex lock;
    std::vector<int16_t> ring = std::vector<int16_t>(size_t(Room) * 2);
    size_t head = 0, held = 0;
    int64_t count = 0;       // samples given to the device
    unsigned last = 0;       // of those, how many the last time
    std::chrono::steady_clock::time_point when;
    bool goes = false;
    int gain = 0;            // follows the volume without a click
    int64_t late = 0;        // microseconds from here to the ears
    Stereo device;
    ~State() { device.close(); }
};
MediaSound::MediaSound() : impl(new State) {}
MediaSound::~MediaSound() = default;
bool MediaSound::play(const std::string &device)
{
    impl->device.work = [this](int16_t *out, const int16_t *, unsigned n) { fill(out, n); };
    if (!impl->device.open(ma_device_type_playback, device) && (device.empty() || !impl->device.open(ma_device_type_playback, {}))) return false;
    const auto &p = impl->device.device.playback;
    std::lock_guard<std::mutex> guard(impl->lock);
    impl->late = std::min<int64_t>(200000, int64_t(p.internalPeriodSizeInFrames) * p.internalPeriods * 1000000 / std::max<int64_t>(1, p.internalSampleRate));
    return true;
}
void MediaSound::on(bool goes)
{
    std::lock_guard<std::mutex> guard(impl->lock);
    impl->goes = goes;
}
unsigned MediaSound::room() const
{
    std::lock_guard<std::mutex> guard(impl->lock);
    return unsigned(Room - impl->held);
}
unsigned MediaSound::held() const
{
    std::lock_guard<std::mutex> guard(impl->lock);
    return unsigned(impl->held);
}
void MediaSound::put(const int16_t *pcm, unsigned frames)
{
    auto &s = *impl;
    std::lock_guard<std::mutex> guard(s.lock);
    frames = unsigned(std::min<size_t>(frames, Room - s.held));
    for (size_t i = 0, to = (s.head + s.held) % Room; i < frames; i++, to = (to + 1) % Room) s.ring[to * 2] = pcm[i * 2], s.ring[to * 2 + 1] = pcm[i * 2 + 1];
    s.held += frames;
}
void MediaSound::empty()
{
    std::lock_guard<std::mutex> guard(impl->lock);
    impl->head = impl->held = 0, impl->count = 0, impl->last = 0;
}
int64_t MediaSound::heard() const
{
    auto &s = *impl;
    std::lock_guard<std::mutex> guard(s.lock);
    // between two calls of the device the time goes on too
    int64_t since = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - s.when).count(), piece = int64_t(s.last) * 1000000 / Rate;
    return std::max<int64_t>(0, (s.count - s.last) * 1000000 / Rate + (s.last ? std::min(since, piece) : 0) - s.late);
}
void MediaSound::fill(int16_t *pcm, unsigned frames)
{
    auto &s = *impl;
    std::lock_guard<std::mutex> guard(s.lock);
    unsigned n = s.goes ? unsigned(std::min<size_t>(frames, s.held)) : 0;
    int to = volume * 256 / 100;
    if (n < frames && s.goes) dry++;
    for (unsigned i = 0; i < n; i++, pcm += 2) {
        s.gain += s.gain < to ? 1 : s.gain > to ? -1 : 0;
        pcm[0] = int16_t(s.ring[s.head * 2] * s.gain / 256), pcm[1] = int16_t(s.ring[s.head * 2 + 1] * s.gain / 256);
        s.head = (s.head + 1) % Room, s.held--;
    }
    std::fill_n(pcm, (frames - n) * 2, int16_t(0));
    if (n) s.count += n, s.last = n, s.when = std::chrono::steady_clock::now();
    else s.gain = 0;
}
