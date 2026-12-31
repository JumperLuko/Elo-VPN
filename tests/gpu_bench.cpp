// SPDX-License-Identifier: GPL-3.0-or-later
// How much a graphics card takes off the processor when a screen is shared:
// VP9 as it goes out today, against AV1, HEVC and H.264 made by the card. Also
// how the picture looks at the same size, and how much it costs to watch.
// Every test runs in a process of its own, so a driver that hangs or crashes
// only loses that line. The text is in Portuguese: it is for the person whose
// PC is measured. Built by hand: tests/gpu_bench.sh.
//   gpu_bench [SECONDS]
extern "C" {
#include <libavutil/pixdesc.h>
#include <libavcodec/avcodec.h>
#include <libavfilter/avfilter.h>
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_vaapi.h>
#include <libavutil/opt.h>
}
#include "../src/video.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <fcntl.h>
#include <libyuv/convert.h>
#include <libyuv/convert_argb.h>
#include <libyuv/convert_from_argb.h>
#include <string>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <va/va.h>

static std::string card = "/dev/dri/renderD128", errors;
static double seconds = 4;
static double ms_now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static double cpu_all() { rusage r{}; getrusage(RUSAGE_SELF, &r); return double(r.ru_utime.tv_sec + r.ru_stime.tv_sec) * 1000 + double(r.ru_utime.tv_usec + r.ru_stime.tv_usec) / 1000; }
static double cpu_here() { timespec t{}; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return double(t.tv_sec) * 1000 + double(t.tv_nsec) / 1e6; }
static std::string av(int e) { char b[128]; av_strerror(e, b, sizeof b); return b; }
static void note(void *, int level, const char *f, va_list v)
{
    if (level > AV_LOG_WARNING || errors.size() > 1500) return;
    char b[400];
    vsnprintf(b, sizeof b, f, v);
    if (errors.find(b) == std::string::npos) errors += errors.empty() || errors.back() == '\n' ? std::string("      ") + b : b;
}
static int busy() // how much of the card is in use, for AMD
{
    int most = -1;
    for (int i = 0; i < 4; i++) if (FILE *f = fopen(("/sys/class/drm/card" + std::to_string(i) + "/device/gpu_busy_percent").c_str(), "r")) { int n; if (fscanf(f, "%d", &n) == 1) most = std::max(most, n); fclose(f); }
    return most;
}

// ---- what is on the screen. The same for every codec
struct Scene {
    static constexpr int W = 4096, H = 3072;
    int w, h;
    bool game;
    std::vector<uint32_t> world;
    std::vector<uint8_t> px;
    Scene(int w_, int h_, bool g) : w(w_), h(h_), game(g), world(size_t(W) * H), px(size_t(w_) * h_ * 4)
    {
        uint32_t s = 7;
        auto rnd = [&s] { return s = s * 1664525 + 1013904223, s >> 12; };
        if (g) {
            std::vector<float> v(world.size(), 0);
            for (int cell : {256, 64, 16, 5}) { // hills, stones and grain
                int gw = W / cell + 2, gh = H / cell + 2;
                std::vector<float> n(size_t(gw) * gh);
                for (auto &x : n) x = float(rnd() % 1000) / 1000;
                for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                    float fx = float(x % cell) / cell, fy = float(y % cell) / cell;
                    const float *a = &n[size_t(y / cell) * gw + x / cell];
                    v[size_t(y) * W + x] += (a[0] * (1 - fx) * (1 - fy) + a[1] * fx * (1 - fy) + a[gw] * (1 - fx) * fy + a[gw + 1] * fx * fy) * (cell == 256 ? .36f : cell == 64 ? .24f : cell == 16 ? .20f : .20f);
                }
            }
            for (size_t i = 0; i < world.size(); i++) { int c = int(v[i] * 255), y = int(i / W); world[i] = 0xff000000u | uint32_t(std::min(255, c * 5 / 4)) << 16 | uint32_t(std::min(255, c + y / 40)) << 8 | uint32_t(c * 3 / 4); }
        } else {
            std::fill(world.begin(), world.end(), 0xfff4f4f2u);
            for (int line = 0; line < H / 22; line++) for (int ch = 0, x = 60; x < W - 60; ch++, x += 9) { // lines of something like letters
                if (rnd() % 6 == 0) continue;
                uint32_t shape = rnd() << 8 ^ rnd();
                for (int y = 0; y < 12; y++) for (int k = 0; k < 7; k++) if (shape >> ((y / 2 * 4 + k / 2) % 24) & 1) world[size_t(line * 22 + 5 + y) * W + size_t(x + k)] = line % 9 == 0 ? 0xff1a5fb4u : 0xff202124u;
            }
        }
    }
    Picture at(int n)
    {
        int x, y;
        if (game) x = int((W - w) / 2 * (1 + std::sin(n * .031))), y = int((H - h) / 2 * (1 + std::cos(n * .043)));
        else x = 0, y = n % 120 < 60 ? (n / 120 * 60 + n % 120) * 6 % (H - h) : (n / 120 * 60 + 60) * 6 % (H - h); // reads, and scrolls
        for (int r = 0; r < h; r++) memcpy(&px[size_t(r) * w * 4], &world[size_t(y + r) * W + x], size_t(w) * 4);
        if (game) for (int k = 0; k < 6; k++) { // what moves on its own way
            int sz = h / 9, cx = int((w - sz) / 2 * (1 + std::sin(n * (.05 + k * .013) + k))), cy = int((h - sz) / 2 * (1 + std::cos(n * (.04 + k * .017) + k * 2)));
            for (int r = 0; r < sz; r++) memcpy(&px[(size_t(cy + r) * w + cx) * 4], &world[size_t((k * 400 + r) % H) * W + size_t(k * 500)], size_t(sz) * 4);
        }
        return {px.data(), w, h, w * 4, false};
    }
};

