// Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What Capture brings on a real desktop: t_capture SECONDS SOUND PICTURE.png [TARGET]
// FPS=120 asks for that many pictures a second. THEN=15 changes to that many
// in the middle, and SOUND2 to another sound. OTHER=1 asks for another screen or
// window in the middle, which takes the place of the first one when it is there.
// Prints what came. Run it on a desktop of its own, such as one that exists only
// inside a container.
#include "../src/capture.h"
#include <QtWidgets>
#include <cmath>
#include <cstdio>
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QGuiApplication::setDesktopFileName("enlace");
    int seconds = argc > 1 ? atoi(argv[1]) : 3;
    std::unique_ptr<Capture> c(Capture::make(qEnvironmentVariableIsSet("AWAY"))), next;
    std::unique_ptr<Hearing> ear(Hearing::make());
    Capture::Want w;
    w.away = qEnvironmentVariableIsSet("AWAY");
    w.fps = qEnvironmentVariableIsSet("FPS") ? qEnvironmentVariableIntValue("FPS") : 60, w.sound = argc > 2 ? argv[2] : "";
#ifdef Q_OS_WIN
    for (const auto &t : Capture::targets()) printf("target %s \"%s\" %d x %d\n", t.window ? "window" : "screen", t.name.toUtf8().constData(), t.picture.width(), t.picture.height());
    auto all = Capture::targets();
    int at = argc > 4 ? atoi(argv[4]) : 0;
    if (at < int(all.size())) w.target = all[size_t(at)].id, w.window = all[size_t(at)].window;
#endif
    std::mutex m;
    std::vector<int16_t> heard;
    ear->out = [&](const int16_t *pcm, unsigned n) { std::lock_guard<std::mutex> g(m); heard.insert(heard.end(), pcm, pcm + n * 2); };
    c->failed = [&](const QString &e) { printf("failed: %s\n", e.toUtf8().constData()), fflush(stdout), app.exit(2); };
    c->over = [&] { printf("over\n"), fflush(stdout), app.exit(3); };
    int frames = 0, before = 0, least = -1; // RED=1: the picture with the least red, in points
    size_t cut = 0;
    Capture::Frame f;
    c->ready = [&](bool window) {
        printf("ready: %s\n", window ? "window" : "screen"), fflush(stdout);
        if (qEnvironmentVariableIsSet("OTHER")) QTimer::singleShot(seconds * 500, &app, [&] {
            next.reset(Capture::make());
            next->failed = [&](const QString &e) { printf("the other failed: %s\n", e.toUtf8().constData()), fflush(stdout); };
            next->over = c->over;
            next->ready = [&](bool window) { printf("the other is ready: %s, %d pictures until then\n", window ? "window" : "screen", frames), fflush(stdout), before = frames, c = std::move(next); };
            next->start(w);
        });
        QString why;
        if (!ear->hear(w.sound, w.target, &why)) printf("no sound: %s\n", why.toUtf8().constData());
        if (qEnvironmentVariableIsSet("THEN") || qEnvironmentVariableIsSet("SOUND2")) QTimer::singleShot(seconds * 500, &app, [&] {
            before = frames;
            if (int n = qEnvironmentVariableIntValue("THEN")) c->speed(n);
            { std::lock_guard<std::mutex> g(m); cut = heard.size(); }
            if (qEnvironmentVariableIsSet("SOUND2") && !ear->hear(qEnvironmentVariable("SOUND2"), w.target, &why)) printf("no second sound: %s\n", why.toUtf8().constData());
        });
        QStringList p;
        for (const auto &s : Hearing::programs()) p << s.key + (s.key == s.name ? QString() : "=" + s.name);
        printf("programs: %s\n", p.join(", ").toUtf8().constData()), fflush(stdout);
        QTimer::singleShot(seconds * 1000, &app, [&] { app.exit(0); });
        auto *t = new QTimer(&app);
        QObject::connect(t, &QTimer::timeout, [&] { while (c->take(f, 0)) {
            frames++;
            if (qEnvironmentVariableIsEmpty("RED")) continue;
            int n = 0;
            for (int y = 0; y < f.p.h; y++) for (int x = 0; x < f.p.w; x++) { const uint8_t *p = f.p.data + y * f.p.stride + x * 4; n += p[f.p.rgb ? 0 : 2] > 250 && p[1] < 5 && p[f.p.rgb ? 2 : 0] < 5; }
            if (frames > 3) least = least < 0 ? n : std::min(least, n); // the first ones are of before
        } }), t->setTimerType(Qt::PreciseTimer), t->start(1);
    };
    QTimer::singleShot(seconds * 1000 + 30000, &app, [&] { printf("nothing happened\n"), app.exit(4); });
    c->start(w);
    int r = app.exec();
    if (f.p.data) {
        QImage i(f.p.data, f.p.w, f.p.h, f.p.stride, f.p.rgb ? QImage::Format_RGBX8888 : QImage::Format_RGB32);
        printf("frames: %d, %d x %d\n", frames, f.p.w, f.p.h);
        if (least >= 0) printf("red: %d\n", least);
        if (before) printf("frames of the first half: %d, of the second: %d\n", before, frames - before);
        if (argc > 3) i.save(argv[3]);
    } else printf("frames: 0\n"), r = r ? r : 5;
    std::lock_guard<std::mutex> g(m);
    size_t from = 0, to = heard.size();
    auto tone = [&](double hz) { // how loud that note is
        double a = 0, b = 0;
        size_t n = (to - from) / 2;
        for (size_t k = from / 2; k < to / 2; k++) a += heard[k * 2] * std::cos(k * hz * 2 * M_PI / 48000), b += heard[k * 2] * std::sin(k * hz * 2 * M_PI / 48000);
        return n ? 2 * std::sqrt(a * a + b * b) / double(n) : 0;
    };
    if (cut) to = cut, printf("sound of the first half: 440 Hz %.0f, 660 Hz %.0f, 1000 Hz %.0f\n", tone(440), tone(660), tone(1000)), from = qMin(cut + 48000, heard.size()), to = heard.size();
    printf("sound: %.1f s, 440 Hz %.0f, 660 Hz %.0f, 1000 Hz %.0f\n", heard.size() / 96000., tone(440), tone(660), tone(1000));
    return r;
}
