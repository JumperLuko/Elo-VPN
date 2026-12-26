#include "audio.h"
#include <algorithm>
#include <cstring>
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

struct VoiceAudio::State {
    ma_context context{};
    ma_device mic{}, speaker{};
    bool opened = false, micOpen = false, speakerOpen = false;
    OpusEncoder *encoder;
    OpusDecoder *decoder;
    std::mutex in, out;
    bool enabled = false;
    int16_t input[Samples]{}, output[Samples]{};
    unsigned recorded = 0, played = Samples;
    uint32_t seq = 0, sent = 0, expected = 0;
    // At most four pending input frames. The output holds 60 ms before
    // playing, reorders packets and never lets old speech build up.
    Packet tx[4], rx[10];
    int prefill = -1, losses = 0;
    State()
    {
        int err;
        encoder = opus_encoder_create(Rate, 1, OPUS_APPLICATION_VOIP, &err);
        decoder = opus_decoder_create(Rate, 1, &err);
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
        if (decoder) opus_decoder_destroy(decoder);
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
    if (!s.open() || !s.encoder || !s.decoder) return false;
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
    s.recorded = 0;
    s.sent = s.seq;
    if (!on && s.encoder) opus_encoder_ctl(s.encoder, OPUS_RESET_STATE);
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
void VoiceAudio::receive(const Packet &p)
{
    if (p.size <= 0 || p.size > VOICE_MAX || opus_packet_get_nb_samples(p.data, p.size, Rate) != Samples) return;
    auto &s = *impl;
    std::lock_guard<std::mutex> guard(s.out);
    int32_t ahead = int32_t(p.seq - s.expected);
    if (s.prefill >= 0 && ahead < 0) return;
    if (s.prefill < 0 || ahead >= 10) {
        for (auto &slot : s.rx) slot.size = 0;
        s.expected = p.seq, s.prefill = 3, s.losses = 0;
    }
    s.rx[p.seq % 10] = p;
}
void VoiceAudio::play(int16_t *pcm, unsigned count)
{
    auto &s = *impl;
    while (count) {
        if (s.played == Samples) {
            Packet p;
            bool decode = false;
            {
                std::lock_guard<std::mutex> guard(s.out);
                if (s.prefill > 0) s.prefill--;
                else if (s.prefill == 0) {
                    Packet &slot = s.rx[s.expected % 10];
                    if (slot.size && slot.seq == s.expected) p = slot, slot.size = 0, s.losses = 0;
                    else if (++s.losses >= 3) s.prefill = -1;
                    s.expected++;
                    decode = s.prefill == 0;
                }
            }
            // Conceal short gaps with Opus. Longer gaps (including mute)
            // start a fresh buffer instead of playing stale frames.
            int n = decode && s.decoder ? opus_decode(s.decoder, p.size ? p.data : nullptr, p.size, s.output, Samples, 0) : 0;
            if (n != Samples) std::fill_n(s.output, Samples, 0);
            s.played = 0;
        }
        unsigned n = std::min(Samples - s.played, count);
        int gain = volume.load();
        for (unsigned i = 0; i < n; i++) pcm[i] = int16_t(s.output[s.played + i] * gain / 100);
        pcm += n, count -= n, s.played += n;
    }
}
