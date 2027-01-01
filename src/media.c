/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* enlace-media: opens one picture, video or sound of a friend and hands over what
 * is inside. The file comes from another PC and may be made to do harm, so
 * this runs apart from the window, gets the file already open, and gives up
 * everything else before it reads the first byte: no other file, no network,
 * no program. See media.h for what it says.
 *   enlace-media FILE MEMORY SLOT_BYTES NAME.EXT     (numbers of open handles) */
#include "media.h"
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
typedef HANDLE handle;
static handle in, out, file;
static handle handle_of(const char *s) { return (HANDLE)(uintptr_t)strtoull(s, 0, 10); }
static int take(void *p, size_t n)
{
    for (DWORD k; n; p = (char *)p + k, n -= k) if (!ReadFile(in, p, (DWORD)n, &k, 0) || !k) return 0;
    return 1;
}
static int give(const void *p, size_t n)
{
    for (DWORD k; n; p = (const char *)p + k, n -= k) if (!WriteFile(out, p, n > 65536 ? 65536 : (DWORD)n, &k, 0) || !k) return 0;
    return 1;
}
static int64_t size_of(void) { LARGE_INTEGER n; return GetFileSizeEx(file, &n) ? n.QuadPart : -1; }
static int read_at(uint8_t *b, int n, int64_t at)
{
    OVERLAPPED o = {0};
    DWORD k = 0;
    o.Offset = (DWORD)at, o.OffsetHigh = (DWORD)(at >> 32);
    return ReadFile(file, b, (DWORD)n, &k, &o) ? (int)k : -1;
}
static void *shared(const char *s, size_t n) { return MapViewOfFile(handle_of(s), FILE_MAP_WRITE, 0, 0, n); }
static int alone(void) { return 1; } /* the window starts it in an AppContainer that may do nothing */
static int cores(void) { SYSTEM_INFO i; GetSystemInfo(&i); return (int)i.dwNumberOfProcessors; }
#else
#include <errno.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sched.h>
#include <signal.h>
#include <stddef.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
/* FFmpeg calls hypot, and the one of glibc 2.35 would shut out the systems with
 * 2.34, such as Alma 9. The numbers here are small: nothing overflows. */
__attribute__((visibility("hidden"))) double hypot(double x, double y) { return sqrt(x * x + y * y); }
static int file;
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
static int64_t size_of(void) { struct stat s; return fstat(file, &s) || !S_ISREG(s.st_mode) ? -1 : s.st_size; }
static int read_at(uint8_t *b, int n, int64_t at) { return (int)pread(file, b, (size_t)n, at); }
static void *shared(const char *s, size_t n)
{
    void *p = mmap(0, n, PROT_READ | PROT_WRITE, MAP_SHARED, atoi(s), 0);
    return p == MAP_FAILED ? 0 : p;
}
static int cores(void)
{
    cpu_set_t s;
    return sched_getaffinity(0, sizeof s, &s) ? 1 : CPU_COUNT(&s);
}
/* From here on only memory, threads and the handles that are open already.
 * What is not in the list fails, as if the system did not have it. */
static int alone(void)
{
    static const int fine[] = {
        __NR_read, __NR_write, __NR_pread64, __NR_fstat, __NR_lseek, __NR_close, __NR_mmap, __NR_munmap, __NR_mprotect, __NR_mremap, __NR_madvise, __NR_brk,
        __NR_futex, __NR_set_robust_list, __NR_rseq, __NR_exit, __NR_exit_group, __NR_rt_sigaction, __NR_rt_sigprocmask, __NR_rt_sigreturn, __NR_sigaltstack,
        __NR_sched_yield, __NR_sched_getaffinity, __NR_clock_gettime, __NR_clock_nanosleep, __NR_nanosleep, __NR_gettimeofday, __NR_getrandom, __NR_getpid, __NR_gettid, __NR_restart_syscall,
#ifdef __NR_futex_waitv
        __NR_futex_waitv,
#endif
    };
    enum { N = sizeof fine / sizeof *fine };
    struct sock_filter f[2 * N + 24];
    unsigned n = 0;
#define DO(...) f[n++] = (struct sock_filter)__VA_ARGS__
#define SAYS(x) DO(BPF_STMT(BPF_RET | BPF_K, x))
    DO(BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, arch)));
