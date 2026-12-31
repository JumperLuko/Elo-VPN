/* SPDX-License-Identifier: GPL-3.0-or-later */
/* elo-card: the graphics card of this PC, for the screens that go between two
 * Enlaces. It compresses the one that is shown, or opens the one of a friend.
 * It is a program of its own because it brings the driver of the card in: one
 * that crashes or hangs takes only this with it, and the window goes on with
 * the processor. It runs only while a screen needs it. See card.h.
 *   elo-card send|watch MEMORY       (the number of an open handle)
 * With CARD_PRETEND, for the tests, the processor does the part of the card. */
#include "card.h"
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <libavcodec/avcodec.h>
#ifndef CARD_PRETEND
#include <libavfilter/avfilter.h>
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavutil/hwcontext_drm.h>
#include <libdrm/drm_fourcc.h>
#endif
#include <libavutil/hwcontext.h>
#include <libavutil/opt.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

/* as in media.c: the one of glibc 2.35 would shut out the systems with 2.34 */
__attribute__((visibility("hidden"))) double hypot(double x, double y) { return sqrt(x * x + y * y); }
static int take(void *p, size_t n)
{
    for (ssize_t k; n; p = (char *)p + k, n -= (size_t)k) if ((k = read(0, p, n)) <= 0) { if (k < 0 && errno == EINTR) k = 0; else return 0; }
    return 1;
}
static int give(const void *p, size_t n)
{
    for (ssize_t k; n; p = (const char *)p + k, n -= (size_t)k) if ((k = write(1, p, n)) <= 0) { if (k < 0 && errno == EINTR) k = 0; else return 0; }
    return 1;
}
#include "live.h"

/* ---- what this program may do. The driver needs its own files and the device,
 * and nothing more: Landlock leaves the system to be read and the card to be
 * used, and seccomp takes away the network and other programs. */
#ifndef __NR_landlock_create_ruleset
#define __NR_landlock_create_ruleset 444
#define __NR_landlock_add_rule 445
#define __NR_landlock_restrict_self 446
#endif
enum { MAY_RUN = 1, MAY_WRITE = 2, MAY_READ = 4, MAY_LIST = 8, MAY_CUT = 1 << 14, ALL_FILES = (1 << 15) - 1 };
static int fine(int set, const char *path, uint64_t what)
{
    struct __attribute__((packed)) { uint64_t allowed; int32_t parent; } r = {what, open(path, O_PATH | O_CLOEXEC)};
    struct stat s;
    if (r.parent < 0) return errno == ENOENT || errno == EACCES;
    if (fstat(r.parent, &s) || !S_ISDIR(s.st_mode)) r.allowed &= ~(uint64_t)MAY_LIST;
    int ok = !syscall(__NR_landlock_add_rule, set, 1, &r, 0);
    close(r.parent);
    return ok;
}
static int files(void)
{
    static const char *const sees[] = {"/usr", "/lib", "/lib64", "/etc", "/sys", "/proc", "/opt", "/nix/store", "/gnu/store", "/run/opengl-driver"};
    long v = syscall(__NR_landlock_create_ruleset, 0, 0, 1);
    if (v < 3) return 0;
    struct { uint64_t files, net, scoped; } r = {ALL_FILES, 0, v > 5 ? 3 : 0}; /* scoped: the sockets and the signals of other programs */
    int set = (int)syscall(__NR_landlock_create_ruleset, &r, v < 4 ? 8 : v < 6 ? 16 : 24, 0), ok = set >= 0;
    for (size_t i = 0; i < sizeof sees / sizeof *sees; i++) ok = ok && fine(set, sees[i], MAY_RUN | MAY_READ | MAY_LIST);
    ok = ok && fine(set, "/dev", MAY_LIST) && fine(set, "/dev/dri", MAY_READ | MAY_WRITE | MAY_LIST);
    ok = ok && fine(set, "/dev/null", MAY_READ | MAY_WRITE) && fine(set, "/dev/urandom", MAY_READ);
    ok = ok && !prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) && !syscall(__NR_landlock_restrict_self, set, 0);
    if (set >= 0) close(set);
    return ok;
}
static int calls(void)
{
#if defined __x86_64__
    const unsigned here = AUDIT_ARCH_X86_64;
#elif defined __aarch64__
    const unsigned here = AUDIT_ARCH_AARCH64;
#else
    return 0;
#endif
    static const int never[] = {
        __NR_socket, __NR_connect, __NR_bind, __NR_listen, __NR_execve, __NR_execveat, __NR_ptrace, __NR_process_vm_readv, __NR_process_vm_writev, __NR_bpf, __NR_perf_event_open,
        __NR_userfaultfd, __NR_keyctl, __NR_add_key, __NR_request_key, __NR_mount, __NR_umount2, __NR_unshare, __NR_setns, __NR_init_module, __NR_finit_module, __NR_kexec_load,
        425 /* io_uring_setup */, 426, 427, 428 /* open_tree */, 429 /* move_mount */, 430 /* fsopen */, 438 /* pidfd_getfd */
    };
    enum { N = sizeof never / sizeof *never };
    struct sock_filter f[2 * N + 8];
    unsigned short n = 0;
#define DO(...) f[n++] = (struct sock_filter)__VA_ARGS__
    DO(BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, arch)));
    DO(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, here, 1, 0));
    DO(BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS));
    DO(BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr)));