// ---- the card
enum How { Cpu, Gpu, Direct }; // who makes NV12 of the picture; Direct: and the picture is on the card already
struct Card {
    AVBufferRef *dev = nullptr, *nv12 = nullptr, *bgra = nullptr;
    AVCodecContext *c = nullptr;
    AVFilterGraph *graph = nullptr;
    AVFilterContext *src = nullptr, *sink = nullptr;
    AVFrame *sw = av_frame_alloc(), *hw = av_frame_alloc(), *out = av_frame_alloc();
    AVPacket *pkt = av_packet_alloc();
    std::vector<AVFrame *> ready;
    How how = Cpu;
    int behind = 0;
    std::string why;
    bool no(const std::string &w, int e = 0) { why = w + (e ? ": " + av(e) : ""); return false; }
    AVBufferRef *pool(AVPixelFormat f, int w, int h)
    {
        AVBufferRef *r = av_hwframe_ctx_alloc(dev);
        auto *x = reinterpret_cast<AVHWFramesContext *>(r->data);
        x->format = AV_PIX_FMT_VAAPI, x->sw_format = f, x->width = w, x->height = h, x->initial_pool_size = 20;
        if (int e = av_hwframe_ctx_init(r); e < 0) return no("memória na placa", e), av_buffer_unref(&r), nullptr;
        return r;
    }
    bool open(const char *codec, int w, int h, int fps, int kbit, How how_, const char *rc, bool low)
    {
        how = how_;
        if (int e = av_hwdevice_ctx_create(&dev, AV_HWDEVICE_TYPE_VAAPI, card.c_str(), nullptr, 0); e < 0) return no("abrir " + card, e);
        if (!(nv12 = pool(AV_PIX_FMT_NV12, w, h))) return false;
        const AVCodec *k = avcodec_find_encoder_by_name(codec);
        if (!k) return no(std::string("sem ") + codec);
        c = avcodec_alloc_context3(k);
        c->width = w, c->height = h, c->time_base = {1, fps}, c->framerate = {fps, 1}, c->pix_fmt = AV_PIX_FMT_VAAPI;
        c->gop_size = 36000, c->max_b_frames = 0, c->flags |= AV_CODEC_FLAG_LOW_DELAY, c->hw_frames_ctx = av_buffer_ref(nv12);
        c->bit_rate = c->rc_max_rate = int64_t(kbit) * 1000, c->rc_buffer_size = int(int64_t(kbit) * 800), c->rc_initial_buffer_occupancy = c->rc_buffer_size / 2;
        c->color_range = AVCOL_RANGE_MPEG, c->colorspace = AVCOL_SPC_SMPTE170M;
        av_opt_set(c->priv_data, "async_depth", "1", 0), av_opt_set(c->priv_data, "rc_mode", rc, 0);
        if (low) av_opt_set(c->priv_data, "low_power", "1", 0);
        if (int e = avcodec_open2(c, k, nullptr); e < 0) return no(std::string("abrir ") + codec + " " + rc + (low ? " low_power" : ""), e);
        if (how == Cpu) return true;
        if (!(bgra = pool(AV_PIX_FMT_BGR0, w, h))) return false;
        graph = avfilter_graph_alloc();
        src = avfilter_graph_alloc_filter(graph, avfilter_get_by_name("buffer"), "in");
        auto *p = av_buffersrc_parameters_alloc();
        p->format = AV_PIX_FMT_VAAPI, p->width = w, p->height = h, p->time_base = {1, fps}, p->hw_frames_ctx = bgra;
        int e = av_buffersrc_parameters_set(src, p);
        av_free(p);
        AVFilterContext *scale = nullptr;
        if (e < 0 || (e = avfilter_init_str(src, nullptr)) < 0) return no("filtro", e);
        if ((e = avfilter_graph_create_filter(&scale, avfilter_get_by_name("scale_vaapi"), "s", "format=nv12:out_color_matrix=smpte170m:out_range=tv", nullptr, graph)) < 0) return no("scale_vaapi", e);
        if ((e = avfilter_graph_create_filter(&sink, avfilter_get_by_name("buffersink"), "out", nullptr, nullptr, graph)) < 0) return no("filtro", e);
        if ((e = avfilter_link(src, 0, scale, 0)) < 0 || (e = avfilter_link(scale, 0, sink, 0)) < 0 || (e = avfilter_graph_config(graph, nullptr)) < 0) return no("conversão na placa", e);
        return true;
    }
    bool upload(AVFrame *to, const Picture &p)
    {
        av_frame_unref(to);
        if (int e = av_hwframe_get_buffer(how == Cpu ? nv12 : bgra, to, 0); e < 0) return no("quadro na placa", e);
        if (how == Cpu) {
            if (!sw->data[0]) { sw->format = AV_PIX_FMT_NV12, sw->width = p.w, sw->height = p.h; if (av_frame_get_buffer(sw, 0) < 0) return no("memória"); }
            libyuv::ARGBToNV12(p.data, p.stride, sw->data[0], sw->linesize[0], sw->data[1], sw->linesize[1], p.w, p.h);
        } else { // the memory of the picture as it is
            sw->format = AV_PIX_FMT_BGR0, sw->width = p.w, sw->height = p.h, sw->data[0] = const_cast<uint8_t *>(p.data), sw->linesize[0] = p.stride;
        }
        if (int e = av_hwframe_transfer_data(to, sw, 0); e < 0) return no("enviar à placa", e);
        return true;
    }
    bool prepare(Scene &s) // Direct: some pictures that are there already
    {
        for (int i = 0; i < 12; i++) { AVFrame *f = av_frame_alloc(); if (!upload(f, s.at(i))) return false; ready.push_back(f); }
        return true;
    }
    bool encode(const Picture &p, int n, std::vector<uint8_t> &bytes)
    {
        bytes.clear();
        AVFrame *f = hw;
        if (how == Direct) f = ready[size_t(n % 22 < 12 ? n % 22 : 22 - n % 22)]; // to and fro, so that it moves
        else if (!upload(hw, p)) return false;
        f->pts = n, f->pict_type = n ? AV_PICTURE_TYPE_NONE : AV_PICTURE_TYPE_I;
        if (how != Cpu) {
            av_frame_unref(out);
            if (int e = av_buffersrc_add_frame_flags(src, f, AV_BUFFERSRC_FLAG_KEEP_REF | AV_BUFFERSRC_FLAG_PUSH); e < 0) return no("conversão", e);
            if (int e = av_buffersink_get_frame(sink, out); e < 0) return no("conversão", e);
            out->pts = n, out->pict_type = f->pict_type, f = out;
        }
        if (int e = avcodec_send_frame(c, f); e < 0) return no("codificar", e);
        for (;;) {
            int e = avcodec_receive_packet(c, pkt);
            if (e == AVERROR(EAGAIN)) { if (bytes.empty()) behind++; return true; }
            if (e < 0) return no("receber", e);
            bytes.insert(bytes.end(), pkt->data, pkt->data + pkt->size), av_packet_unref(pkt);
        }
    }
};
static const char *rcs[] = {"CBR", "VBR", "CQP"};
// the first way that this card takes
static bool open_any(Card *&k, const char *codec, int w, int h, int fps, int kbit, How how, std::string &with, std::string &why)
{
    for (bool low : {false, true}) for (const char *rc : rcs) {
        k = new Card;
        if (k->open(codec, w, h, fps, kbit, how, rc, low)) return with = std::string(rc) + (low ? " low_power" : ""), true;
        if (why.find(k->why) == std::string::npos) why += (why.empty() ? "" : "; ") + k->why;
    }
    return false;
}