#if defined __x86_64__
    DO(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, AUDIT_ARCH_X86_64, 1, 0));
#elif defined __aarch64__
    DO(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, AUDIT_ARCH_AARCH64, 1, 0));
#else
    DO(BPF_JUMP(BPF_JMP | BPF_JA, 0, 0, 0)), DO(BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr)));
#endif
    SAYS(SECCOMP_RET_KILL_PROCESS);
    DO(BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr)));
#ifdef __x86_64__
    DO(BPF_JUMP(BPF_JMP | BPF_JGE | BPF_K, 0x40000000, 0, 1)); /* the same calls by other numbers (x32) */
    SAYS(SECCOMP_RET_KILL_PROCESS);
#endif
    for (int i = 0; i < N; i++) { DO(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, (unsigned)fine[i], 0, 1)); SAYS(SECCOMP_RET_ALLOW); }
    DO(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_clone3, 0, 1)); /* its flags cannot be seen from here: glibc then uses clone */
    SAYS(SECCOMP_RET_ERRNO | ENOSYS);
    DO(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_clone, 0, 3)); /* a thread, never another process */
    DO(BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, args[0])));
    DO(BPF_JUMP(BPF_JMP | BPF_JSET | BPF_K, 0x00010000 /* CLONE_THREAD */, 0, 1));
    SAYS(SECCOMP_RET_ALLOW);
    SAYS(SECCOMP_RET_ERRNO | EPERM);
#undef DO
#undef SAYS
    struct sock_fprog p = {(unsigned short)n, f};
    struct rlimit none = {0, 0}, room = {(rlim_t)3 << 30, (rlim_t)3 << 30};
    prctl(PR_SET_PDEATHSIG, SIGKILL), prctl(PR_SET_DUMPABLE, 0);
    setrlimit(RLIMIT_CORE, &none), setrlimit(RLIMIT_FSIZE, &none);
    if (sizeof(void *) > 4) setrlimit(RLIMIT_DATA, &room);
    return !prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) && !prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &p, 0, 0);
}
#endif

#define LIVE_ALONE
#include "live.h" /* of Enlace */
enum { PIXELS = 1 << 27, HELD = 96 << 20 }; /* the largest picture, and how much one stream may wait for the other */
struct line { AVPacket *p[4096]; unsigned first, n; int64_t bytes; };
struct part {
    int at;                  /* the stream, or -1 */
    AVCodecContext *c;
    AVFrame *f;
    struct line q;
    int fed, over;           /* 1: the decoder was told that nothing more comes */
};
static AVFormatContext *in_;
static struct part V = {.at = -1}, A = {.at = -1};
static int read_all;
static const char *name;     /* only its end matters: what kind of file it says to be */
static int64_t from, zero, last_end, file_at, file_size; /* from: what is before it is not wanted */
static struct SwsContext *sws;
static SwrContext *swr;
static uint8_t *map, *turned;
static size_t slot_bytes, turned_bytes;
static int16_t *pcm;
static unsigned pcm_n, pcm_cap;
static int64_t pcm_at;       /* of the first sample that waits */
static int turn, still, rough, v_got, a_rate, a_fmt, a_ch;

