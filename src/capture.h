/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#pragma once
#include "video.h"
#include <QString>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <vector>
#include <QImage>

// Where the picture of a shared screen comes from. On Linux the desktop itself
// asks the person what to show (the ScreenCast portal) and PipeWire brings it;
// on Windows Elo shows the list. The newest picture waits here for the encoder:
// one that nobody took is replaced, never queued.
class Capture {
public:
    struct Want {
        int fps = 30;
        QString sound;       // what Hearing gets
        quintptr target = 0; // Windows: the monitor or the window
        bool window = false;
    };
    struct Frame {
        std::vector<uint8_t> data;
        Picture p;
    };
    // called in the thread of the interface
    std::function<void(bool window)> ready;
    std::function<void(QString why)> failed; // no text: the person changed their mind
    std::function<void()> over;              // the window closed, or the desktop stopped it
    virtual ~Capture() = default;
    virtual void start(const Want &w) = 0;
    virtual void speed(int fps) = 0;         // from now on
    bool take(Frame &f, int ms)
    {
        std::unique_lock<std::mutex> l(lock);
        if (!news.wait_for(l, std::chrono::milliseconds(ms), [this] { return fresh; })) return false;
        fresh = false, std::swap(f, newest);
        // some systems bring a still screen again and again: that is no news
        const Picture &a = f.p, &b = newest.p;
        return a.w != b.w || a.h != b.h || a.rgb != b.rgb || f.data != newest.data;
    }
    static Capture *make();
    static bool possible(QString *why); // whether this PC can share at all

    struct Target { quintptr id; bool window; QString name; QImage picture; };
    static std::vector<Target> targets();    // Windows

protected:
    // rows from top to bottom; turn: quarter turns clockwise that make it upright
    void put(const uint8_t *data, int w, int h, int stride, bool rgb, int turn = 0);
    std::mutex lock;
    std::condition_variable news;
    Frame newest;
    bool fresh = false;
};

// Its sound, which does not depend on the picture: each one can change while the
// other goes on.
class Hearing {
public:
    // what: empty: nothing. All: the whole PC without Elo. NoTalk: also without
    // the talk apps. Window: on Windows, the program of that window. Else one
    // program, by the key that programs() gives.
    static constexpr const char *All = "*", *NoTalk = "!talk", *Window = "!window";
    std::function<void(const int16_t *pcm, unsigned frames)> out; // called from any thread: 48 kHz, two channels
    virtual ~Hearing() = default;
    // again, to change it. False, and why, when this PC cannot: then it stays as it was
    virtual bool hear(const QString &what, quintptr window, QString *why) = 0;
    static Hearing *make();
    struct Program { QString key, name; };
    static std::vector<Program> programs(); // who plays something now
};
