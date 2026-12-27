// Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "capture.h"
#include "video.h"
#include <algorithm>
#include <cstring>
#include <thread>
#include <vpx/vp8cx.h>
#include <vpx/vp8dx.h>
#include <vpx/vpx_decoder.h>
#include <vpx/vpx_encoder.h>
#include <libyuv/convert.h>
#include <libyuv/convert_argb.h>
#include <libyuv/rotate_argb.h>
#include <libyuv/scale.h>

static constexpr int Most = 8 << 20; // no frame is larger than this
static int cores() { return int(std::max(1u, std::thread::hardware_concurrency())); }

void fit_picture(int pw, int ph, int w, int h, int &ow, int &oh)
{
    ow = oh = 0;
    if (pw < 1 || ph < 1 || w < 1 || h < 1) return;
    if (int64_t(pw) * h > int64_t(ph) * w) ow = w, oh = int(int64_t(ph) * w / pw);
    else oh = h, ow = int(int64_t(pw) * h / ph);
    ow = std::max(2, ow & ~1), oh = std::max(2, oh & ~1);
}
// three planes in one block, with room for what the SIMD code reads past the end
struct Planes {
    std::vector<uint8_t> all;
    int w = 0, h = 0;
    void size(int nw, int nh) { if (nw != w || nh != h) w = nw, h = nh, all.assign(size_t(w) * h * 3 / 2 + 64, 0); }
    uint8_t *y() { return all.data(); }
    uint8_t *u() { return y() + size_t(w) * h; }
    uint8_t *v() { return u() + size_t(w) * h / 4; }
};

struct VideoEncoder::State {
    vpx_codec_ctx_t codec{};
    vpx_codec_enc_cfg_t cfg{};
    bool open = false, full = true;
    int height = 1080, fps = 30, kbit = 4000;
    int64_t last = -1;
    Planes whole, small; // as it came, and as it goes
    ~State() { close(); }
    void close() { if (open) vpx_codec_destroy(&codec), open = false; }
    bool start()
    {
        close();
        if (vpx_codec_enc_config_default(vpx_codec_vp9_cx(), &cfg, 0)) return false;
        cfg.g_w = unsigned(small.w), cfg.g_h = unsigned(small.h);
        cfg.g_timebase = {1, 1000};
        cfg.g_lag_in_frames = 0, cfg.g_error_resilient = 0, cfg.g_pass = VPX_RC_ONE_PASS;
        // a large or fast picture may use more of the processor: at 120 fps there are 8 ms for each one
        const bool heavy = int64_t(small.w) * small.h * fps > 100000000;
        cfg.g_threads = unsigned(std::clamp(cores() / 2, 1, heavy ? 8 : 4));
        cfg.rc_end_usage = VPX_CBR, cfg.rc_target_bitrate = unsigned(kbit);
        cfg.rc_min_quantizer = 2, cfg.rc_max_quantizer = 54;
        cfg.rc_undershoot_pct = 50, cfg.rc_overshoot_pct = 50;
        cfg.rc_buf_initial_sz = 400, cfg.rc_buf_optimal_sz = 500, cfg.rc_buf_sz = 800;
        cfg.rc_dropframe_thresh = 0, cfg.rc_resize_allowed = 0;
        cfg.kf_mode = VPX_KF_DISABLED;
        if (vpx_codec_enc_init(&codec, vpx_codec_vp9_cx(), &cfg, 0)) return false;
        open = full = true;
        int tiles = small.w >= 2500 && cfg.g_threads > 4 ? 3 : small.w >= 1900 ? 2 : small.w >= 900 ? 1 : 0;
        vpx_codec_control(&codec, VP8E_SET_CPUUSED, 9);
        vpx_codec_control(&codec, VP9E_SET_ROW_MT, 1);
        vpx_codec_control(&codec, VP9E_SET_TILE_COLUMNS, tiles);
        vpx_codec_control(&codec, VP9E_SET_FRAME_PARALLEL_DECODING, 0);
        vpx_codec_control(&codec, VP9E_SET_AQ_MODE, 3);
        vpx_codec_control(&codec, VP8E_SET_STATIC_THRESHOLD, 1);
        vpx_codec_control(&codec, VP8E_SET_MAX_INTRA_BITRATE_PCT, 600);
        vpx_codec_control(&codec, VP9E_SET_TUNE_CONTENT, fps > 40 ? VP9E_CONTENT_DEFAULT : VP9E_CONTENT_SCREEN);
        return true;
    }
    bool go(int64_t ms, std::vector<uint8_t> &out, bool &key)
    {
        out.clear(), key = false;
        if (!open && !start()) return false;
        vpx_image_t img{};
        vpx_img_wrap(&img, VPX_IMG_FMT_I420, unsigned(small.w), unsigned(small.h), 1, small.y());
        img.planes[0] = small.y(), img.planes[1] = small.u(), img.planes[2] = small.v();
        img.stride[0] = small.w, img.stride[1] = img.stride[2] = small.w / 2;
        if (ms <= last) ms = last + 1;
        last = ms;
        if (vpx_codec_encode(&codec, &img, ms, (unsigned long)(1000 / fps), full ? VPX_EFLAG_FORCE_KF : 0, VPX_DL_REALTIME)) return false;
        vpx_codec_iter_t it = nullptr;
        while (const vpx_codec_cx_pkt_t *p = vpx_codec_get_cx_data(&codec, &it)) if (p->kind == VPX_CODEC_CX_FRAME_PKT) {
            auto *b = static_cast<const uint8_t *>(p->data.frame.buf);
            out.insert(out.end(), b, b + p->data.frame.sz);
            key = key || (p->data.frame.flags & VPX_FRAME_IS_KEY);
        }
        if (!out.empty()) full = false;
        return true;
    }
};
VideoEncoder::VideoEncoder() : s(new State) {}
VideoEncoder::~VideoEncoder() = default;
void VideoEncoder::goal(int height, int fps, int kbit)
{
    if (height == s->height && fps == s->fps) return rate(kbit);
    s->height = height, s->fps = fps, s->kbit = kbit, s->close();
}
void VideoEncoder::rate(int kbit)
{
    if (kbit == s->kbit) return;
    s->kbit = kbit, s->cfg.rc_target_bitrate = unsigned(kbit);
    if (s->open) vpx_codec_enc_config_set(&s->codec, &s->cfg);
}
void VideoEncoder::restart() { s->full = true; }
int VideoEncoder::width() const { return s->small.w; }
int VideoEncoder::height() const { return s->small.h; }
bool VideoEncoder::encode(const Picture &p, int64_t ms, std::vector<uint8_t> &out, bool &full)
{
    out.clear();
    int w = p.w & ~1, h = p.h & ~1, nw = w, nh = h;
    if (w < 16 || h < 16 || w > 16384 || h > 16384) return false;
    // the goal is for the short side, so that a screen on its side stays sharp
    int side = s->height, most = side * 32 / 9;
    if (std::min(w, h) > side || std::max(w, h) > most) fit_picture(w, h, w > h ? most : side, w > h ? side : most, nw, nh);
    nw = std::max(16, nw), nh = std::max(16, nh);
    if (nw != s->small.w || nh != s->small.h) s->small.size(nw, nh), s->close();
    bool scale = nw != w || nh != h;
    if (scale) s->whole.size(w, h);
    Planes &a = scale ? s->whole : s->small;
    auto *to = p.rgb ? libyuv::ABGRToI420 : libyuv::ARGBToI420;
    if (to(p.data, p.stride, a.y(), w, a.u(), w / 2, a.v(), w / 2, w, h)) return false;
    if (scale) {
        Planes &b = s->small;
        libyuv::I420Scale(a.y(), w, a.u(), w / 2, a.v(), w / 2, w, h, b.y(), nw, b.u(), nw / 2, b.v(), nw / 2, nw, nh, libyuv::kFilterBox);
    }
    return s->go(ms, out, full);
}
bool VideoEncoder::again(int64_t ms, std::vector<uint8_t> &out, bool &full)
{
    out.clear();
    return s->small.w > 0 && s->go(ms, out, full);
}