static int read_some(void *u, uint8_t *b, int n)
{
    (void)u;
    int k = read_at(b, n, file_at);
    if (k > 0) file_at += k;
    return k > 0 ? k : k ? AVERROR(EIO) : AVERROR_EOF;
}
static int64_t go_to(void *u, int64_t to, int how)
{
    (void)u;
    if (how & AVSEEK_SIZE) return file_size;
    how &= ~AVSEEK_FORCE;
    if (how == SEEK_CUR) to += file_at;
    else if (how == SEEK_END) to += file_size;
    return to < 0 ? AVERROR(EINVAL) : (file_at = to);
}
static int open_file(void)
{
    AVIOContext *io = in_ ? in_->pb : 0;
    uint8_t *b = io ? 0 : av_malloc(65536);
    if (in_) avformat_close_input(&in_), file_at = 0, avio_seek(io, 0, SEEK_SET);
    if (!io && (!b || !(io = avio_alloc_context(b, 65536, 0, 0, read_some, 0, go_to)))) return 0;
    if (!(in_ = avformat_alloc_context())) return 0;
    in_->pb = io, in_->flags |= AVFMT_FLAG_CUSTOM_IO | AVFMT_FLAG_DISCARD_CORRUPT, in_->max_streams = 64;
    if (avformat_open_input(&in_, name, 0, 0) < 0 || avformat_find_stream_info(in_, 0) < 0) return 0;
    zero = in_->start_time != AV_NOPTS_VALUE ? in_->start_time : 0;
    return 1;
}
static void only_these(void) { for (unsigned i = 0; i < in_->nb_streams; i++) if ((int)i != V.at && (int)i != A.at) in_->streams[i]->discard = AVDISCARD_ALL; }
static void empty(struct line *q)
{
    for (; q->n; q->n--) av_packet_free(&q->p[q->first]), q->first = (q->first + 1) % 4096;
    q->bytes = 0;
}
static int jump(int64_t t)
{
    if (strstr(in_->iformat->name, "webp_anim") || (avformat_seek_file(in_, -1, INT64_MIN, t + zero, t + zero, 0) < 0 && avformat_seek_file(in_, -1, INT64_MIN, t + zero, INT64_MAX, AVSEEK_FLAG_ANY) < 0)) {
        int n = (int)in_->nb_streams; /* what cannot go back starts again */
        if (!open_file() || (int)in_->nb_streams < n) return 0;
        only_these();
    }
    for (int i = 0; i < 2; i++) {
        struct part *p = i ? &A : &V;
        empty(&p->q), p->fed = 0;
        if (p->c) avcodec_flush_buffers(p->c);
    }
    if (swr) swr_free(&swr);
    read_all = 0, pcm_n = 0, pcm_at = t, v_got = 0, last_end = t;
    return 1;
}
static int answer(uint32_t what, uint32_t slot, int w, int h, int64_t at, uint32_t size, uint32_t flags)
{
    struct media_say s = {what, slot, (uint32_t)w, (uint32_t)h, at, size, flags};
    return give(&s, sizeof s);
}
static int64_t us(const struct part *p, int64_t t) { return t == AV_NOPTS_VALUE ? t : av_rescale_q(t, in_->streams[p->at]->time_base, AV_TIME_BASE_Q) - zero; }