#ifdef __x86_64__
    DO(BPF_JUMP(BPF_JMP | BPF_JGE | BPF_K, 0x40000000, 0, 1)); /* the same calls by other numbers (x32) */
    DO(BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS));
#endif
    for (int i = 0; i < N; i++) { DO(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, (unsigned)never[i], 0, 1)); DO(BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EPERM)); }
    DO(BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW));
#undef DO
    struct sock_fprog p = {n, f};
    struct rlimit none = {0, 0};
    return !setrlimit(RLIMIT_CORE, &none) && !prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) && !prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &p, 0, 0);
}

/* ---- the card */
enum { CARDS = 8 };
static AVBufferRef *cards[CARDS];
#ifndef CARD_PRETEND
static AVBufferRef *used; /* the one that compresses, or the first */
#endif
static int find_cards(void) /* most have one; a notebook may have two */
{
    int n = 0;
#ifndef CARD_PRETEND
    for (int i = 0; i < CARDS; i++) {
        char p[32] = "/dev/dri/renderD128";
        p[16] = '1', p[17] = (char)('0' + (128 + i) / 10 % 10), p[18] = (char)('0' + (128 + i) % 10);
        if (!access(p, R_OK | W_OK) && av_hwdevice_ctx_create(&cards[n], AV_HWDEVICE_TYPE_VAAPI, p, 0, 0) >= 0) n++;
    }
    used = cards[0];
#else
    n = 1;
#endif
    return n;
}
static AVCodecContext *enc;
static AVFrame *sw, *hw, *now; /* now: the last picture, as the encoder takes it */
static AVPacket *pkt;
static int64_t count;
static int make(const char *name, AVBufferRef *card, const struct card_ask *q, const char *rate, int low)
{
    const AVCodec *k = avcodec_find_encoder_by_name(name);
    avcodec_free_context(&enc);
    if (!k || !(enc = avcodec_alloc_context3(k))) return 0;
    enc->width = (int)q->w, enc->height = (int)q->h, enc->time_base = (AVRational){1, (int)q->fps}, enc->framerate = (AVRational){(int)q->fps, 1};
    enc->gop_size = 36000, enc->max_b_frames = 0, enc->flags |= AV_CODEC_FLAG_LOW_DELAY; /* a full picture only when it is asked for */
    enc->bit_rate = enc->rc_max_rate = (int64_t)q->kbit * 1000, enc->rc_buffer_size = (int)(enc->bit_rate / 5 * 4), enc->rc_initial_buffer_occupancy = enc->rc_buffer_size / 2;
    enc->color_range = AVCOL_RANGE_JPEG, enc->colorspace = AVCOL_SPC_SMPTE170M; /* see shades.h */
#ifndef CARD_PRETEND
    AVBufferRef *pool = av_hwframe_ctx_alloc(card);
    if (!pool) return 0;
    AVHWFramesContext *x = (AVHWFramesContext *)pool->data;
    x->format = AV_PIX_FMT_VAAPI, x->sw_format = AV_PIX_FMT_NV12, x->width = enc->width, x->height = enc->height, x->initial_pool_size = 5;
    if (av_hwframe_ctx_init(pool) < 0) return av_buffer_unref(&pool), 0;
    enc->pix_fmt = AV_PIX_FMT_VAAPI, enc->hw_frames_ctx = pool, used = card;
    av_opt_set(enc->priv_data, "async_depth", "1", 0), av_opt_set(enc->priv_data, "rc_mode", rate, 0);
    if (low) av_opt_set(enc->priv_data, "low_power", "1", 0);
#else
    (void)card, (void)rate, (void)low;
    enc->pix_fmt = k->id == AV_CODEC_ID_H264 ? AV_PIX_FMT_NV12 : AV_PIX_FMT_YUV420P, enc->thread_count = 2;
    if (k->id == AV_CODEC_ID_AV1) av_opt_set(enc->priv_data, "usage", "realtime", 0), av_opt_set(enc->priv_data, "cpu-used", "10", 0), av_opt_set(enc->priv_data, "lag-in-frames", "0", 0), av_opt_set(enc->priv_data, "row-mt", "1", 0);
    else av_opt_set(enc->priv_data, "preset", "ultrafast", 0), av_opt_set(enc->priv_data, "tune", "zerolatency", 0), av_opt_set(enc->priv_data, "forced-idr", "1", 0);
#endif
    return avcodec_open2(enc, k, 0) >= 0;
}
static int size_fine(const struct card_ask *q) { return q->w >= 16 && q->h >= 16 && q->w <= 16384 && q->h <= 16384 && q->w % 2 == 0 && q->h % 2 == 0 && q->w * q->h <= CARD_POINTS; }
static uint32_t open_one(const struct card_ask *q, int n)
{
#ifndef CARD_PRETEND
    static const char *const names[] = {"av1_vaapi", "hevc_vaapi", "h264_vaapi"};
#else
    static const char *const names[] = {"libaom-av1", "libx265", "libx264"};
#endif
    static const char *const rates[] = {"CBR", "VBR"}; /* never a fixed quality: the picture has to follow the connection */
    count = 0;
    if (now) av_frame_unref(now);
    if (!size_fine(q) || q->fps < 1 || q->fps > 1000 || q->kbit < 1 || q->kbit > 2000000) return 0;
    for (int i = 0; i < 3; i++) if (q->codec >> i & 1)
        for (int c = 0; c < n; c++) for (int low = 0; low < 2; low++) for (int r = 0; r < 2; r++)
            if (make(names[i], cards[c], q, rates[r], low)) return 1u << i;
    avcodec_free_context(&enc);
    return 0;
}