struct VideoDecoder::State {
    vpx_codec_ctx_t codec{};
    bool open = false;
    const vpx_image_t *img = nullptr; // belongs to the codec until the next frame
    mutable Planes small;
    ~State() { if (open) vpx_codec_destroy(&codec); }
};
VideoDecoder::VideoDecoder() : s(new State)
{
    vpx_codec_dec_cfg_t c{};
    c.threads = unsigned(std::clamp(cores() / 2, 1, 4));
    s->open = !vpx_codec_dec_init(&s->codec, vpx_codec_vp9_dx(), &c, 0);
    if (s->open) vpx_codec_control(&s->codec, VP9D_SET_ROW_MT, 1);
}
VideoDecoder::~VideoDecoder() = default;
int VideoDecoder::width() const { return s->img ? int(s->img->d_w) : 0; }
int VideoDecoder::height() const { return s->img ? int(s->img->d_h) : 0; }
bool VideoDecoder::decode(const uint8_t *data, size_t n)
{
    if (!s->open || !n || n > size_t(Most)) return false;
    s->img = nullptr;
    if (vpx_codec_decode(&s->codec, data, unsigned(n), nullptr, 0)) return false;
    vpx_codec_iter_t it = nullptr;
    while (const vpx_image_t *i = vpx_codec_get_frame(&s->codec, &it)) s->img = i;
    if (s->img && (s->img->fmt != VPX_IMG_FMT_I420 || s->img->bit_depth != 8)) s->img = nullptr; // Elo never sends another kind
    return s->img;
}
bool VideoDecoder::draw(uint8_t *out, int stride, int w, int h) const
{
    const vpx_image_t *i = s->img;
    if (!i || w < 2 || h < 2) return false;
    const uint8_t *y = i->planes[0], *u = i->planes[1], *v = i->planes[2];
    int sy = i->stride[0], su = i->stride[1], sv = i->stride[2];
    if (w != int(i->d_w) || h != int(i->d_h)) {
        int cw = (w + 1) / 2, ch = (h + 1) / 2;
        s->small.size(cw * 2, ch * 2);
        uint8_t *a = s->small.y(), *b = s->small.u(), *c = s->small.v();
        if (libyuv::I420Scale(y, sy, u, su, v, sv, int(i->d_w), int(i->d_h), a, cw * 2, b, cw, c, cw, w, h, w < int(i->d_w) ? libyuv::kFilterBox : libyuv::kFilterBilinear)) return false;
        y = a, u = b, v = c, sy = cw * 2, su = sv = cw;
    }
    return !libyuv::I420ToARGB(y, sy, u, su, v, sv, out, stride, w, h);
}

void Capture::put(const uint8_t *data, int w, int h, int stride, bool rgb, int turn)
{
    if (w < 16 || h < 16 || w > 16384 || h > 16384) return;
    std::lock_guard<std::mutex> guard(lock);
    int ow = turn & 1 ? h : w, oh = turn & 1 ? w : h;
    newest.data.resize(size_t(ow) * 4 * size_t(oh));
    libyuv::ARGBRotate(data, stride, newest.data.data(), ow * 4, w, h, libyuv::RotationMode(turn * 90)); // without a turn it copies
    newest.p = {newest.data.data(), ow, oh, ow * 4, rgb};
    fresh = true, news.notify_one();
}