static int open_part(struct part *p, enum AVMediaType kind)
{
    const AVCodec *d = 0;
    int n = av_find_best_stream(in_, kind, -1, -1, &d, 0);
    if (n < 0 || !d || (in_->streams[n]->disposition & AV_DISPOSITION_ATTACHED_PIC)) return 0;
    if (!(p->c = avcodec_alloc_context3(d)) || !(p->f = av_frame_alloc())) return 0;
    if (avcodec_parameters_to_context(p->c, in_->streams[n]->codecpar) < 0) return 0;
    p->c->pkt_timebase = in_->streams[n]->time_base, p->c->max_pixels = PIXELS;
    p->c->thread_count = kind == AVMEDIA_TYPE_VIDEO ? FFMAX(1, FFMIN(cores(), 8)) : 1;
    if (avcodec_open2(p->c, d, 0) < 0) return avcodec_free_context(&p->c), 0;
    p->at = n;
    return 1;
}
/* one more packet of the file into the line it belongs to */
static int read_one(void)
{
    AVPacket *p = av_packet_alloc();
    if (read_all || !p) return av_packet_free(&p), 0;
    int bad = 0, r;
    while ((r = av_read_frame(in_, p)) < 0 && r != AVERROR_EOF && ++bad < 64) av_packet_unref(p);
    if (r < 0) return av_packet_free(&p), read_all = 1, 0;
    struct part *t = p->stream_index == V.at ? &V : p->stream_index == A.at ? &A : 0;
    if (!t || t->q.n == 4096 || t->q.bytes > HELD) return av_packet_free(&p), 1;
    t->q.p[(t->q.first + t->q.n++) % 4096] = p, t->q.bytes += p->size;
    return 1;
}
/* 1 the next picture or piece of sound is in p->f, 0 there are no more, -1 not yet: the other one has too much waiting */
static int next(struct part *p, struct part *other)
{
    for (int bad = 0; bad < 2000;) {
        int r = avcodec_receive_frame(p->c, p->f);
        if (!r) return 1;
        if (r == AVERROR_EOF) return 0;
        if (r != AVERROR(EAGAIN)) { bad++; continue; }
        if (p->fed) return 0;
        while (!p->q.n && !read_all) {
            if (other->q.n == 4096 || other->q.bytes > HELD) return -1;
            read_one();
        }
        if (!p->q.n) { p->fed = 1, avcodec_send_packet(p->c, 0); continue; }
        AVPacket *k = p->q.p[p->q.first];
        p->q.first = (p->q.first + 1) % 4096, p->q.n--, p->q.bytes -= k->size;
        if (avcodec_send_packet(p->c, k) < 0) bad++;
        av_packet_free(&k);
    }
    return 0;
}
static int turn_of(const int32_t *m)
{
    double a = m ? av_display_rotation_get(m) : 0;
    return a != a ? 0 : (((int)lrint(-a / 90) % 4) + 4) % 4;
}
static void turn_from(const AVFrame *f)
{
    const AVFrameSideData *s = av_frame_get_side_data(f, AV_FRAME_DATA_DISPLAYMATRIX);
    if (s && s->size >= 36) turn = turn_of((const int32_t *)s->data);
}
static int paint(const AVFrame *f, uint8_t *to, int w, int h)
{
    int tw = turn & 1 ? h : w, th = turn & 1 ? w : h;
    uint8_t *d[4] = {to};
    int line[4] = {tw * 4};
    if (turn) {
        size_t n = (size_t)w * (size_t)h * 4;
        if (n > turned_bytes) av_free(turned), turned = av_malloc(n + 64), turned_bytes = turned ? n : 0;
        if (!turned) return 0;
        d[0] = turned;
    }
    sws = sws_getCachedContext(sws, f->width, f->height, f->format, tw, th, AV_PIX_FMT_BGRA, f->width > tw * 2 ? SWS_AREA : SWS_BILINEAR, 0, 0, 0);
    if (!sws) return 0;
    int hd = f->colorspace == AVCOL_SPC_BT709 || (f->colorspace == AVCOL_SPC_UNSPECIFIED && f->height >= 720), wide = f->colorspace == AVCOL_SPC_BT2020_NCL || f->colorspace == AVCOL_SPC_BT2020_CL;
    int full = f->color_range == AVCOL_RANGE_JPEG;
    sws_setColorspaceDetails(sws, sws_getCoefficients(wide ? SWS_CS_BT2020 : hd ? SWS_CS_ITU709 : SWS_CS_ITU601), full, sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16, 1 << 16);
    if (sws_scale(sws, (const uint8_t *const *)f->data, f->linesize, 0, f->height, d, line) <= 0) return 0;
    if (!turn) return 1;
    const uint32_t *s = (const uint32_t *)turned;
    uint32_t *o = (uint32_t *)to;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
        *o++ = turn == 1 ? s[(size_t)(th - 1 - x) * (size_t)tw + (size_t)y] : turn == 2 ? s[(size_t)(th - 1 - y) * (size_t)tw + (size_t)(tw - 1 - x)] : s[(size_t)x * (size_t)tw + (size_t)(tw - 1 - y)];
    return 1;
}
static int picture(const struct media_ask *q)
{
    if (V.at < 0) return answer('e', q->slot, 0, 0, last_end, 0, 0);
    if (q->slot >= MEDIA_SLOTS || !q->w || !q->h || q->w > 16384 || q->h > 16384 || (size_t)q->w * q->h * 4 > slot_bytes) return 0;
    int64_t want = FFMAX(from, q->at);
    int back = 0;
    for (int late = 0;; late++) {
        int r = next(&V, &A);
        if (r <= 0) return answer(r ? 'w' : 'e', q->slot, 0, 0, last_end, 0, 0);
        AVFrame *f = V.f;
        int64_t t = us(&V, f->best_effort_timestamp), d = f->duration > 0 ? av_rescale_q(f->duration, in_->streams[V.at]->time_base, AV_TIME_BASE_Q) : 40000;
        if (t == AV_NOPTS_VALUE) t = v_got ? last_end : 0;
        if (still) t = 0, d = 1;
        else if (!v_got && !rough && from > 0 && t > from + 400000 && back < 4) { /* some files only find a picture after the moment: from further back */
            av_frame_unref(f);
            if (!jump(back == 3 ? 0 : FFMAX(0, from - (3000000 << 2 * back)))) return 0;
            back++, late = -1;
            continue;
        }
        /* a slow PC leaves out what nobody needs to know the next ones */
        V.c->skip_frame = want - t > 400000 && t >= from ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
        last_end = t + d;
        if (t + d <= want && (t < from || late < 12) && !still) { av_frame_unref(f); continue; }
        v_got = 1;
        int fine = paint(f, map + q->slot * slot_bytes, (int)q->w, (int)q->h);
        av_frame_unref(f);
        return answer(fine ? 'V' : 'w', q->slot, (int)q->w, (int)q->h, t, 0, 0);
    }
}
static int room(unsigned n)
{
    if (n <= pcm_cap) return 1;
    int16_t *m = av_realloc_array(pcm, n + 4096, 4);
    if (m) pcm = m, pcm_cap = n + 4096;
    return !!m;
}
static int sound(const struct media_ask *q)
{
    unsigned n = FFMIN(q->w, MEDIA_RATE);
    int r = 1;
    while (A.at >= 0 && pcm_n < n && (r = next(&A, &V)) > 0) {
        AVFrame *f = A.f;
        int64_t t = us(&A, f->best_effort_timestamp);
        AVChannelLayout two = AV_CHANNEL_LAYOUT_STEREO;
        if (!swr || a_rate != f->sample_rate || a_fmt != f->format || a_ch != f->ch_layout.nb_channels) {
            a_rate = f->sample_rate, a_fmt = f->format, a_ch = f->ch_layout.nb_channels;
            swr_free(&swr);
            if (swr_alloc_set_opts2(&swr, &two, AV_SAMPLE_FMT_S16, MEDIA_RATE, &f->ch_layout, f->format, f->sample_rate, 0, 0) < 0 || swr_init(swr) < 0) { swr_free(&swr), av_frame_unref(f), A.at = -1; break; }
        }
        int most = swr_get_out_samples(swr, f->nb_samples);
        if (most < 0 || !room(pcm_n + (unsigned)most)) { av_frame_unref(f); break; }
        if (!pcm_n && t != AV_NOPTS_VALUE) pcm_at = t;
        uint8_t *to = (uint8_t *)(pcm + pcm_n * 2);
        int k = swr_convert(swr, &to, most, (const uint8_t *const *)f->extended_data, f->nb_samples);
        av_frame_unref(f);
        if (k > 0) pcm_n += (unsigned)k;
        if (pcm_n && pcm_at < from) { /* the seek landed before the moment */
            int64_t cut = av_rescale(from - pcm_at, MEDIA_RATE, 1000000);
            unsigned c = cut >= pcm_n ? pcm_n : (unsigned)cut;
            memmove(pcm, pcm + c * 2, (size_t)(pcm_n - c) * 4), pcm_n -= c, pcm_at += av_rescale(c, 1000000, MEDIA_RATE);
        }
    }
    n = FFMIN(n, pcm_n);
    if (!n) return answer(r < 0 ? 'A' : 'E', 0, 0, 0, pcm_at, 0, 0);
    if (!answer('A', 0, (int)n, 0, pcm_at, n * 4, 0) || !give(pcm, n * 4)) return 0;
    memmove(pcm, pcm + n * 2, (size_t)(pcm_n - n) * 4), pcm_n -= n, pcm_at += av_rescale(n, 1000000, MEDIA_RATE);
    if (V.at < 0 && pcm_at > last_end) last_end = pcm_at;
    return 1;
}
static int seek(const struct media_ask *q)
{
    int64_t t = FFMAX(0, q->at);
    rough = q->slot == 1, from = rough ? 0 : t;
    return jump(t) && answer('S', 0, 0, 0, t, 0, 0);
}
int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "live")) return live_alone(argv[2]); /* the screen of a friend, see live.h */
    if (argc != 5) return 2;
    slot_bytes = strtoull(argv[3], 0, 10);
