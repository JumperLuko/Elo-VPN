// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "audio.h"
#include <string>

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
