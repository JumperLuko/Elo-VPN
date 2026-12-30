// Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Two Qt clients, real daemons and WireGuard. Feed generated PCM straight
// into the audio callbacks to keep the test independent of real microphones.
#define ELO_TEST
#include "../src/window.cpp"
#include <QtTest>
#include <cstdio>
static int bad;
static bool check(const char *name, bool v)
{
    printf("%s voice: %s\n", v ? "PASS" : "FAIL", name), fflush(stdout);
    bad += !v;
    return v;
}
static bool until(std::function<bool()> ok)
{
    QElapsedTimer t;
    for (t.start(); !ok() && t.elapsed() < 7000;) QTest::qWait(10);
    return ok();
}
static int run(QApplication &app, char **argv)
{
    QTemporaryDir home;
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, home.path());
    pt = true;
    look::dress(app);
    qputenv("ELO_SOCK", argv[1]);
    Window a;
    qputenv("ELO_SOCK", argv[2]);
    Window b;
    a.show(), b.show();
    auto peer = [](Window &w) { return w.s->now["peers"].toArray().at(0).toObject(); };
    if (!check("voice advertised", until([&] { return peer(a)["voice"].toBool() && peer(b)["voice"].toBool(); }))) return 1;
    QString toB = peer(a)["id"].toString(), toA = peer(b)["id"].toString();
    auto *x = a.chats->voice, *y = b.chats->voice;
    bool leftA = false, leftB = false;
    a.chats->bye = [&] { leftA = true; };
    b.chats->bye = [&] { leftB = true; };
    a.chats->show(toB);
    auto *one = a.chats->windows[toB];
    one->phone->click();
    if (!check("incoming", until([&] { return y->incoming(); }))) return 1;
    b.chats->show(toA);
    auto *two = b.chats->windows[toA];
    check("no audio before acceptance", !x->audio && !y->audio && two->bar->accept->isVisible());
    auto screenshot = [](QWidget *w, const char *key) {
        if (qEnvironmentVariableIsSet("ELO_VOICE_SHOT")) w->grab().save(qEnvironmentVariable("ELO_VOICE_SHOT") + "/" + key + ".png");
    };
    QTest::qWait(80);
    screenshot(two, "incoming");
    two->bar->accept->click();
    if (!check("connected", until([&] { return x->live() && y->live(); }))) return 1;
    QTest::qWait(50);
    screenshot(one, "connected");
    screenshot(&a, "home");
    constexpr int n = VoiceAudio::Samples;
    int16_t samples[n], out[n];
    for (int i = 0; i < n; i++) samples[i] = int16_t(12000 * std::sin(.125 * i));
    auto speaks = [&](VoiceCall *from, VoiceCall *to) {
        int loud = 0;
        for (int j = 0; j < 14; j++) {
            from->audio->capture(samples, 80), from->audio->capture(samples + 80, n - 80);
            QTest::qWait(20);
            to->audio->play(out, n);
            if (j >= 7) for (int16_t v : out) loud += std::abs(int(v)) > 100;
        }
        return loud > 100;
    };
    check("Opus over the tunnel", speaks(x, y) && speaks(y, x));
    auto hiss = [&] { // how much of the noise of a fan gets to the other side
        int64_t sum = 0;
        QRandomGenerator fan(7); // the same one each time: how long the filter takes to know a noise depends on it
        for (int j = 0; j < 70; j++) {
            for (int16_t &v : out) v = int16_t(fan.bounded(-3000, 3000));
            x->audio->capture(out, n);
            QTest::qWait(20);
            y->audio->play(out, n);
            if (j >= 40) for (int16_t v : out) sum += std::abs(int(v));
        }
        return sum;
    };
    int64_t with = hiss();
    check("noise reduction is off from the start", !x->quiet && with > 1000000);
    x->setQuiet(true);
    int64_t without = hiss();
    check("on, the noise stays here", without < with / 5);
    x->setQuiet(false);
    two->bar->speaker->click();
    check("mute output", !speaks(x, y));
    two->bar->speaker->click();
    one->bar->mic->click();
    check("mute microphone", !speaks(x, y));
    one->bar->mic->click();
    x->setPush(true);
    check("hold mode silent by default", !speaks(x, y));
    QTest::mousePress(one->bar->hold, Qt::LeftButton);
    check("hold to speak", speaks(x,y));
    QTest::mouseRelease(one->bar->hold, Qt::LeftButton);
    check("release stops the microphone", !speaks(x,y));
    x->setPush(false);
    y->setVolume(0);
    check("volume down", !speaks(x, y));
    y->setVolume(85);
    one->close(), two->close(), a.close(), b.close();
    QTest::qWait(100);
    check("last window closed", a.chats->windows.isEmpty() && b.chats->windows.isEmpty() && !leftA && !leftB);
    check("tray call still carries voice", speaks(x,y) && speaks(y,x));
    a.show(), a.chats->show(toB);
    one = a.chats->windows[toB];
    check("return to call", one->bar->end->isVisible());
    one->bar->end->click();
    one->close(), a.close();
    check("hang up closes audio on both sides", until([&] { return !x->audio && !y->audio && leftA && leftB; }));
    QTest::qWait(70);
    return bad ? 1 : 0;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    QTimer::singleShot(0, &app, [&] { app.exit(run(app, argv)); });
    return app.exec();
}
