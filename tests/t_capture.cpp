// What Capture brings on a real desktop: t_capture SECONDS SOUND PICTURE.png [TARGET]
// FPS=120 asks for that many pictures a second.
// Prints what came. Run it on a desktop of its own, such as one that exists only
// inside a container.
#include "../src/capture.h"
#include <QtWidgets>
#include <cmath>
#include <cstdio>
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QGuiApplication::setDesktopFileName("elo");
    int seconds = argc > 1 ? atoi(argv[1]) : 3;
    std::unique_ptr<Capture> c(Capture::make());
    Capture::Want w;
    w.fps = qEnvironmentVariableIsSet("FPS") ? qEnvironmentVariableIntValue("FPS") : 60, w.sound = argc > 2 ? argv[2] : "";
#ifdef Q_OS_WIN
    for (const auto &t : Capture::targets()) printf("target %s \"%s\" %d x %d\n", t.window ? "window" : "screen", t.name.toUtf8().constData(), t.picture.width(), t.picture.height());
    auto all = Capture::targets();
    int at = argc > 4 ? atoi(argv[4]) : 0;
    if (at < int(all.size())) w.target = all[size_t(at)].id, w.window = all[size_t(at)].window;
#endif
    std::mutex m;
    std::vector<int16_t> heard;
    c->sound = [&](const int16_t *pcm, unsigned n) { std::lock_guard<std::mutex> g(m); heard.insert(heard.end(), pcm, pcm + n * 2); };
    c->failed = [&](const QString &e) { printf("failed: %s\n", e.toUtf8().constData()), fflush(stdout), app.exit(2); };
    c->over = [&] { printf("over\n"), fflush(stdout), app.exit(3); };
    int frames = 0;
    Capture::Frame f;
    c->ready = [&](bool window) {
        printf("ready: %s\n", window ? "window" : "screen"), fflush(stdout);
        QStringList p;
        for (const QString &s : Capture::programs()) p << s;
        printf("programs: %s\n", p.join(", ").toUtf8().constData()), fflush(stdout);
        QTimer::singleShot(seconds * 1000, &app, [&] { app.exit(0); });
        auto *t = new QTimer(&app);
        QObject::connect(t, &QTimer::timeout, [&] { while (c->take(f, 0)) frames++; }), t->setTimerType(Qt::PreciseTimer), t->start(1);
    };
    QTimer::singleShot(seconds * 1000 + 30000, &app, [&] { printf("nothing happened\n"), app.exit(4); });
    c->start(w);
    int r = app.exec();
    if (f.p.data) {
        QImage i(f.p.data, f.p.w, f.p.h, f.p.stride, f.p.rgb ? QImage::Format_RGBX8888 : QImage::Format_RGB32);
        printf("frames: %d, %d x %d\n", frames, f.p.w, f.p.h);
        if (argc > 3) i.save(argv[3]);
    } else printf("frames: 0\n"), r = r ? r : 5;
    std::lock_guard<std::mutex> g(m);
    auto tone = [&](double hz) { // how loud that note is
        double a = 0, b = 0;
        size_t n = heard.size() / 2;
        for (size_t k = 0; k < n; k++) a += heard[k * 2] * std::cos(k * hz * 2 * M_PI / 48000), b += heard[k * 2] * std::sin(k * hz * 2 * M_PI / 48000);
        return n ? 2 * std::sqrt(a * a + b * b) / double(n) : 0;
    };
    printf("sound: %.1f s, 440 Hz %.0f, 660 Hz %.0f, 1000 Hz %.0f\n", heard.size() / 96000., tone(440), tone(660), tone(1000));
    return r;
}
