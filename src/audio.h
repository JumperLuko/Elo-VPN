#pragma once
#include "elo.h"
#include <atomic>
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
    void receive(const Packet &p);
    void microphone(bool on);
    std::atomic<int> volume{100};
    // The device callbacks, also used in the tests with virtual samples.
    void capture(const int16_t *pcm, unsigned count);
    void play(int16_t *pcm, unsigned count);
private:
    struct State;
    std::unique_ptr<State> impl;
};