// ---- a test in a process of its own. What it says goes to the screen and to the parent
static void apart(const std::string &name, std::function<void()> f)
{
    fflush(stdout);
    pid_t p = fork();
    if (!p) { alarm(90), av_log_set_callback(note), f(), fflush(stdout); _exit(0); }
    int st = 0;
    waitpid(p, &st, 0);
    if (WIFSIGNALED(st)) printf("  %-44s PAROU, sinal %d (%s)\n", name.c_str(), WTERMSIG(st), strsignal(WTERMSIG(st)));
}
// brightness and color together, as the usual tools count them; and how alike the shapes are, in blocks of 8 x 8
static double psnr_of(const uint8_t *a, const uint8_t *b, size_t n)
{
    double e = 0;
    for (size_t i = 0; i < n; i++) { int d = int(a[i]) - int(b[i]); e += d * d; }
    return e > 0 ? 10 * std::log10(255. * 255. * double(n) / e) : 100;
}
static double ssim_of(const uint8_t *a, const uint8_t *b, int w, int h)
{
    double sum = 0;
    int n = 0;
    for (int y = 0; y + 8 <= h; y += 8) for (int x = 0; x + 8 <= w; x += 8, n++) {
        int sa = 0, sb = 0, aa = 0, bb = 0, ab = 0;
        for (int j = 0; j < 8; j++) for (int i = 0; i < 8; i++) { int p = a[size_t(y + j) * w + x + i], q = b[size_t(y + j) * w + x + i]; sa += p, sb += q, aa += p * p, bb += q * q, ab += p * q; }
        double ma = sa / 64., mb = sb / 64., va = aa / 64. - ma * ma, vb = bb / 64. - mb * mb, co = ab / 64. - ma * mb;
        sum += (2 * ma * mb + 6.5025) * (2 * co + 58.5225) / ((ma * ma + mb * mb + 6.5025) * (va + vb + 58.5225));
    }
    return n ? sum / n : 0;
}
struct Stream { int n = 0; std::vector<uint32_t> sizes; std::vector<uint8_t> data; };
static std::string file_of(const std::string &k) { return "/tmp/enlace-video-" + std::to_string(getuid()) + "-" + k; }
static void keep(const std::string &k, const Stream &s)
{
    if (FILE *f = fopen(file_of(k).c_str(), "wb")) { uint32_t n = uint32_t(s.sizes.size()); fwrite(&n, 4, 1, f), fwrite(s.sizes.data(), 4, n, f), fwrite(s.data.data(), 1, s.data.size(), f), fclose(f); }
}
static bool load(const std::string &k, Stream &s)
{
    FILE *f = fopen(file_of(k).c_str(), "rb");
    uint32_t n = 0;
    if (!f) return false;
    if (fread(&n, 4, 1, f) == 1 && n < 100000) {
        s.sizes.resize(n);
        size_t all = 0;
        if (fread(s.sizes.data(), 4, n, f) == n) { for (uint32_t x : s.sizes) all += x; s.data.resize(all); if (fread(s.data.data(), 1, all, f) != all) s.sizes.clear(); }
    }
    return fclose(f), !s.sizes.empty();
}
static std::string line(const std::string &name, std::vector<double> t, double cpu, double wall)
{
    char b[200];
    std::sort(t.begin(), t.end());
    double sum = 0;
    for (double x : t) sum += x;
    snprintf(b, sizeof b, "  %-44s média %5.1f ms  95%% até %5.1f  pior %5.1f  processador %4.0f%%", name.c_str(), sum / double(t.size()), t[t.size() * 95 / 100], t.back(), cpu * 100 / wall);
    return b;
}
static bool no_card;
static void encode_test(const std::string &name, const char *codec, int w, int h, int fps, int kbit, bool game, How how, const std::string &save)
{
    if (codec && no_card) return;
    apart(name, [&] {
        Scene s(w, h, game);
        VideoEncoder vp9;
        Card *k = nullptr;
        std::string with, why;
        double t0 = ms_now();
        if (!codec) vp9.goal(h, fps, kbit);
        else if (!open_any(k, codec, w, h, fps, kbit, how, with, why) || (how == Direct && !k->prepare(s))) { printf("  %-44s NÃO DEU: %s\n", name.c_str(), (k->why.empty() ? why : k->why).c_str()); if (!errors.empty()) printf("%s\n", errors.substr(0, 700).c_str()); return; }
        double began = ms_now() - t0;
        Stream out;
        std::vector<uint8_t> bytes;
        std::vector<double> took;
        int all = int(seconds * fps), used = 0, looks = 0, late = 0;
        size_t sum = 0;
        double drawn = 0, start = ms_now(), cpu0 = cpu_all();
        for (int n = 0; n < all; n++) {
            double due = start + n * 1000. / fps, now = ms_now();
            if (now < due) std::this_thread::sleep_for(std::chrono::duration<double, std::milli>(due - now));
            double a = cpu_here();
            Picture p{};
            if (how != Direct || !codec) p = s.at(n);
            drawn += cpu_here() - a;
            double b = ms_now();
            bool full;
            bool good = codec ? k->encode(p, n, bytes) : vp9.encode(p, int64_t(n * 1000. / fps), bytes, full);
            double c = ms_now() - b;
            if (!good) { printf("  %-44s NÃO DEU no quadro %d: %s\n", name.c_str(), n, k ? k->why.c_str() : "VP9"); if (!errors.empty()) printf("%s\n", errors.substr(0, 700).c_str()); return; }
            if (n) took.push_back(c); // the first one is a full picture
            late += c > 1000. / fps, sum += bytes.size(), out.sizes.push_back(uint32_t(bytes.size())), out.data.insert(out.data.end(), bytes.begin(), bytes.end());
            if (n % 15 == 7) if (int u = busy(); u >= 0) used += u, looks++;
        }
        double wall = ms_now() - start, cpu = cpu_all() - cpu0 - drawn;
        printf("%s  %5.1f Mbit/s", line(name, took, cpu, wall).c_str(), double(sum) * 8 / (all * 1000. / fps) / 1000);
        if (late) printf("  %d de %d atrasaram", late, all);
        if (looks) printf("  placa %d%%", used / looks);
        if (codec) printf("  [%s, abriu em %.0f ms%s]", with.c_str(), began, k->behind ? (", segura " + std::to_string(k->behind) + " quadros").c_str() : "");
        puts("");
        if (!save.empty()) keep(save, out);
    });
}
static AVPixelFormat on_card(AVCodecContext *, const AVPixelFormat *f) { for (; *f != AV_PIX_FMT_NONE; f++) if (*f == AV_PIX_FMT_VAAPI) return *f; return AV_PIX_FMT_NONE; }
static void decode_test(const std::string &name, const char *codec, bool gpu, int w, int h, int fps, const std::string &from, bool quality)
{
    apart(name, [&] {
        Stream in;
        if (!load(from, in)) return;
        Scene s(w, h, true);
        VideoDecoder vp9;
        AVCodecContext *c = nullptr;
        AVBufferRef *dev = nullptr;
        AVFrame *f = av_frame_alloc(), *m = av_frame_alloc();
        AVPacket *pkt = av_packet_alloc();
        auto no = [&](const char *w_, int e) { printf("  %-44s NÃO DEU: %s: %s\n", name.c_str(), w_, av(e).c_str()); if (!errors.empty()) printf("%s\n", errors.substr(0, 700).c_str()); };
        if (codec) {
            const AVCodec *k = avcodec_find_decoder_by_name(codec);
            c = avcodec_alloc_context3(k), c->flags |= AV_CODEC_FLAG_LOW_DELAY, c->thread_count = std::clamp(int(std::thread::hardware_concurrency()) / 2, 1, 4), c->thread_type = FF_THREAD_SLICE;
            if (gpu) {
                if (int e = av_hwdevice_ctx_create(&dev, AV_HWDEVICE_TYPE_VAAPI, card.c_str(), nullptr, 0); e < 0) return no("abrir a placa", e);
                c->hw_device_ctx = av_buffer_ref(dev), c->get_format = on_card;
            } else if (!strcmp(codec, "libdav1d")) av_opt_set(c->priv_data, "max_frame_delay", "1", 0);
            if (int e = avcodec_open2(c, k, nullptr); e < 0) return no("abrir", e);
        }
        std::vector<uint8_t> screen(size_t(w) * h * 4), a(size_t(w) * h * 3 / 2), b(size_t(w) * h * 3 / 2);
        std::vector<double> took;
        double start = ms_now(), other = 0, cpu0 = cpu_all(), psnr = 0, ssim = 0;
        int looked = 0, shown = 0, rw = 0, rh = 0;
        size_t at = 0;
        for (size_t n = 0; n < in.sizes.size(); n++) {
            double due = start + double(n) * 1000 / fps, now = ms_now();
            if (!quality && now < due) std::this_thread::sleep_for(std::chrono::duration<double, std::milli>(due - now));
            double t = ms_now();
            const uint8_t *y = nullptr, *u = nullptr, *v = nullptr;
            int sy = 0, su = 0, sv = 0;
            bool have = false, two = false;
            if (!codec) have = vp9.decode(&in.data[at], in.sizes[n]) && vp9.draw(screen.data(), w * 4, w, h), rw = vp9.width(), rh = vp9.height();
            else {
                if (av_new_packet(pkt, int(in.sizes[n])) < 0) return;
                memcpy(pkt->data, &in.data[at], in.sizes[n]);
                int e = avcodec_send_packet(c, pkt);
                av_packet_unref(pkt);
                if (e < 0) return no("abrir um quadro", e);
                av_frame_unref(f);
                if (e = avcodec_receive_frame(c, f); e < 0 && e != AVERROR(EAGAIN)) return no("receber", e);
                if (e >= 0) {
                    AVFrame *p = f;
                    if (gpu) {
                        if (f->format != AV_PIX_FMT_VAAPI) return no("abriu pelo processador", 0);
                        av_frame_unref(m);
                        if (e = av_hwframe_transfer_data(m, f, 0); e < 0) return no("trazer da placa", e);
                        p = m;
                    }
                    rw = f->width, rh = f->height, two = p->format == AV_PIX_FMT_NV12, have = true;
                    y = p->data[0], u = p->data[1], v = p->data[2], sy = p->linesize[0], su = p->linesize[1], sv = p->linesize[2];
                    if (!two && p->format != AV_PIX_FMT_YUV420P) return no(av_get_pix_fmt_name(AVPixelFormat(p->format)), 0);
                    if (!quality) two ? libyuv::NV12ToARGB(y, sy, u, su, screen.data(), w * 4, std::min(w, rw), std::min(h, rh)) : libyuv::I420ToARGB(y, sy, u, su, v, sv, screen.data(), w * 4, std::min(w, rw), std::min(h, rh));
                }
            }
            took.push_back(ms_now() - t), at += in.sizes[n], shown += have;
            if (quality && have && n % 5 == 4) {
                double q = cpu_here();
                Picture p = s.at(int(n));
                const int cw = w / 2;
                libyuv::ARGBToI420(p.data, p.stride, a.data(), w, &a[size_t(w) * h], cw, &a[size_t(w) * h * 5 / 4], cw, w, h);
                if (!codec) libyuv::ARGBToI420(screen.data(), w * 4, b.data(), w, &b[size_t(w) * h], cw, &b[size_t(w) * h * 5 / 4], cw, w, h);
                else if (two) libyuv::NV12ToI420(y, sy, u, su, b.data(), w, &b[size_t(w) * h], cw, &b[size_t(w) * h * 5 / 4], cw, w, h);
                else libyuv::I420Copy(y, sy, u, su, v, sv, b.data(), w, &b[size_t(w) * h], cw, &b[size_t(w) * h * 5 / 4], cw, w, h);
                psnr += psnr_of(a.data(), b.data(), a.size()), ssim += ssim_of(a.data(), b.data(), w, h), looked++;
                other += cpu_here() - q;
            }
        }
        if (quality) printf("  %-44s %5.2f dB  SSIM %.4f  (%d quadros, %d x %d)\n", name.c_str(), looked ? psnr / looked : 0, looked ? ssim / looked : 0, looked, rw, rh);
        else printf("%s  %d de %zu abertos%s\n", line(name, took, cpu_all() - cpu0 - other, ms_now() - start).c_str(), shown, in.sizes.size(), rw != w || rh != h ? (", " + std::to_string(rw) + " x " + std::to_string(rh)).c_str() : "");
    });
}
static std::string cards() // what each card says that it can do; the best one stays in card
{
    std::string all;
    int best = -1;
    static const struct { VAProfile p; const char *n; int worth; } want[] = {{VAProfileAV1Profile0, "AV1", 4}, {VAProfileHEVCMain, "HEVC", 2}, {VAProfileH264High, "H.264", 1}, {VAProfileVP9Profile0, "VP9", 0}};
    std::string chosen = card;
    for (int i = 128; i < 136; i++) {
        std::string at = "/dev/dri/renderD" + std::to_string(i);
        if (access(at.c_str(), F_OK)) continue;
        AVBufferRef *d = nullptr;
        if (int e = av_hwdevice_ctx_create(&d, AV_HWDEVICE_TYPE_VAAPI, at.c_str(), nullptr, 0); e < 0) { all += "  " + at + ": não abriu, " + av(e) + " " + errors + "\n"; errors.clear(); continue; }
        VADisplay v = static_cast<AVVAAPIDeviceContext *>(reinterpret_cast<AVHWDeviceContext *>(d->data)->hwctx)->display;
        std::string e, o;
        int worth = 0;
        for (auto &x : want) {
            std::vector<VAEntrypoint> l(size_t(std::max(1, vaMaxNumEntrypoints(v))));
            int n = 0;
            if (vaQueryConfigEntrypoints(v, x.p, l.data(), &n) != VA_STATUS_SUCCESS) continue;
            bool enc = false, low = false, dec = false;
            for (int k = 0; k < n; k++) enc |= l[size_t(k)] == VAEntrypointEncSlice, low |= l[size_t(k)] == VAEntrypointEncSliceLP, dec |= l[size_t(k)] == VAEntrypointVLD;
            if (enc || low) e += std::string(" ") + x.n + (enc ? "" : "(low_power)"), worth += x.worth;
            if (dec) o += std::string(" ") + x.n;
        }
        all += "  " + at + ": " + (vaQueryVendorString(v) ? vaQueryVendorString(v) : "?") + "\n      codifica:" + (e.empty() ? " nada" : e) + "\n      abre:" + (o.empty() ? " nada" : o) + "\n";
        if (worth > best) best = worth, chosen = at;
        av_buffer_unref(&d);
    }
    return card = chosen, all.empty() ? "  nenhuma placa em /dev/dri\n" : all;
}
int main(int argc, char **argv)
{
    if (argc > 1) seconds = atof(argv[1]);
    setvbuf(stdout, nullptr, _IOLBF, 0);
    puts("Placas:");
    int p[2];
    char b[4000] = "";
    if (pipe(p)) return 1;
    apart("placas", [&] { std::string s = cards() + "\n" + card; if (write(p[1], s.data(), s.size()) < 0) _exit(1); });
    close(p[1]);
    for (ssize_t n = 0, k; (k = read(p[0], b + n, sizeof b - 1 - size_t(n))) > 0;) n += k;
    std::string said = b;
    if (size_t at = said.rfind('\n'); at != std::string::npos) card = said.substr(at + 1), said.resize(at);
    no_card = said.find("codifica:") == std::string::npos;
    printf("%sUsada nos testes: %s\n", said.c_str(), no_card ? "nenhuma, só o processador" : card.c_str());
    // the same sizes and kbit as Equilibrada: Budget in src/screen_ui.h
    struct Size { const char *n; int w, h, fps, kbit; } sizes[] = {{"1080p60", 1920, 1080, 60, 8776}, {"1440p60", 2560, 1440, 60, 14824}, {"1080p120", 1920, 1080, 120, 16552}};
    puts("\nMostrar a tela (tempo por quadro, já contando a conversão; processador: 100% é um núcleo inteiro):");
    for (auto &z : sizes) {
        std::string n = std::string(z.n) + " ";
        bool first = &z == &sizes[0];
        encode_test(n + "VP9 pelo processador, como hoje", nullptr, z.w, z.h, z.fps, z.kbit, true, Cpu, n + "vp9");
        encode_test(n + "AV1 na placa", "av1_vaapi", z.w, z.h, z.fps, z.kbit, true, Cpu, n + "av1");
        encode_test(n + "AV1, a placa também converte", "av1_vaapi", z.w, z.h, z.fps, z.kbit, true, Gpu, "");
        encode_test(n + "AV1, a imagem já está na placa", "av1_vaapi", z.w, z.h, z.fps, z.kbit, true, Direct, "");
        if (&z == &sizes[2]) break;
        encode_test(n + "HEVC na placa", "hevc_vaapi", z.w, z.h, z.fps, z.kbit, true, Cpu, first ? n + "hevc" : "");
        encode_test(n + "H.264 na placa", "h264_vaapi", z.w, z.h, z.fps, z.kbit, true, Cpu, first ? n + "h264" : "");
    }
    encode_test("1080p60 texto, VP9 como hoje", nullptr, 1920, 1080, 60, 8776, false, Cpu, "");
    encode_test("1080p60 texto, AV1 na placa", "av1_vaapi", 1920, 1080, 60, 8776, false, Cpu, "");
    puts("\nAssistir (tempo por quadro, até a imagem estar pronta para a janela):");
    for (auto &z : sizes) {
        std::string n = std::string(z.n) + " ";
        decode_test(n + "VP9 pelo processador, como hoje", nullptr, false, z.w, z.h, z.fps, n + "vp9", false);
        decode_test(n + "AV1 pelo processador", "libdav1d", false, z.w, z.h, z.fps, n + "av1", false);
        decode_test(n + "AV1 na placa", "av1", true, z.w, z.h, z.fps, n + "av1", false);
        if (&z != &sizes[0]) continue;
        decode_test(n + "HEVC na placa", "hevc", true, z.w, z.h, z.fps, n + "hevc", false);
        decode_test(n + "H.264 na placa", "h264", true, z.w, z.h, z.fps, n + "h264", false);
    }
    puts("\nQualidade com a mesma internet (cena de jogo, maior é melhor):");
    for (auto &z : sizes) {
        std::string n = std::string(z.n) + " ";
        decode_test(n + "VP9", nullptr, false, z.w, z.h, z.fps, n + "vp9", true);
        decode_test(n + "AV1", "libdav1d", false, z.w, z.h, z.fps, n + "av1", true);
        if (&z != &sizes[0]) continue;
        decode_test(n + "HEVC", "hevc", false, z.w, z.h, z.fps, n + "hevc", true);
        decode_test(n + "H.264", "h264", false, z.w, z.h, z.fps, n + "h264", true);
    }
    for (auto &z : sizes) for (const char *k : {"vp9", "av1", "hevc", "h264"}) unlink(file_of(std::string(z.n) + " " + k).c_str());
    puts("\nfim");
}
