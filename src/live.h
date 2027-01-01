/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The screen that a friend shows, one picture after the other: opened by the
 * processor in enlace-media, or by the graphics card in enlace-card. What comes in is
 * from another PC: whoever includes this gave up its files and the network
 * before. Needs take() and give(). */
#include "card.h"
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libavutil/opt.h>
#include <string.h>
static AVCodecContext *live_c;
static AVFrame *live_f, *live_to;
static AVPacket *live_p;
static uint32_t live_codec;

static enum AVPixelFormat live_on_card(AVCodecContext *c, const enum AVPixelFormat *f)
{
    (void)c;
    for (; *f != AV_PIX_FMT_NONE; f++) if (*f == AV_PIX_FMT_VAAPI) return *f;
    return AV_PIX_FMT_NONE; /* never by the processor here: that is for enlace-media, which may do less */
}
static int live_open(uint32_t codec, AVBufferRef *card, int threads)
{
    const AVCodec *k = avcodec_find_decoder_by_name(codec == CARD_AV1 ? card ? "av1" : "libdav1d" : codec == CARD_HEVC ? "hevc" : codec == CARD_H264 ? "h264" : "");
    avcodec_free_context(&live_c), live_codec = 0;
    if (!live_f && (!(live_f = av_frame_alloc()) || !(live_to = av_frame_alloc()) || !(live_p = av_packet_alloc()))) return 0;
    if (!k || !(live_c = avcodec_alloc_context3(k))) return 0;
    live_c->flags |= AV_CODEC_FLAG_LOW_DELAY, live_c->max_pixels = CARD_POINTS;
    live_c->thread_count = threads < 2 ? 1 : threads > 8 ? 4 : threads / 2, live_c->thread_type = FF_THREAD_SLICE;
    if (card) live_c->hw_device_ctx = av_buffer_ref(card), live_c->get_format = live_on_card;
    else if (codec == CARD_AV1) av_opt_set(live_c->priv_data, "max_frame_delay", "1", 0);
    return avcodec_open2(live_c, k, 0) >= 0 && (live_codec = codec);
}
static void live_free(void *u, uint8_t *b) { (void)u, (void)b; } /* it is the memory that both see */
/* the picture goes out of the decoder, or of the card, into the memory */
static int live_put(AVFrame *f, uint8_t *to, struct card_say *s)
{
    uint32_t w = (uint32_t)f->width, h = (uint32_t)f->height, row = (w + 63) & ~63u, up = (h + 1) / 2;
    if (f->width < 16 || f->height < 16 || w > 16384 || h > 16384 || (uint64_t)row * (h + up) > CARD_POINTS / 2 * 3) return 0;
    s->w = w, s->h = h, s->row = row;
    if (f->hw_frames_ctx) {
        av_frame_unref(live_to);
        if (((AVHWFramesContext *)f->hw_frames_ctx->data)->sw_format != AV_PIX_FMT_NV12) return 0;
        live_to->format = AV_PIX_FMT_NV12, live_to->width = f->width, live_to->height = f->height, s->nv12 = 1;
        live_to->data[0] = to, live_to->data[1] = to + (size_t)row * h, live_to->linesize[0] = live_to->linesize[1] = (int)row;
        if (!(live_to->buf[0] = av_buffer_create(to, (size_t)row * (h + up), live_free, 0, 0))) return 0;
        return av_hwframe_transfer_data(live_to, f, 0) >= 0;
    }
    if (f->format != AV_PIX_FMT_YUV420P && f->format != AV_PIX_FMT_YUVJ420P) return 0;
    for (int i = 0; i < 3; i++) {
        uint32_t r = i ? row / 2 : row, n = i ? (w + 1) / 2 : w, m = i ? up : h;
        for (uint32_t y = 0; y < m; y++) memcpy(to + (size_t)y * r, f->data[i] + (ptrdiff_t)y * f->linesize[i], n);
        to += (size_t)r * m;
    }
    return 1;
}
static uint32_t live_picture(const struct card_ask *q, uint8_t *memory, struct card_say *s)
{
    int e, n = 0;
    if (!live_c || !q->size || q->size > CARD_BYTES - AV_INPUT_BUFFER_PADDING_SIZE) return 'X';
    memset(memory + q->size, 0, AV_INPUT_BUFFER_PADDING_SIZE);
    live_p->data = memory, live_p->size = (int)q->size;
    if (avcodec_send_packet(live_c, live_p) < 0) return 'X';
    while ((e = avcodec_receive_frame(live_c, live_f)) >= 0) {
        n = live_put(live_f, memory + CARD_BYTES, s), av_frame_unref(live_f);
        if (!n) return 'X';
    }
    return e != AVERROR(EAGAIN) ? 'X' : n ? 'D' : 'N';
}
/* until the window hangs up */
static int live(uint8_t *memory, AVBufferRef *card, int threads)
{
    struct card_ask q;
    while (take(&q, sizeof q)) {
        struct card_say s = {'X', q.codec, 0, 0, 0, 0, 0, 0};
        if (q.what == 'D' && (q.codec == live_codec || live_open(q.codec, card, threads))) s.what = live_picture(&q, memory, &s);
        if (!give(&s, sizeof s)) break;
    }
    return 0;
}
#ifdef LIVE_ALONE
/* enlace-media live MEMORY: with shared(), alone() and cores() of media.c */
static int live_alone(const char *memory)
{
    uint8_t *m = shared(memory, CARD_MEMORY);
#ifdef __NR_close_range
    if (atoi(memory) == 3) syscall(__NR_close_range, 4, ~0u, 0); /* nothing else came along */
#endif
    if (!m || !alone()) return 3;
    av_log_set_level(AV_LOG_QUIET);
    return live(m, 0, cores());
}
#endif
