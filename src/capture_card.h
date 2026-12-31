/* SPDX-License-Identifier: GPL-3.0-or-later */

// The pictures of the desktop straight from the graphics card, as OBS takes
// them: PipeWire hands over the buffer and not its points. It spares GNOME from
// painting everything a second time and reading it back, a second time that
// also comes out wrong for windows that some extension bends. It is only asked
// for in GNOME, where it was tried, with elo-card there to look into them; any
// other desktop, and a card that cannot, go on in plain memory.
// Included by capture_linux.cpp.
#include "card_picture.h"
#include "screen_codec.h"
#include <mutex>
#include <set>

// The buffers that are out, and their way back: the encoder gives them back in
// its own thread, and only the one of PipeWire may touch the stream.
class CardBuffers : public std::enable_shared_from_this<CardBuffers> {
    std::mutex lock;
    pw_loop *loop = nullptr; // none: the stream is gone
    spa_source *wake = nullptr;
    std::set<pw_buffer *> out;
    std::vector<pw_buffer *> back;
    bool no = false;
    void ring() { if (loop) pw_loop_signal_event(loop, wake); }
public:
    std::function<void(pw_buffer *)> queue; // both in the thread of PipeWire
    std::function<void()> refused;
    void begin(pw_loop *l) { loop = l, wake = pw_loop_add_event(l, [](void *d, uint64_t) { static_cast<CardBuffers *>(d)->work(); }, this); }
    void end() // with the loop stopped, or locked
    {
        std::lock_guard<std::mutex> g(lock);
        if (loop && wake) pw_loop_destroy_source(loop, wake);
        loop = nullptr, wake = nullptr, out.clear(), back.clear();
    }
    void gone(pw_buffer *b) { std::lock_guard<std::mutex> g(lock); out.erase(b), back.erase(std::remove(back.begin(), back.end(), b), back.end()); }
    std::shared_ptr<CardPicture> picture(pw_buffer *b)
    {
        auto p = std::make_shared<CardPicture>();
        const spa_data &d = b->buffer->datas[0];
        if ((p->fd = fcntl(int(d.fd), F_DUPFD_CLOEXEC, 5)) < 0) return {};
        { std::lock_guard<std::mutex> g(lock); out.insert(b); }
        p->offset = int(d.chunk->offset), p->row = d.chunk->stride;
        p->back = [me = shared_from_this(), b] { std::lock_guard<std::mutex> g(me->lock); if (me->out.erase(b)) me->back.push_back(b), me->ring(); };
        p->refuse = [me = shared_from_this()] { std::lock_guard<std::mutex> g(me->lock); if (!me->no) me->no = true, me->ring(); };
        return p;
    }
private:
    void work()
    {
        std::vector<pw_buffer *> these;
        bool never;
        { std::lock_guard<std::mutex> g(lock); these.swap(back), never = no; }
        for (pw_buffer *b : these) if (queue) queue(b);
        if (never && refused) std::exchange(refused, nullptr)();
    }
};
static bool card_pictures() { return (qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("GNOME") || qEnvironmentVariableIsSet("CARD_PRETEND")) && QSettings("elo", "elo").value("screen/card", true).toBool() && ScreenEncoder::possible(); }
// What it asks for. As many a second as the screen has: when fewer are asked
// for, GNOME paints those that it left for later in the other way, which is the
// one to be avoided. The encoder takes only the newest.
static const spa_pod *card_offer(spa_pod_builder &pod)
{
    spa_fraction any = SPA_FRACTION(0, 1), fast = SPA_FRACTION(360, 1), slow = SPA_FRACTION(1, 1);
    spa_pod_frame f;
    spa_pod_builder_push_object(&pod, &f, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat);
    spa_pod_builder_add(&pod, SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video), SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
        SPA_FORMAT_VIDEO_format, SPA_POD_CHOICE_ENUM_Id(5, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_RGBx, SPA_VIDEO_FORMAT_RGBA), 0);
    spa_pod_builder_prop(&pod, SPA_FORMAT_VIDEO_modifier, SPA_POD_PROP_FLAG_MANDATORY);
    spa_pod_builder_long(&pod, 0 /* DRM_FORMAT_MOD_LINEAR */);
    spa_pod_builder_add(&pod, SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&any), SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_CHOICE_RANGE_Fraction(&fast, &slow, &fast), 0);
    return static_cast<const spa_pod *>(spa_pod_builder_pop(&pod, &f));
}
