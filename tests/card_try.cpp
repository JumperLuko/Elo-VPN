// SPDX-License-Identifier: GPL-3.0-or-later
// The graphics card of a real PC, through the same code as a shared screen:
// screen_codec.cpp, elo-card and elo-media, which have to be next to this one.
// It says what the card takes off the processor, and tries what a machine
// without a card cannot: another rate in the middle, odd sizes, and the end of
// the program that talks to the driver. The text is in Portuguese: it is for
// the person whose PC it is. Built by hand: make build/card_try.
//   card_try [SECONDS [PARTS]]     PARTS: d show what is on the card already, m show, a watch, c rate, t sizes, e accidents
#include "../src/card.h"
#include "../src/card_picture.h"
#include "../src/screen_codec.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <functional>
#include <gbm.h>
#include <string>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

static double seconds = 4;
static double ms_now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static double cpu_here() { timespec t{}; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return double(t.tv_sec) * 1000 + double(t.tv_nsec) / 1e6; }
static std::vector<pid_t> helpers() // elo-card and elo-media that this process began
{
    std::vector<pid_t> r;
    if (DIR *d = opendir("/proc")) {
        while (dirent *e = readdir(d)) if (pid_t p = atoi(e->d_name)) {
            std::ifstream f("/proc/" + std::to_string(p) + "/stat");
            std::string s((std::istreambuf_iterator<char>(f)), {});
            int parent = 0;
            char state;
            if (auto at = s.rfind(')'); at != std::string::npos && sscanf(s.c_str() + at + 1, " %c %d", &state, &parent) == 2 && parent == getpid()) r.push_back(p);
        }
        closedir(d);
    }
    return r;
}
static double cpu_all() // of this process and of those
{
    rusage r{};
    getrusage(RUSAGE_SELF, &r);
    double t = double(r.ru_utime.tv_sec + r.ru_stime.tv_sec) * 1000 + double(r.ru_utime.tv_usec + r.ru_stime.tv_usec) / 1000;
    for (pid_t p : helpers()) {
        std::ifstream f("/proc/" + std::to_string(p) + "/stat");
        std::string s((std::istreambuf_iterator<char>(f)), {});
        unsigned long u = 0, k = 0;
        if (auto at = s.rfind(')'); at != std::string::npos && sscanf(s.c_str() + at + 1, " %*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &u, &k) == 2) t += double(u + k) * 1000 / double(sysconf(_SC_CLK_TCK));
    }
    return t;
}

// ---- what is on the screen: something like a game, always the same
struct Scene {
    static constexpr int W = 4096, H = 3072;
    int w, h;
    std::vector<uint32_t> px;
    static const std::vector<uint32_t> &world()
    {
        static const std::vector<uint32_t> all = [] {
            std::vector<uint32_t> o(size_t(W) * H);
            std::vector<float> v(o.size(), 0);
            uint32_t s = 7;
            auto rnd = [&s] { return s = s * 1664525 + 1013904223, s >> 12; };
            for (int cell : {256, 64, 16, 5}) { // hills, stones and grain
                int gw = W / cell + 2, gh = H / cell + 2;
                std::vector<float> n(size_t(gw) * gh);
                for (auto &x : n) x = float(rnd() % 1000) / 1000;
                for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                    float fx = float(x % cell) / cell, fy = float(y % cell) / cell;
                    const float *a = &n[size_t(y / cell) * gw + x / cell];
                    v[size_t(y) * W + x] += (a[0] * (1 - fx) * (1 - fy) + a[1] * fx * (1 - fy) + a[gw] * (1 - fx) * fy + a[gw + 1] * fx * fy) * (cell == 256 ? .36f : cell == 64 ? .24f : .20f);
                }
            }
            for (size_t i = 0; i < o.size(); i++) { int c = int(v[i] * 255), y = int(i / W); o[i] = 0xff000000u | uint32_t(std::min(255, c * 5 / 4)) << 16 | uint32_t(std::min(255, c + y / 40)) << 8 | uint32_t(c * 3 / 4); }
            return o;
        }();
        return all;
    }
    Scene(int w_, int h_) : w(w_), h(h_), px(size_t(w_) * h_) {}
    Picture at(int n)
    {
        const auto &o = world();
        int x = int((W - w) / 2 * (1 + std::sin(n * .031))), y = int((H - h) / 2 * (1 + std::cos(n * .043)));
        for (int r = 0; r < h; r++) memcpy(&px[size_t(r) * w], &o[size_t(y + r) * W + x], size_t(w) * 4);
        return {reinterpret_cast<const uint8_t *>(px.data()), w, h, w * 4, false};
    }
};
static double alike(const std::vector<uint32_t> &a, const std::vector<uint32_t> &b) // green, which weighs the most
{
    double e = 0;
    for (size_t i = 0; i < a.size(); i++) { int d = int(a[i] >> 8 & 255) - int(b[i] >> 8 & 255); e += d * d; }
    return e > 0 ? 10 * std::log10(255. * 255. * double(a.size()) / e) : 100;
}
static void apart(const char *name, std::function<void()> f)
{
    fflush(stdout);
    pid_t p = fork();
    if (!p) { alarm(90), f(), fflush(stdout); _exit(0); }
    int st = 0;
    waitpid(p, &st, 0);
    if (WIFSIGNALED(st)) printf("  %-30s PAROU, sinal %d (%s)\n", name, WTERMSIG(st), strsignal(WTERMSIG(st)));
}
// until the card has it. H.264 only comes in when the processor is too slow, so it is told that a picture may take no time
static bool until(ScreenEncoder &e, Scene &s, int codec, int fps, int kbit, int &n, std::vector<uint8_t> &b, double *took = nullptr)
{
    bool full;
    double t = ms_now();
    e.goal(4320, codec == CARD_H264 ? 1000 : fps, kbit), e.opens(codec);
    while (codec && e.codec() != codec && ms_now() - t < 4000) { if (!e.encode(s.at(n), n * 1000 / fps, b, full)) return false; n++; std::this_thread::sleep_for(std::chrono::milliseconds(4)); }
    if (took) *took = ms_now() - t;
    e.goal(4320, fps, kbit);
    return e.codec() == codec;
}
static std::string line(std::vector<double> t)
{
    char b[80];
    std::sort(t.begin(), t.end());
    double sum = 0;
    for (double x : t) sum += x;
    snprintf(b, sizeof b, "%5.1f %5.1f %5.1f", sum / double(t.size()), t[t.size() * 95 / 100], t.back());
    return b;
}
static void sending(int w, int h, int fps, int kbit)
{
    printf("\nMostrar, %d x %d a %d fps, %d Mbit/s\n  %-30s %17s  %11s  %6s  %s\n", w, h, fps, kbit / 1000, "", "ms: média 95% pior", "processador", "Mbit/s", "qualidade");
    for (int codec : {0, int(CARD_AV1), int(CARD_HEVC), int(CARD_H264)}) {
        const char *name = codec ? codec_name(codec) : "VP9, como hoje";
        apart(name, [&] {
            Scene s(w, h);
            ScreenEncoder e;
            ScreenDecoder d(true);
            std::vector<uint8_t> b;
            std::vector<uint32_t> seen(s.px.size());
            std::vector<double> took;
            int n = 0, late = 0, away = 0;
            double begun = 0;
            if (!until(e, s, codec, fps, kbit, n, b, &begun)) { printf("  %-30s a placa não faz\n", name); return; }
            double made = 0, q = 0;
            int looks = 0;
            size_t all = 0;
            const int most = int(seconds * fps);
            Scene::world();
            bool full = true;
            e.restart();
            const double start = ms_now(), cpu = cpu_all();
            for (int i = 0; i < most; i++) {
                double due = start + i * 1000. / fps, now = ms_now();
                if (now < due) std::this_thread::sleep_for(std::chrono::duration<double, std::milli>(due - now));
                double a = cpu_here();
                Picture p = s.at(n);
                made += cpu_here() - a, a = ms_now();
                if (!e.encode(p, n++ * 1000 / fps, b, full)) { printf("  %-30s NÃO DEU no quadro %d\n", name, i); return; }
                a = ms_now() - a, all += b.size(), away += e.codec() != codec;
                if (i) took.push_back(a);
                late += a > 1000. / fps;
            }
            const double wall = ms_now() - start, used = cpu_all() - cpu - made;
            e.restart(); // and how it looks, from a full picture on, in the same rate
            for (int i = 0; i < 90; i++) {
                Picture p = s.at(n);
                if (!e.encode(p, n++ * 1000 / fps, b, full) || b.empty() || !d.decode(b.data(), b.size())) continue;
                if (i >= 30 && i % 6 == 0 && d.width() == w && d.height() == h && d.draw(reinterpret_cast<uint8_t *>(seen.data()), w * 4, w, h)) q += alike(s.px, seen), looks++;
            }
            printf("  %-30s %17s  %10.0f%%  %6.1f  %.1f dB", name, line(took).c_str(), used * 100 / wall, double(all) * 8 / wall / 1000, looks ? q / looks : 0);
            if (codec) printf("  começou em %.0f ms", begun);
            if (late) printf("  %d de %d atrasaram", late, most);
            if (away) printf("  VOLTOU AO VP9 em %d", away);
            puts("");
        });
    }
}
// The same, with pictures that are on the card from the start, as GNOME leaves them
static bool leave_there(gbm_device *g, const Picture &p, CardPicture &c) // without g: with the card that is only pretended
{
    c.all_w = p.w, c.all_h = p.h, c.row = p.stride;
    if (!g) {
        const size_t all = size_t(p.stride) * size_t(p.h);
        void *m = (c.fd = memfd_create("picture", MFD_CLOEXEC)) < 0 || ftruncate(c.fd, off_t(all)) ? MAP_FAILED : mmap(nullptr, all, PROT_READ | PROT_WRITE, MAP_SHARED, c.fd, 0);
        return m != MAP_FAILED && (memcpy(m, p.data, all), !munmap(m, all));
    }
    gbm_bo *b = gbm_bo_create(g, uint32_t(p.w), uint32_t(p.h), GBM_FORMAT_XRGB8888, GBM_BO_USE_LINEAR | GBM_BO_USE_RENDERING);
    uint32_t row = 0;
    void *of = nullptr, *m = b ? gbm_bo_map(b, 0, 0, uint32_t(p.w), uint32_t(p.h), GBM_BO_TRANSFER_WRITE, &row, &of) : nullptr;
    if (!m) return false;
    for (int y = 0; y < p.h; y++) memcpy(static_cast<uint8_t *>(m) + size_t(y) * row, p.data + size_t(y) * size_t(p.stride), size_t(p.w) * 4);
    gbm_bo_unmap(b, of), c.row = int(gbm_bo_get_stride(b)), c.fd = gbm_bo_get_fd(b);
    return c.fd >= 0;
}
static void on_the_card(int w, int h, int fps, int kbit)
{
    printf("\nMostrar o que já está na placa, %d x %d a %d fps, %d Mbit/s\n  %-30s %17s  %11s  %6s  %s\n", w, h, fps, kbit / 1000, "", "ms: média 95% pior", "processador", "Mbit/s", "qualidade e desvio da cor (azul verde vermelho, de 255)");
    for (int codec : {0, int(CARD_AV1), int(CARD_HEVC), int(CARD_H264)}) {
        const char *name = codec ? codec_name(codec) : "VP9, lido da placa";
        apart(name, [&] {
            gbm_device *g = nullptr;
            for (int i = 128, f; !getenv("CARD_PRETEND") && !g && i < 136; i++) if ((f = ::open(("/dev/dri/renderD" + std::to_string(i)).c_str(), O_RDWR | O_CLOEXEC)) >= 0) g = gbm_create_device(f);
            Scene s(w, h);
            CardPicture there[8];
            std::vector<std::vector<uint32_t>> was;
            bool refused = false;
            for (int i = 0; i < 8; i++) {
                if (!leave_there(g, s.at(i), there[i])) { printf("  %-30s não consegui pôr uma imagem na placa\n", name); return; }
                there[i].refuse = [&] { refused = true; }, was.push_back(s.px);
            }
            auto pic = [&](int n) { Picture p; p.w = w, p.h = h, p.card = &there[n % 8]; return p; };
            ScreenEncoder e;
            ScreenDecoder d(true);
            std::vector<uint8_t> b;
            std::vector<uint32_t> seen(s.px.size());
            std::vector<double> took;
            bool full;
            e.goal(4320, codec == CARD_H264 ? 1000 : fps, kbit), e.opens(codec);
            const double open = ms_now();
            for (int i = 0; i < 40 && (!i || e.codec() != codec) && !refused; i++) e.encode(pic(i), i, b, full); // see until()
            const double begun = ms_now() - open;
            if (refused) { printf("  %-30s A PLACA RECUSOU\n", name); return; }
            e.goal(4320, fps, kbit), e.encode(pic(1), 1, b, full);
            if (e.codec() != codec) { printf("  %-30s a placa não faz\n", name); return; }
            size_t all = 0;
            const int most = int(seconds * fps);
            const double start = ms_now(), cpu = cpu_all();
            for (int i = 0; i < most && !refused; i++) {
                double due = start + i * 1000. / fps, now = ms_now();
                if (now < due) std::this_thread::sleep_for(std::chrono::duration<double, std::milli>(due - now));
                const double a = ms_now();
                if (!e.encode(pic(i), i * 1000 / fps, b, full)) { printf("  %-30s NÃO DEU no quadro %d\n", name, i); return; }
                if (i) took.push_back(ms_now() - a);
                all += b.size();
            }
            const double wall = ms_now() - start, used = cpu_all() - cpu;
            e.restart();
            double off[3] = {};
            for (int i = 0; i < 40; i++) if ((i ? e.again(100000 + i * 16, b, full) : e.encode(pic(5), 100000, b, full)) && !b.empty()) d.decode(b.data(), b.size());
            const bool got = d.width() == w && d.height() == h && d.draw(reinterpret_cast<uint8_t *>(seen.data()), w * 4, w, h);
            for (size_t i = 0; got && i < seen.size(); i++) for (int k = 0; k < 3; k++) off[k] += int(seen[i] >> (8 * k) & 255) - int(was[5][i] >> (8 * k) & 255);
            printf("  %-30s %17s  %10.0f%%  %6.1f  %.1f dB  %+.1f %+.1f %+.1f  começou em %.0f ms%s%s\n", name, line(took).c_str(), used * 100 / wall, double(all) * 8 / wall / 1000, got ? alike(was[5], seen) : 0,
                off[0] / double(seen.size()), off[1] / double(seen.size()), off[2] / double(seen.size()), begun, refused ? "  A PLACA RECUSOU no caminho" : "", e.codec() == codec ? "" : "  VOLTOU AO VP9");
        });
    }
}
static void watching(int w, int h, int fps, int kbit)
{
    printf("\nAssistir, %d x %d a %d fps, já com a pintura na janela\n  %-30s %17s  %11s\n", w, h, fps, "", "ms: média 95% pior", "processador");
    for (int codec : {0, int(CARD_AV1), int(CARD_HEVC), int(CARD_H264)}) for (bool quick : {true, false}) {
        if (!codec && !quick) continue;
        std::string name = codec ? std::string(codec_name(codec)) + (quick ? ", pelo processador" : ", pela placa") : "VP9, como hoje";
        apart(name.c_str(), [&] {
            Scene s(w, h);
            ScreenEncoder e;
            std::vector<uint8_t> b;
            std::vector<std::vector<uint8_t>> all;
            std::vector<uint32_t> seen(s.px.size());
            int n = 0;
            bool full;
            if (!until(e, s, codec, fps, kbit, n, b)) return;
            e.restart();
            for (int i = 0; i < int(seconds * fps); i++) if (e.encode(s.at(n++), n * 1000 / fps, b, full) && !b.empty()) all.push_back(b);
            e.opens(0); // its program ends
            ScreenDecoder d(quick);
            std::vector<double> took;
            int bad = 0, moved = 0;
            const double start = ms_now(), cpu = cpu_all();
            double first = 0;
            int changed = 0;
            for (size_t i = 0; i < all.size(); i++) {
                double due = start + double(i) * 1000. / fps, now = ms_now();
                if (now < due) std::this_thread::sleep_for(std::chrono::duration<double, std::milli>(due - now));
                double a = ms_now();
                bool good = d.decode(all[i].data(), all[i].size()) && d.width() == w && d.height() == h && d.draw(reinterpret_cast<uint8_t *>(seen.data()), w * 4, w, h);
                a = ms_now() - a, bad += !good, moved += d.on_card() == quick && codec;
                if (i) took.push_back(a); else first = a;
                if (d.says()) { changed = int(i); break; } // it wants a full picture for the processor, and these were made before
            }
            printf("  %-30s %17s  %10.0f%%  a primeira em %.0f ms", name.c_str(), line(took).c_str(), (cpu_all() - cpu) * 100 / (ms_now() - start), first);
            if (changed) printf("  não acompanha: passou ao processador no quadro %d", changed);
            else if (bad) printf("  %d SEM IMAGEM", bad);
            if (moved) printf("  %d não foram por onde deviam", moved);
            puts("");
        });
    }
}
static void rates()
{
    puts("\nA conexão muda no meio, 1920 x 1080 a 60 fps: pedido e o que saiu, em Mbit/s");
    for (int codec : {CARD_AV1, CARD_HEVC, CARD_H264}) apart(codec_name(codec), [codec] {
        Scene s(1920, 1080);
        ScreenEncoder e;
        std::vector<uint8_t> b;
        int n = 0, fulls = 0;
        bool full;
        if (!until(e, s, codec, 60, 16000, n, b)) return;
        printf("  %-6s", codec_name(codec));
        for (int kbit : {16000, 8000, 3000, 1500, 6000, 16000}) {
            e.rate(kbit);
            size_t all = 0;
            for (int i = 0; i < 150; i++) { e.encode(s.at(n++), n * 1000 / 60, b, full), fulls += full; if (i >= 60) all += b.size(); std::this_thread::sleep_for(std::chrono::milliseconds(6)); }
            printf("  %.1f: %.1f", kbit / 1000., double(all) * 8 * 60 / 90 / 1e6);
        }
        printf("   imagens inteiras no caminho: %d%s\n", fulls, e.codec() == codec ? "" : "   VOLTOU AO VP9");
    });
}
static void sizes()
{
    puts("\nTamanhos: o que chega do outro lado, e se a imagem está certa");
    const int all[][2] = {{1366, 768}, {1360, 768}, {1080, 1920}, {1283, 1021}, {801, 600}, {640, 360}, {300, 200}, {120, 90}, {2560, 1440}, {3840, 2160}};
    for (auto &z : all) apart("tamanho", [&z] {
        Scene s(z[0], z[1]);
        printf("  %4d x %-5d", z[0], z[1]);
        for (int codec : {CARD_AV1, CARD_HEVC, CARD_H264}) for (bool quick : {true, false}) {
            ScreenEncoder e;
            ScreenDecoder d(quick);
            std::vector<uint8_t> b;
            std::vector<uint32_t> seen;
            int n = 0;
            bool full;
            if (!until(e, s, codec, 30, 12000, n, b)) { if (quick) printf("  %s: VP9", codec_name(codec)); continue; }
            e.restart();
            double q = 0;
            for (int i = 0; i < 20; i++) {
                if (!e.encode(s.at(n++), n * 33, b, full) || b.empty() || !d.decode(b.data(), b.size())) continue;
                const int w = d.width(), h = d.height();
                seen.assign(size_t(z[0]) * z[1], 0);
                q = w >= 16 && std::abs(w - z[0]) < 2 && std::abs(h - z[1]) < 2 && d.draw(reinterpret_cast<uint8_t *>(seen.data()), z[0] * 4, w, h) ? alike(s.px, seen) : -1;
            }
            if (quick) printf("  %s: %.0f dB", codec_name(codec), q);
            else printf(", na placa %.0f%s", q, d.on_card() ? "" : " (foi pelo processador)");
        }
        puts("");
    });
}
static void accidents()
{
    puts("\nQuando algo dá errado");
    for (int how = 0; how < 2; how++) apart("acidente", [how] {
        Scene s(1920, 1080);
        ScreenEncoder e;
        ScreenDecoder d(false);
        std::vector<uint8_t> b;
        int n = 0, bad = 0, back = 0;
        bool full;
        d.asked();
        until(e, s, CARD_AV1 | CARD_HEVC, 60, 14000, n, b); // it is one of the two
        e.goal(4320, 60, 14000), e.restart();
        double worst = 0;
        for (int i = 0; i < 240; i++) {
            if (i == 80 || (how && i == 160)) for (pid_t p : helpers()) kill(p, how ? SIGSTOP : SIGKILL);
            double t = ms_now();
            if (char c = d.says()) e.opens(c - '0'), e.restart();
            bool good = e.encode(s.at(n++), n * 16, b, full) && !b.empty() && d.decode(b.data(), b.size());
            worst = std::max(worst, ms_now() - t), bad += !good;
            if (i > 82 && e.codec()) back = back ? back : i;
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
        }
        printf("  %-52s %d de 240 falharam, pior espera %.0f ms, no fim %s%s\n", how ? "os programas da placa travaram, dos dois lados" : "os programas da placa caíram, dos dois lados", bad, worst, codec_name(e.codec()), back ? (", a placa voltou no quadro " + std::to_string(back)).c_str() : "");
    });
}
int main(int argc, char **argv)
{
    if (argc > 1) seconds = std::max(1., atof(argv[1]));
    setvbuf(stdout, nullptr, _IOLBF, 0);
    if (!ScreenEncoder::here()) return puts("Este PC não tem uma placa que o Enlace possa usar, ou falta o elo-card."), 1;
    Scene::world();
    const std::string parts = argc > 2 ? argv[2] : "dmacte";
    auto has = [&](char c) { return parts.find(c) != std::string::npos; };
    if (has('d')) on_the_card(1920, 1080, 60, 14000), on_the_card(2560, 1440, 60, 20000), on_the_card(1920, 1080, 120, 20000);
    if (has('m')) sending(1920, 1080, 60, 14000), sending(2560, 1440, 60, 20000), sending(1920, 1080, 120, 20000);
    if (has('a')) watching(1920, 1080, 60, 14000), watching(2560, 1440, 60, 20000), watching(1920, 1080, 120, 20000);
    if (has('c')) rates();
    if (has('t')) sizes();
    if (has('e')) accidents();
    return 0;
}
