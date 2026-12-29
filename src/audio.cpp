// Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
// SPDX-License-Identifier: GPL-3.0-or-later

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
#include "sound_win.h"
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
    std::function<void(int16_t *)> through;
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
void VoiceAudio::through(std::function<void(int16_t *)> f)
{
    std::lock_guard<std::mutex> guard(impl->in);
    impl->through.swap(f);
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
        if (s.through) s.through(s.input);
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

// Ogg, RFC 3533, with Opus inside, RFC 7845. The time in it counts at 48 kHz.
struct VoiceNote::State {
    static constexpr int Pieces = 3, Whole = VoiceAudio::Samples * Pieces, Page = 16; // 60 ms, and about a second for each page
    mutable std::mutex lock;
    OpusEncoder *encoder = nullptr;
    std::string out, body, sizes;   // the file, and the page that is being filled
    int16_t pcm[Whole]{};
    int held = 0, before = 0, packets = 0, loud = 0;
    uint32_t page = 0, serial = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
    int64_t samples = 0, encoded = 0;
    bool over = false;
    static void number(std::string &s, uint64_t v, int n) { for (; n; n--, v >>= 8) s += char(v); }
    void flush(int64_t at, int kind) // kind: 0, 2 the first page, 4 the last one
    {
        std::string h("OggS\0", 5);
        h += char(kind), number(h, uint64_t(at), 8), number(h, serial, 4), number(h, page++, 4), number(h, 0, 4);
        h += char(sizes.size()), h += sizes, h += body;
        uint32_t crc = 0;
        for (char c : h) {
            crc ^= uint32_t(uint8_t(c)) << 24;
            for (int i = 0; i < 8; i++) crc = crc << 1 ^ (crc >> 31 ? 0x04c11db7 : 0);
        }
        for (int i = 0; i < 4; i++) h[size_t(22 + i)] = char(crc >> i * 8);
        out += h, body.clear(), sizes.clear(), packets = 0;
    }
    void packet(const void *p, int n)
    {
        for (int k = n; ; k -= 255) if (sizes += char(std::min(k, 255)); k < 255) break;
        body.append(static_cast<const char *>(p), size_t(n)), packets++;
    }
    void encode()
    {
        uint8_t b[1500];
        if (packets == Page) flush(encoded * 3, 0);
        int n = opus_encode(encoder, pcm, Whole, b, sizeof b);
        if (n > 0) packet(b, n), encoded += Whole;
        held = 0;
    }
};
VoiceNote::VoiceNote() : impl(new State)
{
    auto &s = *impl;
    int err = 0, ahead = 0;
    if (!(s.encoder = opus_encoder_create(VoiceAudio::Rate, 1, OPUS_APPLICATION_VOIP, &err))) return;
    opus_encoder_ctl(s.encoder, OPUS_SET_BITRATE(24000)), opus_encoder_ctl(s.encoder, OPUS_SET_COMPLEXITY(10));
    opus_encoder_ctl(s.encoder, OPUS_GET_LOOKAHEAD(&ahead));
    s.before = ahead;
    std::string head("OpusHead\1\1", 10), tags("OpusTags");
    State::number(head, uint64_t(ahead) * 3, 2), State::number(head, VoiceAudio::Rate, 4), State::number(head, 0, 3);
    State::number(tags, 3, 4), tags += "Elo", State::number(tags, 0, 4);
    s.packet(head.data(), int(head.size())), s.flush(0, 2);
    s.packet(tags.data(), int(tags.size())), s.flush(0, 0);
}
VoiceNote::~VoiceNote() { if (impl->encoder) opus_encoder_destroy(impl->encoder); }
void VoiceNote::add(const int16_t *pcm)
{
    auto &s = *impl;
    std::lock_guard<std::mutex> guard(s.lock);
    if (s.over || !s.encoder || s.samples >= int64_t(Longest) * VoiceAudio::Rate) return;
    s.loud = loudness(pcm, VoiceAudio::Samples);
    std::copy_n(pcm, int(VoiceAudio::Samples), s.pcm + s.held);
    s.held += VoiceAudio::Samples, s.samples += VoiceAudio::Samples;
    if (s.held == State::Whole) s.encode();
}
int VoiceNote::loudness(const int16_t *pcm, unsigned n)
{
    int64_t e = 0;
    for (unsigned i = 0; i < n; i++) e += int32_t(pcm[i]) * pcm[i];
    double db = 10 * std::log10(double(e) / std::max(1u, n) / (32768. * 32768) + 1e-9); // -55 dB is a quiet room
    return int(std::clamp((db + 55) * 2.2, 0., 100.));
}
double VoiceNote::seconds() const
{
    std::lock_guard<std::mutex> guard(impl->lock);
    return double(impl->samples) / VoiceAudio::Rate;
}
int VoiceNote::level() const
{
    std::lock_guard<std::mutex> guard(impl->lock);
    return impl->loud;
}
std::string VoiceNote::file()
{
    auto &s = *impl;
    std::lock_guard<std::mutex> guard(s.lock);
    if (!s.over && s.encoder && s.samples) { // the encoder is a little behind: silence brings out what it still has
        while (s.encoded < s.samples + s.before) std::fill(s.pcm + s.held, s.pcm + State::Whole, int16_t(0)), s.encode();
        s.flush((s.samples + s.before) * 3, 4);
    }
    s.over = true;
    return s.samples ? s.out : std::string();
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
struct ScreenSound::State {
#ifdef _WIN32
    programs::Mixer mixer;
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
        mixer.close();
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
bool ScreenSound::listen(const std::string &who, unsigned long tree)
{
    auto heard = [this](const int16_t *in, unsigned n) { raw ? raw(in, n) : feed(in, n); };
#ifdef _WIN32
    if (impl->mixer.listen(who, tree, heard)) return true;
    // Windows before version 2004 only knows how to listen to everything
    if (who != "*" || tree) return false;
    const auto kind = ma_device_type_loopback;
    const char *const from = "";
#else
    (void)who, (void)tree;
    const auto kind = ma_device_type_capture;
    const char *const from = "@DEFAULT_MONITOR@";
#endif
    impl->device.close();
    impl->device.work = [heard](int16_t *, const int16_t *in, unsigned n) { if (in) heard(in, n); };
    return impl->device.open(kind, from);
}
std::vector<ScreenSound::Player> ScreenSound::players()
{
    std::vector<Player> l;
#ifdef _WIN32
    for (auto &p : programs::players()) l.push_back({p.key, p.name});
#endif
    return l;
}
#ifdef _WIN32
unsigned long ScreenSound::owner(void *window) { return programs::owner(static_cast<HWND>(window)); }
#endif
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
