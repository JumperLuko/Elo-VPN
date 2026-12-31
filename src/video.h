/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

// The picture of a shared screen, as VP9. Both ends carry the same codec, so
// nothing depends on what the system has. Made for real time: no frame waits
// for the next one, and there is one full picture only at the start and after
// a change of size, since the connection loses nothing.
struct Picture {
    const uint8_t *data = nullptr; // rows from top to bottom, 4 bytes for each point
    int w = 0, h = 0, stride = 0;
    bool rgb = false;              // red first in memory; otherwise blue first
    const struct CardPicture *card = nullptr; // it is on the graphics card and data is null: see card_picture.h
};
class VideoEncoder {
public:
    VideoEncoder();
    ~VideoEncoder();
    // the picture goes out at most this large, always in its own shape
    void goal(int height, int fps, int kbit);
    void rate(int kbit);
    void restart();                // the next one is a full picture
    // false when it did not work; out stays empty when this frame was left out
    bool encode(const Picture &p, int64_t ms, std::vector<uint8_t> &out, bool &full);
    bool again(int64_t ms, std::vector<uint8_t> &out, bool &full); // the last picture, now better
    int width() const, height() const;
private:
    struct State;
    std::unique_ptr<State> s;
};
class VideoDecoder {
public:
    VideoDecoder();
    ~VideoDecoder();
    bool decode(const uint8_t *data, size_t n);
    int width() const, height() const; // of the last picture, 0 when there is none
    // the last picture scaled to w x h, blue first
    bool draw(uint8_t *out, int stride, int w, int h) const;
private:
    struct State;
    std::unique_ptr<State> s;
};
// the largest size inside w x h with the shape of pw x ph, even in both ways
void fit_picture(int pw, int ph, int w, int h, int &ow, int &oh);
