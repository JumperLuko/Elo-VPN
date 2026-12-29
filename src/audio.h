/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#pragma once
#include "elo.h"
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Only the window owning an accepted call constructs this. Independent
// capture and playback clocks. All device handles die with the call.
class VoiceAudio {
public:
    struct Device { std::string id, name; };
    struct Packet {
        uint32_t seq = 0;
        int size = 0;
        unsigned char data[VOICE_MAX]{};
    };
    enum { Rate = 16000, Samples = 320 };
    VoiceAudio();
    ~VoiceAudio();
    std::vector<Device> devices(bool input);
    bool start(bool input, const std::string &id);
    bool running(bool input) const;
    bool read(Packet &p);
    // who: in a call with several people, whose voice this is
    void receive(const Packet &p, uint32_t who = 0);
    void forget(uint32_t who);      // left the call
    bool speaking(uint32_t who) const; // heard in the last moments
    bool speaking() const;          // the microphone here
    void microphone(bool on);
    void quiet(bool on);            // takes out the noise of the room; nothing runs while it is off
    void through(std::function<void(int16_t *)> f); // each 20 ms of the microphone, before anybody hears it
    std::atomic<int> volume{100};
    // The device callbacks, also used in the tests with virtual samples.
    void capture(const int16_t *pcm, unsigned count);
    void play(int16_t *pcm, unsigned count);
private:
    struct State;
    std::unique_ptr<State> impl;
};

// A voice message: the voice as a call hears it, written as an Ogg Opus file in
// memory. It goes to nobody while it is made, so the encoder may take its time:
// pieces of 60 ms and its best effort. About 150 kB for each minute.
class VoiceNote {
public:
    enum { Longest = 300 };          // seconds
    VoiceNote();
    ~VoiceNote();
    void add(const int16_t *pcm);    // 20 ms, VoiceAudio::Samples; what is too much is left out
    double seconds() const;
    int level() const;               // how loud the last piece was, 0 to 100
    static int loudness(const int16_t *pcm, unsigned n); // the same, of any
    std::string file();              // the whole file; nothing comes after it. Empty when there is nothing
private:
    struct State;
    std::unique_ptr<State> impl;
};

// The sounds of Elo: recordings of real instruments that travel inside the
// program (assets/sounds). One plays until it ends, or again and again.
class Chime {
public:
    enum What { Message, Calling, Ringing, Joined, Online };
    Chime();
    ~Chime();
    bool start(What w, bool again, const std::string &device = {});
    bool over() const;
    static std::vector<int16_t> samples(What w); // 48 kHz, two channels
private:
    struct State;
    std::unique_ptr<State> impl;
};

// What the programs of who shares a screen play, for who watches it: 48 kHz,
// two channels, Opus. It arrives in order and nothing is lost, so the one who
// listens only keeps enough to cover a hiccup of the connection.
class ScreenSound {
public:
    enum { Rate = 48000, Samples = 960, Most = 1200 };
    ScreenSound();
    ~ScreenSound();
    // who shares: one packet for every 20 ms that are not silent. Once this
    // returns, the one from before is no longer in use.
    void send_to(std::function<void(const uint8_t *, int)> f);
    std::function<void(const int16_t *, unsigned)> raw; // instead of packets, what listen() hears
    void feed(const int16_t *pcm, unsigned frames);
    // On Windows what the programs play. who: "*" all but Elo, "!talk" also
    // without the talk apps, else one program, by the key that players() gives.
    // tree: only that process, and what it starts. Again while it listens: from
    // now on those. False when this Windows cannot. On Linux what the output of
    // the system plays, for when PipeWire does not do the sound.
    bool listen(const std::string &who = "*", unsigned long tree = 0);
    struct Player { std::string key, name; };
    static std::vector<Player> players(); // Windows: who plays something, or did
    static unsigned long owner(void *window); // Windows: the program of a window
    // who watches
    bool play(const std::string &device);
    void receive(const uint8_t *data, int n);
    std::atomic<int> volume{100};
    void fill(int16_t *pcm, unsigned frames); // the callback of the device
private:
    struct State;
    std::unique_ptr<State> impl;
};

// The sound of a video or a song in the chat. The picture follows it: how much
// was heard says what time it is.
class MediaSound {
public:
    enum { Rate = 48000, Room = Rate * 6 / 10 };
    MediaSound();
    ~MediaSound();
    bool play(const std::string &device); // opens the output, silent until on(true)
    void on(bool goes);
    unsigned room() const;                // how many samples still fit
    unsigned held() const;                // how many wait to be heard
    void put(const int16_t *pcm, unsigned frames);
    void empty();                         // forgets what waits, and starts to count again
    int64_t heard() const;                // microseconds since then
    std::atomic<int> volume{100};
    std::atomic<int> dry{0};              // how often the device asked for more than there was
    void fill(int16_t *pcm, unsigned frames); // the callback of the device
private:
    struct State;
    std::unique_ptr<State> impl;
};