/* ---- a picture that is on the card already: the desktop left it there. The
 * card makes it w x h, for the encoder (NV12, see shades.h) or to be read */
static int there_fine(const struct card_ask *q)
{
    return q->all_w >= 16 && q->all_h >= 16 && q->all_w <= 16384 && q->all_h <= 16384 && q->row >= q->all_w * 4 && q->row <= 1 << 18 && q->cut_w >= 16 && q->cut_h >= 16 &&
        q->x <= q->all_w && q->cut_w <= q->all_w - q->x && q->y <= q->all_h && q->cut_h <= q->all_h - q->y;
}
#ifndef CARD_PRETEND
static struct { uint32_t all_w, all_h, rgb, w, h; int nv12; AVBufferRef *card, *pool; AVFilterGraph *graph; AVFilterContext *in, *out; } way[2];
static int lay(const struct card_ask *q, int nv12) /* the way of the pictures of this kind */
{
    typeof(&way[0]) k = &way[nv12];
    if (k->graph && k->all_w == q->all_w && k->all_h == q->all_h && k->rgb == q->rgb && k->w == q->w && k->h == q->h && k->card == used) return 1;
    avfilter_graph_free(&k->graph), av_buffer_unref(&k->pool);
    k->all_w = q->all_w, k->all_h = q->all_h, k->rgb = q->rgb, k->w = q->w, k->h = q->h, k->card = used;
    if (!used || !(k->pool = av_hwframe_ctx_alloc(used))) return 0;
    AVHWFramesContext *x = (AVHWFramesContext *)k->pool->data;
    x->format = AV_PIX_FMT_VAAPI, x->sw_format = q->rgb ? AV_PIX_FMT_RGB0 : AV_PIX_FMT_BGR0, x->width = (int)q->all_w, x->height = (int)q->all_h;
    char how[160] = "", number[16];
    const char *parts[] = {"w=", 0, ":h=", 0, nv12 ? ":format=nv12:out_color_matrix=smpte170m:out_range=pc" : ":format=bgr0"};
    for (int i = 0; i < 5; i++) {
        if (!parts[i]) { uint32_t v = i == 1 ? q->w : q->h; int d = 15; number[d] = 0; do number[--d] = (char)('0' + v % 10); while (v /= 10); strcat(how, number + d); }
        else strcat(how, parts[i]);
    }
    AVBufferSrcParameters *p = av_buffersrc_parameters_alloc();
    AVFilterContext *scale = 0;
    int ok = p && av_hwframe_ctx_init(k->pool) >= 0 && (k->graph = avfilter_graph_alloc()) && (k->in = avfilter_graph_alloc_filter(k->graph, avfilter_get_by_name("buffer"), "in"));
    if (ok) p->format = AV_PIX_FMT_VAAPI, p->width = (int)q->all_w, p->height = (int)q->all_h, p->time_base = (AVRational){1, 1000}, p->hw_frames_ctx = k->pool, p->color_range = AVCOL_RANGE_JPEG, ok = av_buffersrc_parameters_set(k->in, p) >= 0 && avfilter_init_str(k->in, 0) >= 0;
    av_free(p);
    ok = ok && avfilter_graph_create_filter(&scale, avfilter_get_by_name("scale_vaapi"), "scale", how, 0, k->graph) >= 0 && avfilter_graph_create_filter(&k->out, avfilter_get_by_name("buffersink"), "out", 0, 0, k->graph) >= 0;
    ok = ok && avfilter_link(k->in, 0, scale, 0) >= 0 && avfilter_link(scale, 0, k->out, 0) >= 0 && avfilter_graph_config(k->graph, 0) >= 0;
    if (!ok) avfilter_graph_free(&k->graph);
    return ok;
}
static int turn_into(int nv12, AVFrame *in, AVFrame *to) { return av_frame_unref(to), av_buffersrc_add_frame_flags(way[nv12].in, in, AV_BUFFERSRC_FLAG_PUSH) >= 0 && av_buffersink_get_frame(way[nv12].out, to) >= 0; }
/* Once: does this card make of a colour what shades.h means? A driver that
 * takes no notice of how it is asked would only be seen by the friends */
