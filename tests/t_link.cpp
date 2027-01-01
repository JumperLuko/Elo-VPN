// SPDX-License-Identifier: GPL-3.0-or-later
//
// The windows of three friends with the same plugin: t_link SOCKET ROLE FOLDER
// TALK CRASH. Part plugin_windows of tests/lab2.py runs it, one in each PC.
#define ELO_TEST
#include "../src/window.cpp"
#include <QtTest>
#include <cstdio>
static int bad;
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const QString me = argv[2], dir = argv[3];
    if (!PluginRun::can()) return printf("PASS plugin windows, %s: this system has no plugins\n", argv[2]), 0;
    qputenv("ELO_SOCK", argv[1]), QApplication::setQuitOnLastWindowClosed(false);
    pt = true, look::dress(app);
    auto ok = [&](const char *t, bool v, std::function<QString()> m = {}) { const QString more = m ? m() : QString(); printf("%s plugin windows, %s: %s  %s\n", v ? "PASS" : "FAIL", qPrintable(me), t, qPrintable(more)), fflush(stdout), bad += !v; };
    auto until = [](std::function<bool()> f, int ms) { QElapsedTimer t; for (t.start(); !f() && t.elapsed() < ms;) QTest::qWait(10); return f(); };
    auto mark = [&](const QString &n) { QFile f(dir + "/../" + n + "-" + me); f.open(QIODevice::WriteOnly); };
    auto seen = [&](const QString &n, int ms = 40000) { return until([&] { return QFileInfo::exists(dir + "/../" + n); }, ms); };
    auto children = [] {
        QProcess p;
        p.start("ps", {"-o", "args=", "--ppid", QString::number(QCoreApplication::applicationPid())}), p.waitForFinished();
        return int(QString::fromUtf8(p.readAll()).split('\n').filter("/enlace/plugins/").size());
    };
    Window w;
    auto &p = Plugins::all();
    const QString id = "local.talk";
    auto with = [&](const QStringList &l) { return p.with(id) == l; };
    auto note = [&] { return p.notes.value(id); };
    if (!until([&] { return w.s->now["peers"].toArray().size() == 2; }, 20000)) return ok("the friends are there", false), 1;
    auto up = [&] { int n = 0; for (const auto &x : w.s->now["peers"].toArray()) n += x.toObject()["up"].toBool(); return n; };
    until([&] { return up() == 2; }, 20000);

    p.accept(), p.setDeveloper(true);
    ok("the plugin is added", p.add(p.open(argv[4])));
    p.turn(w.u, id, true), QTest::qWait(1500);
    ok("on, but the switch of all is off: it does not run, and nobody hears of it", p.on(id) && !Plugins::channel() && !children() && w.s->now["peers"].toArray().size() == 2);
    mark("ready"), seen("ready-ana"), seen("ready-bob"), seen("ready-cid");
    if (me == "cid") { // it has the plugin on, and does not let it talk
        seen("sent-ana", 90000);
        ok("who did not allow it hears nothing", !children() && with({}));
        p.setChannel(true);
        ok("allowed: connected to both", until([&] { return with({"Ana", "Bob"}); }, 20000), [&] { return p.with(id).join(' '); });
        ok("and they answer", until([&] { return note().contains("Ana:") && note().contains("Bob:"); }, 5000), [&] { return note(); });
        mark("joined"), seen("off-bob");
        ok("one that turned it off is gone", until([&] { return with({"Ana"}); }, 10000), [&] { return p.with(id).join(' '); });
        mark("saw"), seen("on-bob");
        ok("and is back", until([&] { return with({"Ana", "Bob"}); }, 20000), [&] { return p.with(id).join(' '); });
        mark("done"), seen("done-ana"), seen("done-bob");
        return bad;
    }
    const QString other = me == "ana" ? "Bob" : "Ana";
    QElapsedTimer t;
    t.start(), p.setChannel(true);
    ok("connected to the friend that allows it, and to nobody else", until([&] { return with({other}); }, 20000) && children() == 1, [&] { return QString("%1 ms").arg(t.elapsed()); });
    ok("they talk", until([&] { return note() == other + ":0"; }, 5000), [&] { return note(); });
    const auto set = [&](const char *k, const QVariant &v) { for (const auto &s : p.here[id]["settings"].toArray()) if (s.toObject()["key"] == k) p.set(id, s.toObject(), v); };
    mark("met"), seen("met-ana"), seen("met-bob");
    // 40 MB in both directions at once; the numbers inside say if a piece is missing
    t.restart(), set("send", 40);
    ok("40 MB each way, whole and in order", until([&] { return note() == other + ":" + QString::number(40 * 17); }, 60000), [&] { return note() + QString(", %1 Mbit/s").arg(40. * 17 * 60000 * 8 / 1e6 / (double(t.elapsed()) / 1000), 0, 'f', 0); });
    mark("sent"), seen("joined-cid");
    ok("a third one", until([&] { return p.with(id).size() == 2; }, 10000), [&] { return p.with(id).join(' '); });
    if (me == "ana") {
        seen("off-bob");
        ok("the friend turned the switch off", until([&] { return with({"Cid"}); }, 10000), [&] { return p.with(id).join(' '); });
        mark("saw"), seen("on-bob");
        ok("and on again", until([&] { return with({"Bob", "Cid"}); }, 20000), [&] { return p.with(id).join(' '); });
        w.s->send("off");
        ok("Elo disconnected: nobody is there, and it goes on running", until([&] { return with({}); }, 15000) && children() == 1);
        w.s->send("on");
        ok("connected again", until([&] { return with({"Bob", "Cid"}); }, 40000), [&] { return p.with(id).join(' '); });
        if (qEnvironmentVariableIsSet("SHOT")) {
            auto *st = new Settings(w.s, w.u, &w);
            st->show(), st->tabs->setCurrentIndex(Settings::Extra), QTest::qWait(500), st->grab().save(qEnvironmentVariable("SHOT") + "/link.png"), delete st;
        }
        // one that never waits is cut off, and this PC does not fill up
        set("send", 0), set("do", "rude"), set("send", 300);
        ok("one that sends without end does not stop the window", until([&] { return !p.with(id).contains("Bob"); }, 30000) || with({"Bob", "Cid"}));
        set("do", "talk"), p.turn(w.u, id, false);
        ok("turned off, it ends", until([&] { return !children() && with({}); }, 5000));
        ok("one that breaks", p.add(p.open(argv[5])));
        p.turn(w.u, "local.crash", true), mark("done");
        ok("does not take the window with it", (seen("done-cid"), until([&] { return !p.trouble.contains("local.crash"); }, 500) && w.s->alive));
    } else {
        p.setChannel(false);
        ok("the switch ends it", until([&] { return !children() && with({}); }, 5000));
        mark("off"), seen("saw-ana"), seen("saw-cid"), p.setChannel(true), mark("on");
        ok("and starts it", until([&] { return with({"Ana", "Cid"}); }, 20000), [&] { return p.with(id).join(' '); });
        mark("done");
    }
    seen("done-ana", 60000), seen("done-bob"), seen("done-cid");
    p.forget();
    ok("Remove all ends all of it, and the switch is off again", until([&] { return !children(); }, 5000) && !Plugins::channel());
    return bad;
}
