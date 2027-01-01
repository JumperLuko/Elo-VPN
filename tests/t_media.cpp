// Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The player of the chat with real files, without a screen and without a sound
// card: t_media SAMPLES. tests/media.sh runs it where there is no device.
#define ELO_TEST
#include "../src/window.cpp"
#include <QtTest>
#include <cstdio>
static int bad;
static void ok(const QString &n, bool v, const QString &x = {}) { bad += !v; printf("%s player: %s%s\n", v ? "PASS" : "FAIL", n.toUtf8().constData(), x.isEmpty() ? "" : ("  " + x).toUtf8().constData()), fflush(stdout); }
#define OK(n, v, ...) do { bool v_ = (v); ok(n, v_, ##__VA_ARGS__); } while (0)
static bool until(std::function<bool()> f, int ms = 8000)
{
    QElapsedTimer t;
    for (t.start(); t.elapsed() < ms;) {
        if (f()) return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10), QThread::msleep(1);
    }
    return f();
}
static int helpers() // enlace-media processes of this one
{
    int n = 0;
    for (const QString &d : QDir("/proc").entryList(QDir::Dirs)) if (d.toInt()) {
        QFile f("/proc/" + d + "/stat");
        if (!f.open(QIODevice::ReadOnly)) continue;
        QByteArray s = f.readAll();
        n += s.contains("(enlace-media)") && s.mid(s.lastIndexOf(')') + 4).split(' ').value(0).toInt() == getpid();
    }
    return n;
}
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    if (argc < 2) return 2;
    QStandardPaths::setTestModeEnabled(true), look::dress(app), app.setQuitOnLastWindowClosed(false);
    QDir dir(argv[1]);
    const bool brief = argc > 2; // only what is not about each kind of file
    QWidget w;
    w.resize(460, 420), w.show(), w.activateWindow();
    auto view = [&](const QString &n) {
        auto m = std::make_shared<Media>();
        m->path = dir.filePath(n), m->kind = media_kind(n);
        auto *v = new MediaView(m);
        v->setParent(&w), v->show();
        return v;
    };
    auto fits = [&](MediaView *v) { v->setGeometry(QRect(QPoint(5, 5), v->shape(410))); };
    QStringList odd, sizes;
    int seen = 0;
    for (const QString &n : dir.entryList(QDir::Files, QDir::Name)) if (media_kind(n) && (!brief || n.startsWith("tone.m"))) { // each kind of file
        auto *v = view(n);
        bool good = until([&] { return v->m->known || v->m->bad; }) && v->m->known;
        if (good && v->is_sound()) good = v->m->info.has(MEDIA_AUDIO) && (n.contains("aac") || std::abs(v->m->info.lasts - 3000000) < 150000);
        else if (good) good = !v->m->poster.isNull() && std::abs(double(v->m->poster.width()) / v->m->poster.height() - double(v->m->info.w) / v->m->info.h) < .03;
        if (good) fits(v), v->grab();
        if (!good) odd << n; else seen++;
        delete v;
    }
    OK("every kind of file is known and has its picture", odd.isEmpty() && seen > (brief ? 0 : 35), QString("%1 files, not %2").arg(seen).arg(odd.join(' ')));
    {
        auto *a = view("turn90.mp4"), *b = view("h264.mp4");
        until([&] { return a->m->known && b->m->known; });
        OK("a video of a phone held upright is upright", a->m->info.w == 360 && a->m->info.h == 640 && b->m->info.w == 640, QString("%1x%2").arg(a->m->info.w).arg(a->m->info.h));
        delete a, delete b;
    }
    until([] { return !helpers(); });
    OK("nothing stays open for a picture", !helpers(), QString::number(helpers()));
    for (const QString &n : {QString("h264.mp4"), QString("av1.webm"), QString("silent.mp4")}) {
        auto *v = view(n);
        until([&] { return v->m->known; }), fits(v);
        OK(n + ": it waits for a click", !v->playing && !v->reel && !v->bar->isVisible());
        QTest::mouseClick(v, Qt::LeftButton);
        bool goes = until([&] { return v->reel && v->reel->now() > 400000; }, 4000);
        QElapsedTimer t;
        qint64 from = v->reel ? v->reel->now() : 0;
        int pictures = 0;
        qint64 last = -1, worst = 0;
        t.start();
        while (t.elapsed() < 1500) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 3), QThread::msleep(1);
            QImage i = v->reel->picture();
            if (!i.isNull() && i.constBits() != reinterpret_cast<const uchar *>(last)) last = qint64(i.constBits()), pictures++;
            worst = qMax(worst, qAbs(v->reel->now() - from - t.elapsed() * 1000));
        }
        OK(n + ": it plays at its speed", goes && pictures > 28 && worst < 90000, QString("%1 pictures in 1.5 s, off by %2 ms at most").arg(pictures).arg(worst / 1000));
        QTest::mouseClick(v, Qt::LeftButton);
        qint64 at = v->reel->now();
        QTest::qWait(300);
        OK(n + ": it pauses", !v->playing && v->reel->now() == at && v->bar->isVisible(), v->clock->text());
        v->seek->moved(.2, false), QTest::qWait(150), v->seek->moved(.25, true);
        bool there = until([&] { return !v->reel->moving(); }, 3000);
        OK(n + ": it goes back where the line is pressed", there && qAbs(v->reel->now() - v->m->info.lasts / 4) < 1000 && !v->playing, v->clock->text());
        QImage one = v->grab().toImage();
        QTest::mouseClick(v->play_, Qt::LeftButton);
        OK(n + ": it plays to the end and offers to play again", until([&] { return v->reel->over(); }, 5000) && until([&] { return !v->playing; }) && !v->begun && v->place == 0, v->clock->text());
        QTest::mouseClick(v, Qt::LeftButton);
        OK(n + ": and plays again", until([&] { return v->playing && v->reel->now() > 200000 && v->reel->now() < 1500000; }, 3000));
        delete v;
        OK(n + ": gone with its window", until([] { return !helpers(); }, 3000));
    }
    {
        auto *v = view("tone.mp3");
        until([&] { return v->m->known; }), fits(v);
        QTest::mouseClick(v->play_, Qt::LeftButton);
        bool goes = until([&] { return v->reel && v->place > 1000000; }, 4000);
        OK("a song plays with its line and time", goes && v->bar->isVisible() && v->clock->text().startsWith("0:01"), v->clock->text());
        if (!v->reel) return 1;
        auto *x = view("h264.mp4");
        until([&] { return x->m->known; }), fits(x);
        QTest::mouseClick(x, Qt::LeftButton);
        OK("another one stops it", !v->playing && x->playing);
        QTest::mouseClick(v->play_, Qt::LeftButton);
        until([&] { return v->place > 2700000; }, 4000);
        OK("its line stays in sight", v->bar->isVisible() && v->playing);
        OK("and the song goes on from there", !x->playing && until([&] { return v->reel->over(); }, 4000) && v->reel->now() >= 2900000);
        if (qEnvironmentVariableIsSet("ELO_HEARD")) { // what comes out of the speakers
            auto listen = [&] {
                QProcess p;
                p.start("parec", {"-d", "@DEFAULT_MONITOR@", "--format=s16le", "--rate=48000", "--channels=1", "--latency-msec=20", "--raw"});
                until([&] { return p.bytesAvailable() > 96000; }, 4000);
                QByteArray b = p.readAll().mid(48000, 48000);
                p.kill(), p.waitForFinished();
                auto *s = reinterpret_cast<const qint16 *>(b.constData());
                int n = int(b.size() / 2), turns = 0;
                double most = 0;
                for (int k = 1; k < n; k++) turns += (s[k - 1] < 0) != (s[k] < 0), most = qMax(most, std::abs(double(s[k])));
                return QPair<double, double>{n ? turns * 24000. / n : 0, most};
            };
            auto again = [&](double level) { v->level->at = level, v->level->moved(level, false), v->pause(), v->place = 0, v->reel->to(0), v->start(); return listen(); };
            int dry = v->reel->sound.dry;
            auto a = again(1), b = again(.5);
            OK("the player never ran out of sound", v->reel->sound.dry == dry, QString::number(v->reel->sound.dry - dry));
            OK("the note is the one of the file", std::abs(a.first - 440) < 15 && a.second > 1000, QString("%1 Hz, %2").arg(a.first).arg(a.second));
            OK("half as loud with half of the line", std::abs(b.second / a.second - .5) < .06 && std::abs(b.first - 440) < 15, QString("%1 Hz, %2").arg(b.first).arg(b.second));
            v->level->at = 1;
        }
        v->muted = true, v->sounds();
        OK("silent when it is muted", v->reel->sound.volume == 0 && v->speaker->isChecked());
        delete v, delete x;
    }
    for (const QString &n : {QString("moving.gif"), QString("moving.webp"), QString("moving.apng")}) {
        auto *v = view(n);
        until([&] { return v->m->known; }), fits(v);
        QSet<QByteArray> many;
        QElapsedTimer t;
        t.start();
        bool round = false;
        while (t.elapsed() < 4200) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10), QThread::msleep(5);
            if (!v->reel) continue;
            QImage i = v->reel->picture();
            if (!i.isNull()) many << QCryptographicHash::hash(QByteArrayView(i.constBits(), i.sizeInBytes()), QCryptographicHash::Md5);
            round |= v->reel->now() > 3300000;
        }
        OK(n + " moves by itself, again and again", many.size() > 20 && round && !v->bar->isVisible(), QString("%1 pictures").arg(many.size()));
        QRect at = v->geometry();
        v->move(5, 3000); // scrolled away
        bool rests = until([&] { return !v->reel && !helpers(); }, 3000);
        v->move(at.topLeft());
        bool back = until([&] { return !!v->reel; }, 3000);
        QWidget other;
        other.show(), other.activateWindow();
        bool behind = until([&] { return !v->reel; }, 3000);
        other.close(), w.activateWindow();
        OK(n + " rests while nobody sees it", rests && back && behind && until([&] { return !!v->reel; }, 3000), QString("%1 %2 %3 %4").arg(rests).arg(back).arg(behind).arg(!!v->reel));
        delete v;
    }
    {
        auto *v = view("one.gif");
        OK("a GIF of one picture rests at once", until([&] { return v->m->quiet; }, 4000) && until([&] { return !v->reel && !helpers(); }, 2000));
        delete v;
        v = view("photo.jpg");
        until([&] { return v->m->known; }), fits(v);
        QTest::mouseClick(v, Qt::LeftButton);
        OK("a click shows a picture on the whole screen", v->alone && v->isWindow() && v->isFullScreen() && until([&] { return !v->large.isNull(); }, 3000));
        QTest::keyClick(v, Qt::Key_Escape);
        OK("Esc brings it back", !v->alone && v->parentWidget() == &w && v->isVisible() && v->geometry() == v->spot);
        delete v;
        v = view("vp9.webm");
        until([&] { return v->m->known; }), fits(v), v->rest_at(v->geometry());
        QTest::mouseClick(v, Qt::LeftButton), until([&] { return v->reel && v->reel->now() > 300000; });
        QTest::mouseClick(v, Qt::LeftButton), QTest::mouseDClick(v, Qt::LeftButton), QTest::mouseRelease(v, Qt::LeftButton);
        bool large = v->alone && until([&] { return v->reel->picture().width() == v->shows().width() && v->shows().width() == qMin(1920, v->width()); }, 3000);
        OK("two clicks: a video on the whole screen, and it goes on", large && v->playing, QString("%1x%2 of %3x%4").arg(v->reel->picture().width()).arg(v->reel->picture().height()).arg(v->width()).arg(v->height()));
        QTest::keyClick(v, Qt::Key_Space);
        bool rests = !v->playing;
        QTest::keyClick(v, Qt::Key_Left);
        OK("the keys work there", rests && until([&] { return !v->reel->moving(); }) && v->place == 0, QString("%1 %2 %3 %4").arg(rests).arg(v->reel->moving()).arg(v->place).arg(v->playing));
        QTest::keyClick(v, Qt::Key_F);
        OK("back in the chat, small again", !v->alone && until([&] { return v->reel->picture().width() == v->shows().width(); }, 3000));
        QTest::mouseClick(v->play_, Qt::LeftButton);
        auto *x = v->reel.get();
        x->to(0), until([&] { return x->now() > 100000; });
        QProcess::execute("pkill", {"-KILL", "-P", QString::number(getpid()), "enlace-media"});
        OK("when the reader falls the window stays", until([&] { return !v->playing; }, 4000) && !v->reel && v->isVisible());
        QTest::mouseClick(v, Qt::LeftButton);
        OK("and it can be played again", until([&] { return v->reel && v->reel->now() > 200000; }, 4000));
        delete v;
    }
    {
        QTemporaryDir t;
        QFile f(t.filePath("not.mp4")), g(t.filePath("empty.png"));
        OK("two files", f.open(QIODevice::WriteOnly) && f.write(QByteArray(300000, 'x')) && g.open(QIODevice::WriteOnly));
        f.close(), g.close();
        QStringList l{f.fileName(), g.fileName(), t.filePath("gone.jpg")};
        ::mkfifo(QFile::encodeName(t.filePath("pipe.png")).constData(), 0600), l << t.filePath("pipe.png");
        int no = 0;
        for (const QString &n : l) {
            auto *v = view(n);
            no += until([&] { return v->m->bad; }, 5000);
            delete v;
        }
        OK("what is no picture says so", no == 4, QString::number(no));
    }
    if (QDir(dir.filePath("large")).exists()) for (const QString &n : QDir(dir.filePath("large")).entryList(QDir::Files)) { // how well a heavy one goes
        auto *v = view("large/" + n);
        until([&] { return v->m->known; }, 15000), fits(v), v->rest_at(v->geometry()), v->fill_screen(true), v->start();
        until([&] { return v->reel && v->reel->now() > 300000; });
        QElapsedTimer t;
        int pictures = 0;
        const uchar *last = nullptr;
        qint64 from = v->reel->now();
        for (t.start(); t.elapsed() < 4000;) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 3);
            if (auto *b = v->reel->picture().constBits(); b != last) last = b, pictures++;
        }
        printf("INFO player: %s %dx%d in %dx%d: %.1f pictures a second, %.2f of its speed\n", n.toUtf8().constData(), v->m->info.w, v->m->info.h, v->reel->picture().width(), v->reel->picture().height(), pictures / 4., double(v->reel->now() - from) / 4e6);
        delete v;
    }
    until([] { return !helpers(); }, 3000);
    OK("no reader stays behind", !helpers());
    printf("%s\n", bad ? "FAILED" : "all good");
    return !!bad;
}
