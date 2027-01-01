/* SPDX-License-Identifier: GPL-3.0-or-later */
/* enlace-card: the graphics card of this PC, for the screens that go between two
 * Enlaces. It compresses the one that is shown, or opens the one of a friend.
 * It is a program of its own because it brings the driver of the card in: one
 * that crashes or hangs takes only this with it, and the window goes on with
 * the processor. It runs only while a screen needs it. See card.h.
 *   enlace-card send|watch MEMORY       (the number of an open handle)
 * With CARD_PRETEND, for the tests, the processor does the part of the card. */
#include "card.h"
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <libavcodec/avcodec.h>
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
static int find_cards(void) /* most have one; a notebook may have two */
{
    int n = 0;
#ifndef CARD_PRETEND
    for (int i = 0; i < CARDS; i++) {
        char p[32] = "/dev/dri/renderD128";
        p[16] = '1', p[17] = (char)('0' + (128 + i) / 10 % 10), p[18] = (char)('0' + (128 + i) % 10);
        if (!access(p, R_OK | W_OK) && av_hwdevice_ctx_create(&cards[n], AV_HWDEVICE_TYPE_VAAPI, p, 0, 0) >= 0) n++;
    }
#else
    n = 1;
#endif
    return n;
}
static AVCodecContext *enc;
static AVFrame *sw, *hw;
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
    x->format = AV_PIX_FMT_VAAPI, x->sw_format = AV_PIX_FMT_NV12, x->width = enc->width, x->height = enc->height, x->initial_pool_size = 4;
    if (av_hwframe_ctx_init(pool) < 0) return av_buffer_unref(&pool), 0;
    enc->pix_fmt = AV_PIX_FMT_VAAPI, enc->hw_frames_ctx = pool;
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
static uint32_t open_one(const struct card_ask *q, int n)
{
#ifdef CARD_PRETEND
    if (getenv("CARD_SLOW")) usleep((useconds_t)atoi(getenv("CARD_SLOW")) * 1000);
#endif
#ifndef CARD_PRETEND
    static const char *const names[] = {"av1_vaapi", "hevc_vaapi", "h264_vaapi"};
#else
    static const char *const names[] = {"libaom-av1", "libx265", "libx264"};
#endif
    static const char *const rates[] = {"CBR", "VBR"}; /* never a fixed quality: the picture has to follow the connection */
    count = 0;
    if (q->w < 16 || q->h < 16 || q->w % 2 || q->h % 2 || (uint64_t)q->w * q->h > CARD_POINTS || q->fps < 1 || q->fps > 1000 || q->kbit < 1 || q->kbit > 2000000) return 0;
    for (int i = 0; i < 3; i++) if (q->codec >> i & 1)
        for (int c = 0; c < n; c++) for (int low = 0; low < 2; low++) for (int r = 0; r < 2; r++)
            if (make(names[i], cards[c], q, rates[r], low)) return 1u << i;
    avcodec_free_context(&enc);
    return 0;
}
static int compress(const struct card_ask *q, uint8_t *memory, struct card_say *s)
{
    int w = (int)q->w, h = (int)q->h, e;
    uint8_t *from = memory + CARD_BYTES;
    if (!enc || w != enc->width || h != enc->height) return 0;
    if (q->kbit && q->kbit <= 2000000) enc->bit_rate = enc->rc_max_rate = (int64_t)q->kbit * 1000; /* card-rate.patch tells the card */
    if (!sw && (!(sw = av_frame_alloc()) || !(hw = av_frame_alloc()) || !(pkt = av_packet_alloc()))) return 0;
    AVFrame *f = sw;
    av_frame_unref(sw), av_frame_unref(hw);
    sw->format = AV_PIX_FMT_NV12, sw->width = w, sw->height = h, sw->linesize[0] = sw->linesize[1] = w, sw->data[0] = from, sw->data[1] = from + (size_t)w * (size_t)h;
#ifndef CARD_PRETEND
    if (av_hwframe_get_buffer(enc->hw_frames_ctx, hw, 0) < 0 || av_hwframe_transfer_data(hw, sw, 0) < 0) return 0;
    f = hw;
#else
    hw->format = enc->pix_fmt, hw->width = w, hw->height = h;
    if (av_frame_get_buffer(hw, 0) < 0) return 0;
    for (int y = 0; y < h; y++) memcpy(hw->data[0] + y * hw->linesize[0], from + y * w, (size_t)w);
    for (int y = 0; y < h / 2; y++) for (int x = 0; x < w / 2; x++) {
        const uint8_t *p = sw->data[1] + y * w + x * 2;
        if (enc->pix_fmt == AV_PIX_FMT_NV12) memcpy(hw->data[1] + y * hw->linesize[1] + x * 2, p, 2);
        else hw->data[1][y * hw->linesize[1] + x] = p[0], hw->data[2][y * hw->linesize[2] + x] = p[1];
    }
    f = hw;
    if (getenv("CARD_CRASH") && count == atoi(getenv("CARD_CRASH"))) abort();
    if (getenv("CARD_HANG") && count == atoi(getenv("CARD_HANG"))) pause();
#endif
    f->pict_type = q->full || !count ? AV_PICTURE_TYPE_I : AV_PICTURE_TYPE_NONE, f->pts = count++;
    f->color_range = enc->color_range, f->colorspace = enc->colorspace;
    if (avcodec_send_frame(enc, f) < 0) return 0;
    while ((e = avcodec_receive_packet(enc, pkt)) >= 0) {
        if (pkt->size < 1 || (uint32_t)pkt->size > CARD_BYTES - s->size) return av_packet_unref(pkt), 0;
        memcpy(memory + s->size, pkt->data, (size_t)pkt->size), s->size += (uint32_t)pkt->size, s->full |= !!(pkt->flags & AV_PKT_FLAG_KEY);
        av_packet_unref(pkt);
    }
    return e == AVERROR(EAGAIN);
}
static int send_them(uint8_t *memory)
{
    int n = find_cards();
    struct card_ask q;
    while (take(&q, sizeof q)) {
        struct card_say s = {'X', 0, 0, 0, 0, 0, 0, 0};
        if (q.what == 'O' && (s.codec = open_one(&q, n))) s.what = 'O';
        if (q.what == 'E' && compress(&q, memory, &s)) s.what = 'E';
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
     * too. What a friend sends is not: there enlace-media opens it instead. */
    if ((!files() || !calls()) && watch) return 3;
    av_log_set_level(AV_LOG_QUIET);
    return watch ? find_cards() ? live(memory, cards[0], 2) : 3 : send_them(memory);
}
