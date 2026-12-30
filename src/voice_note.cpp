// SPDX-License-Identifier: GPL-3.0-or-later
#include "voice_note.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#ifdef _WIN32
#include <opus.h>
#else
#include <opus/opus.h>
#endif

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
