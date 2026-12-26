#pragma once
#include "video.h"
#include <QString>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <vector>
#include <QImage>

// Where the picture and the sound of a shared screen come from. On Linux the
// desktop itself asks the person what to show (the ScreenCast portal) and
// PipeWire brings it; on Windows Elo shows the list. The newest picture waits
// here for the encoder: one that nobody took is replaced, never queued.
class Capture {
public:
    static constexpr const char *NoTalk = "!talk";
    struct Want {
        int fps = 30;
        QString sound;       // empty: none. "*": the whole PC without Elo. NoTalk: also without the talk apps. Else one program (Linux)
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
    // called from any thread: 48 kHz, two channels
    std::function<void(const int16_t *pcm, unsigned frames)> sound;
    virtual ~Capture() = default;
    virtual void start(const Want &w) = 0;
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
    static std::vector<QString> programs();  // Linux: who is playing something now

protected:
    // rows from top to bottom; turn: quarter turns clockwise that make it upright
    void put(const uint8_t *data, int w, int h, int stride, bool rgb, int turn = 0);
    std::mutex lock;
    std::condition_variable news;
    Frame newest;
    bool fresh = false;
};