#ifdef _WIN32
    in = GetStdHandle(STD_INPUT_HANDLE), out = GetStdHandle(STD_OUTPUT_HANDLE), file = handle_of(argv[1]);
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
#else
    file = atoi(argv[1]);
#ifdef __NR_close_range
    if (file == 3 && atoi(argv[2]) == 4) syscall(__NR_close_range, 5, ~0u, 0); /* nothing else came along */
#endif
#endif
    map = shared(argv[2], slot_bytes * MEDIA_SLOTS);
    if (!map || (file_size = size_of()) < 0 || !alone()) return 3;
    av_log_set_level(AV_LOG_QUIET);
    name = argv[4];
    if (!open_file()) return answer('X', 0, 0, 0, 0, 0, 0), 0;
    int v = open_part(&V, AVMEDIA_TYPE_VIDEO), a = open_part(&A, AVMEDIA_TYPE_AUDIO);
    if (!v && !a) return answer('X', 0, 0, 0, 0, 0, 0), 0;
    only_these();

    uint32_t flags = (v ? MEDIA_VIDEO : 0) | (a ? MEDIA_AUDIO : 0);
    int w = 0, h = 0;
    const char *n = in_->iformat->name;
    if (v) {
        AVStream *s = in_->streams[V.at];
        const AVPacketSideData *m = av_packet_side_data_get(s->codecpar->coded_side_data, s->codecpar->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX);
        if (m && m->size >= 36) turn = turn_of((const int32_t *)m->data);
        w = V.c->width, h = V.c->height;
        AVRational r = av_guess_sample_aspect_ratio(in_, s, 0);
        const AVPixFmtDescriptor *d = av_pix_fmt_desc_get(V.c->pix_fmt);
        if (!strcmp(n, "gif") || !strcmp(n, "apng") || strstr(n, "webp_anim")) flags |= MEDIA_LOOPS;
        const AVDictionaryEntry *kind = av_dict_get(in_->metadata, "major_brand", 0, 0);
        if (kind && !strcmp(kind->value, "avis")) flags |= MEDIA_LOOPS;
        if ((kind && (!strcmp(kind->value, "avif") || !strcmp(kind->value, "mif1"))) || strstr(n, "_pipe") || s->disposition & AV_DISPOSITION_STILL_IMAGE) flags |= MEDIA_STILL;
        if (d && d->flags & (AV_PIX_FMT_FLAG_ALPHA | AV_PIX_FMT_FLAG_PAL) && flags & (MEDIA_LOOPS | MEDIA_STILL)) flags |= MEDIA_ALPHA;
        if (flags & MEDIA_STILL) { /* the way up of a photo is only known once it is open */
            if (next(&V, &A) <= 0) return answer('X', 0, 0, 0, 0, 0, 0), 0;
            turn_from(V.f), w = V.f->width, h = V.f->height;
            av_frame_unref(V.f);
            still = 1;
            if (!jump(0)) return answer('X', 0, 0, 0, 0, 0, 0), 0;
        }
        if (r.num > 0 && r.den > 0 && r.num < r.den * 8 && r.den < r.num * 8) w = (int)av_rescale(w, r.num, r.den);
        if (w <= 0 || h <= 0) return answer('X', 0, 0, 0, 0, 0, 0), 0;
        if (turn & 1) FFSWAP(int, w, h);
    }
    int64_t rate = v ? av_rescale(1000, in_->streams[V.at]->avg_frame_rate.num, FFMAX(1, in_->streams[V.at]->avg_frame_rate.den)) : 0;
    if (!answer('I', 0, w, h, in_->duration != AV_NOPTS_VALUE ? in_->duration : 0, (uint32_t)rate, flags)) return 0;
    for (struct media_ask q; take(&q, sizeof q);) if (!(q.what == 'V' ? picture(&q) : q.what == 'A' ? sound(&q) : q.what == 'S' ? seek(&q) : 0)) break;
    return 0;
}