static int true_shades(void)
{
    static AVBufferRef *asked;
    static int fine;
    static const uint8_t of[8][3] = {{0, 0, 0}, {255, 255, 255}, {128, 128, 128}, {251, 250, 250}, {255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {40, 120, 200}}; /* blue first */
    if (asked == used) return fine;
    asked = used, fine = 0;
    const struct card_ask q = {.w = 256, .h = 256, .all_w = 256, .all_h = 256};
    AVFrame *a = av_frame_alloc(), *in = av_frame_alloc(), *out = av_frame_alloc(), *b = av_frame_alloc();
    if (a && in && out && b && lay(&q, 1)) {
        a->format = AV_PIX_FMT_BGR0, b->format = AV_PIX_FMT_NV12, a->width = a->height = b->width = b->height = 256;
        fine = av_frame_get_buffer(a, 0) >= 0 && av_frame_get_buffer(b, 0) >= 0;
        for (int y = 0; fine && y < 256; y++) for (int x = 0; x < 256; x++) memcpy(a->data[0] + y * a->linesize[0] + x * 4, of[y / 128 * 4 + x / 64], 3), a->data[0][y * a->linesize[0] + x * 4 + 3] = 255;
        fine = fine && av_hwframe_get_buffer(way[1].pool, in, 0) >= 0 && av_hwframe_transfer_data(in, a, 0) >= 0;
        in->pts = 0, in->color_range = AVCOL_RANGE_JPEG;
        fine = fine && turn_into(1, in, out) && av_hwframe_transfer_data(b, out, 0) >= 0;
        for (int i = 0; fine && i < 8; i++) {
            const int x = i % 4 * 64 + 32, y = i / 4 * 128 + 64, B = of[i][0], G = of[i][1], R = of[i][2];
            const uint8_t *p = b->data[0] + y * b->linesize[0] + x, *c = b->data[1] + y / 2 * b->linesize[1] + x;
            fine = abs(p[0] * 1000 - (299 * R + 587 * G + 114 * B)) < 3000 && abs(c[0] * 1000 - (128000 - 169 * R - 331 * G + 500 * B)) < 3000 && abs(c[1] * 1000 - (128000 + 500 * R - 419 * G - 81 * B)) < 3000;
        }
    }
    av_frame_free(&a), av_frame_free(&in), av_frame_free(&out), av_frame_free(&b);
    return fine;
}
static void drop(void *u, uint8_t *d) { (void)u, av_free(d); }
static uint32_t step; /* how far it got, for who looks for the reason */
static int fetch(const struct card_ask *q, int fd, int nv12, AVFrame *to)
{
    AVFrame *there = av_frame_alloc(), *in = av_frame_alloc();
    AVDRMFrameDescriptor *d = av_mallocz(sizeof *d);
    int ok = (step = 1) && there && in && d && fd >= 0 && there_fine(q) && (step = 2) && true_shades() && (step = 3) && lay(q, nv12) && (step = 4);
    if (ok && (there->buf[0] = av_buffer_create((uint8_t *)d, sizeof *d, drop, 0, 0))) {
        off_t size = lseek(fd, 0, SEEK_END);
        d->nb_objects = d->nb_layers = 1, d->objects[0].fd = fd, d->objects[0].size = size > 0 ? (size_t)size : (size_t)q->offset + (size_t)q->row * q->all_h, d->objects[0].format_modifier = DRM_FORMAT_MOD_LINEAR;
        d->layers[0].format = q->rgb ? DRM_FORMAT_XBGR8888 : DRM_FORMAT_XRGB8888, d->layers[0].nb_planes = 1, d->layers[0].planes[0].offset = q->offset, d->layers[0].planes[0].pitch = q->row;
        there->format = AV_PIX_FMT_DRM_PRIME, there->data[0] = (uint8_t *)d, there->width = (int)q->all_w, there->height = (int)q->all_h, d = 0;
        in->format = AV_PIX_FMT_VAAPI, in->hw_frames_ctx = av_buffer_ref(way[nv12].pool);
        ok = in->hw_frames_ctx && av_hwframe_map(in, there, AV_HWFRAME_MAP_READ) >= 0;
        if (ok) {
            in->color_range = AVCOL_RANGE_JPEG, in->crop_left = q->x, in->crop_top = q->y, in->crop_right = q->all_w - q->x - q->cut_w, in->crop_bottom = q->all_h - q->y - q->cut_h, in->pts = 0;
            step = 5, ok = turn_into(nv12, in, to);
        }
    } else ok = 0;
    av_free(d), av_frame_free(&in), av_frame_free(&there);
    return ok;
}
#else
static uint32_t step = 9;
static int fetch(const struct card_ask *q, int fd, int nv12, AVFrame *to)
{
    const size_t all = (size_t)q->offset + (size_t)q->row * q->all_h;
    uint8_t *m = fd >= 0 && there_fine(q) && !getenv("CARD_REFUSE") ? mmap(0, all, PROT_READ, MAP_SHARED, fd, 0) : MAP_FAILED;
    if (m == MAP_FAILED) return 0;
    av_frame_unref(to), to->format = nv12 ? (int)enc->pix_fmt : AV_PIX_FMT_BGR0, to->width = (int)q->w, to->height = (int)q->h;
    if (av_frame_get_buffer(to, 0) < 0) return munmap(m, all), 0;
    for (uint32_t y = 0; y < q->h; y++) for (uint32_t x = 0; x < q->w; x++) {
        const uint8_t *p = m + q->offset + (size_t)(q->y + y * q->cut_h / q->h) * q->row + (size_t)(q->x + x * q->cut_w / q->w) * 4;
        const double r = p[q->rgb ? 0 : 2], g = p[1], b = p[q->rgb ? 2 : 0];
        if (!nv12) { uint8_t *o = to->data[0] + y * (uint32_t)to->linesize[0] + x * 4; o[0] = (uint8_t)b, o[1] = (uint8_t)g, o[2] = (uint8_t)r, o[3] = 255; continue; }
        to->data[0][y * (uint32_t)to->linesize[0] + x] = (uint8_t)(.299 * r + .587 * g + .114 * b + .5);
        if (x % 2 || y % 2) continue;
        const double u = 128.5 - .168736 * r - .331264 * g + .5 * b, v = 128.5 + .5 * r - .418688 * g - .081312 * b;
        const uint8_t cu = (uint8_t)(u > 255 ? 255 : u), cv = (uint8_t)(v > 255 ? 255 : v);
        if (to->format == AV_PIX_FMT_NV12) to->data[1][y / 2 * (uint32_t)to->linesize[1] + x] = cu, to->data[1][y / 2 * (uint32_t)to->linesize[1] + x + 1] = cv;
        else to->data[1][y / 2 * (uint32_t)to->linesize[1] + x / 2] = cu, to->data[2][y / 2 * (uint32_t)to->linesize[2] + x / 2] = cv;
    }
    return munmap(m, all), 1;
}
#endif
static uint32_t compress(const struct card_ask *q, int fd, uint8_t *memory, struct card_say *s)
{
    int w = (int)q->w, h = (int)q->h, e;
    uint8_t *from = memory + CARD_BYTES;
    if (!enc || w != enc->width || h != enc->height) return 'X';
    if (q->kbit && q->kbit <= 2000000) enc->bit_rate = enc->rc_max_rate = (int64_t)q->kbit * 1000; /* card-rate.patch tells the card */
    if (q->from == CARD_THERE) { if (!fetch(q, fd, 1, now)) return 'Y'; }
    else if (q->from == CARD_SAME) { if (!now->buf[0]) return 'X'; }
    else {
        av_frame_unref(sw), av_frame_unref(now);
        sw->format = AV_PIX_FMT_NV12, sw->width = w, sw->height = h, sw->linesize[0] = sw->linesize[1] = w, sw->data[0] = from, sw->data[1] = from + (size_t)w * (size_t)h;
#ifndef CARD_PRETEND
        if (av_hwframe_get_buffer(enc->hw_frames_ctx, now, 0) < 0 || av_hwframe_transfer_data(now, sw, 0) < 0) return 'X';
#else
        now->format = enc->pix_fmt, now->width = w, now->height = h;
        if (av_frame_get_buffer(now, 0) < 0) return 'X';
        for (int y = 0; y < h; y++) memcpy(now->data[0] + y * now->linesize[0], from + y * w, (size_t)w);
        for (int y = 0; y < h / 2; y++) for (int x = 0; x < w / 2; x++) {
            const uint8_t *p = sw->data[1] + y * w + x * 2;
            if (enc->pix_fmt == AV_PIX_FMT_NV12) memcpy(now->data[1] + y * now->linesize[1] + x * 2, p, 2);
            else now->data[1][y * now->linesize[1] + x] = p[0], now->data[2][y * now->linesize[2] + x] = p[1];
        }
#endif
    }
#ifdef CARD_PRETEND
    if (getenv("CARD_CRASH") && count == atoi(getenv("CARD_CRASH"))) abort();
    if (getenv("CARD_HANG") && count == atoi(getenv("CARD_HANG"))) pause();
#endif
    av_frame_unref(hw);
    if (av_frame_ref(hw, now) < 0) return 'X';
    hw->pict_type = q->full || !count ? AV_PICTURE_TYPE_I : AV_PICTURE_TYPE_NONE, hw->pts = count++;
    hw->color_range = enc->color_range, hw->colorspace = enc->colorspace, hw->crop_left = hw->crop_right = hw->crop_top = hw->crop_bottom = 0;
    if (avcodec_send_frame(enc, hw) < 0) return 'X';
    while ((e = avcodec_receive_packet(enc, pkt)) >= 0) {
        if (pkt->size < 1 || (uint32_t)pkt->size > CARD_BYTES - s->size) return av_packet_unref(pkt), 'X';
        memcpy(memory + s->size, pkt->data, (size_t)pkt->size), s->size += (uint32_t)pkt->size, s->full |= !!(pkt->flags & AV_PKT_FLAG_KEY);
        av_packet_unref(pkt);
    }
    return e == AVERROR(EAGAIN) ? 'E' : 'X';
}
static uint32_t leave(const struct card_ask *q, int fd, uint8_t *memory) /* to be read by the window */
{
    if (!size_fine(q)) return 'X';
    if (!fetch(q, fd, 0, hw)) return 'Y';
    av_frame_unref(sw);
    sw->format = AV_PIX_FMT_BGR0, sw->width = (int)q->w, sw->height = (int)q->h, sw->linesize[0] = (int)q->w * 4, sw->data[0] = memory + CARD_BYTES;
#ifndef CARD_PRETEND
    /* with a buffer of its own, or it would get another */
    if (!(sw->buf[0] = av_buffer_create(sw->data[0], (size_t)q->w * q->h * 4, live_free, 0, 0)) || av_hwframe_transfer_data(sw, hw, 0) < 0) return 'Y';
#else
    for (uint32_t y = 0; y < q->h; y++) memcpy(sw->data[0] + y * q->w * 4, hw->data[0] + y * (uint32_t)hw->linesize[0], q->w * 4);
#endif
    av_frame_unref(hw);
    return 'G';
}
/* a question, and the descriptor that may come with it */
static int take_with(struct card_ask *q, int *fd)
{
    union { struct cmsghdr h; char room[CMSG_SPACE(sizeof(int))]; } c;
    struct iovec v = {q, sizeof *q};
    struct msghdr m = {.msg_iov = &v, .msg_iovlen = 1, .msg_control = &c, .msg_controllen = sizeof c};
    ssize_t k;
    while ((k = recvmsg(0, &m, MSG_CMSG_CLOEXEC)) < 0 && errno == EINTR) {}
    *fd = -1;
    if (k <= 0) return 0;
    for (struct cmsghdr *h = CMSG_FIRSTHDR(&m); h; h = CMSG_NXTHDR(&m, h)) if (h->cmsg_level == SOL_SOCKET && h->cmsg_type == SCM_RIGHTS) memcpy(fd, CMSG_DATA(h), sizeof *fd);
    return (size_t)k == sizeof *q || take((char *)q + k, sizeof *q - (size_t)k);
}
static int send_them(uint8_t *memory)
{
    int n = find_cards(), fd;
    struct card_ask q;
    if (!(sw = av_frame_alloc()) || !(hw = av_frame_alloc()) || !(now = av_frame_alloc()) || !(pkt = av_packet_alloc())) return 3;
    while (take_with(&q, &fd)) {
        struct card_say s = {'X', 0, 0, 0, 0, 0, 0, 0};
        if (q.what == 'O' && (s.codec = open_one(&q, n))) s.what = 'O';
        if (q.what == 'E') s.what = compress(&q, fd, memory, &s);
        if (q.what == 'G') s.what = leave(&q, fd, memory);
        if (s.what == 'Y') s.size = step;
        if (fd >= 0) close(fd);
        if (!give(&s, sizeof s)) break;
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    int watch = !strcmp(argv[1], "watch"), of = atoi(argv[2]);
#ifdef __NR_close_range
    if (of == 3) syscall(__NR_close_range, 4, ~0u, 0); /* nothing else came along */
#endif
    uint8_t *memory = mmap(0, CARD_MEMORY, PROT_READ | PROT_WRITE, MAP_SHARED, of, 0);
    if (memory == MAP_FAILED) return 3;
    /* What is sent is of this PC, and a system without Landlock may do that
     * too. What a friend sends is not: there elo-media opens it instead. */
    if ((!files() || !calls()) && watch) return 3;
    av_log_set_level(AV_LOG_QUIET);
    return watch ? find_cards() ? live(memory, cards[0], 2) : 3 : send_them(memory);
}
