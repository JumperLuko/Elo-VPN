// SPDX-License-Identifier: GPL-3.0-or-later
//
// Voice messages between the windows of three PCs, with the real enlace-media:
// t_spoken SOCKET ROLE FOLDER. Ana speaks, Bob and Cid listen. The microphone
// is fed by hand. Part spoken of tests/lab2.py runs it, one in each PC.
#define ELO_TEST
#include "../src/window.cpp"
#include <QtTest>
#include <cstdio>
static int bad;
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const QString me = argv[2], dir = argv[3];
    const bool ana = me == "ana";
    qputenv("ELO_SOCK", argv[1]), QApplication::setQuitOnLastWindowClosed(false);
    pt = qEnvironmentVariableIsSet("PT"), look::dress(app);
    auto ok = [&](const char *t, bool v, const QString &more = {}) { printf("%s voice messages, %s: %s  %s\n", v ? "PASS" : "FAIL", qPrintable(me), t, qPrintable(more)), fflush(stdout), bad += !v; };
#define OK(n, v, ...) do { bool v_ = (v); ok(n, v_, ##__VA_ARGS__); } while (0)
    auto until = [](std::function<bool()> f, int ms = 15000) { QElapsedTimer t; for (t.start(); !f() && t.elapsed() < ms;) QTest::qWait(5); return f(); };
    auto mark = [&](const QString &n) { QFile f(dir + "/../" + n + "-" + me); f.open(QIODevice::WriteOnly); };
    auto seen = [&](const QString &n, int ms = 60000) { return until([&] { return QFileInfo::exists(dir + "/../" + n); }, ms); };
    auto shot = [&](QWidget *q, const char *n) { if (qEnvironmentVariableIsSet("SHOT")) QTest::qWait(80), q->grab().save(qEnvironmentVariable("SHOT") + "/" + n + "-" + me + ".png"); };
    Chats::file().setValue("files/ask", true); // the question where to save would stop the test: a voice message has none
    Window w;
    w.show();
    Chats &c = *w.chats;
    auto up = [&] { int n = 0; for (const auto &x : w.s->now["peers"].toArray()) n += x.toObject()["up"].toBool() && x.toObject()["chat"].toBool(); return n; };
    if (!until([&] { return up() == 2; }, 30000)) return ok("the friends are there", false), 1;
    auto id_of = [&](const QString &name) { for (const auto &x : w.s->now["peers"].toArray()) if (x.toObject()["name"] == name) return x.toObject()["id"].toString(); return QString(); };
    const QString net = w.s->now["nets"].toArray().at(0).toObject()["id"].toString();
    // a voice of so many seconds into the microphone
    auto speak = [](SpokenRecorder *r, double seconds) {
        static double t = 0;
        int16_t b[320];
        for (int k = 0; r->audio && k < int(seconds * 50 + .5); k++) {
            for (auto &x : b) t += 1. / 16000, x = int16_t(6000 * std::sin(t * 6.2832 * 170) * (1 + std::sin(t * 9)) + 2500 * std::sin(t * 6.2832 * 900) * (std::fmod(t, .5) < .3));
            r->audio->capture(b, 320);
        }
    };
    auto spoken = [&](const QList<ItemP> &l, const QString &name) { ItemP r; for (const ItemP &i : l) if (i->file.startsWith(name)) r = i; return r; };
    auto bubble = [](Room *k, const ItemP &i) { return i ? dynamic_cast<SpokenBubble *>(k->shown.value(i->key)) : nullptr; };
    if (ana) {
        for (double v : {1.5, 2.}) { // half a minute of a tone, faster: shorter, and as high as before
            std::vector<int16_t> x(MEDIA_RATE * 30), y;
            for (size_t i = 0; i < x.size(); i++) x[i] = int16_t(8000 * std::sin(double(i) * 6.283185 * 200 / MEDIA_RATE));
            size_t goes_on = 0;
            int16_t p[Spoken::Piece];
            for (double at = 0; at < double(x.size()); at += Spoken::Piece * v) Spoken::faster(x, size_t(at), goes_on, p), y.insert(y.end(), p, p + Spoken::Piece);
            int waves = 0, jumps = 0;
            for (size_t i = 1; i < y.size() - MEDIA_RATE / 10; i++) waves += y[i - 1] < 0 && y[i] >= 0, jumps += std::abs(y[i] - y[i - 1]) > 450;
            const double s = double(y.size()) / MEDIA_RATE, hz = waves / (s - .1);
            OK("faster, with the same voice", std::abs(s - 30 / v) < .05 && std::abs(hz - 200) < 3 && jumps < 4, QString("%1x: %2 s, %3 Hz, %4 jumps").arg(v).arg(s).arg(hz).arg(jumps));
        }
        const QString id = id_of("Bob");
        c.show(id);
        ChatWindow *k = c.windows[id];
        until([&] { return k->pen->isEnabled(); });
        OK("the microphone is where Send is, while there is nothing to send", !k->mic->isHidden() && k->mic->isEnabled() && k->go->isHidden());
        k->pen->setPlainText("oi");
        OK("a text brings Send back", k->mic->isHidden() && !k->go->isHidden() && k->go->isEnabled());
        k->pen->clear();
        k->mic->click(), speak(k->rec, 3);
        OK("it records, and has the place of the text", !k->rec->isHidden() && k->pen->isHidden() && k->clip->isHidden() && k->mic->isHidden() && std::abs(k->rec->note->seconds() - 3) < .1, QString::number(k->rec->note->seconds()));
        shot(k, "spoken-record");
        QTest::keyClick(k->rec, Qt::Key_Escape), QTest::qWait(400);
        OK("thrown away, nothing goes", !k->rec->active() && k->rec->isHidden() && !k->pen->isHidden() && !k->mic->isHidden() && c.all[id].isEmpty() && QDir(Chats::pasted()).entryList(QDir::Files).isEmpty());
        k->mic->click(), QTest::keyClick(k->rec, Qt::Key_Return), QTest::qWait(300);
        OK("nothing was said: nothing goes", c.all[id].isEmpty() && !k->rec->active());
        k->mic->click(), speak(k->rec, 2.4), QTest::keyClick(k->rec, Qt::Key_Return);
        ItemP i;
        OK("it goes", until([&] { return (i = spoken(c.all[id], "voice-0m02s")) && i->state == "wait" && !i->path.isEmpty(); }) && bubble(k, i), i ? i->file + " " + i->state : QString("none"));
        if (!i || !bubble(k, i)) return 1;
        OK("small", i->size > 3000 && i->size < 11000, QString::number(i->size));
        OK("nobody heard it yet", bubble(k, i)->sub->text().endsWith("not heard yet"), bubble(k, i)->sub->text());
        SpokenView *v = bubble(k, i)->view;
        v->play_->click();
        OK("I can hear mine", until([&] { return v->playing; }) && until([&] { return !v->playing; }, 6000) && !v->place(), QString("%1 s").arg(double(v->whole) / MEDIA_RATE));
        OK("as long as it was said", std::abs(double(v->whole) / MEDIA_RATE - 2.4) < .02);
        mark("first");
        OK("the friend heard it", until([&] { return i->state == "done"; }, 40000) && bubble(k, i)->sub->text().endsWith("heard") && !bubble(k, i)->sub->text().contains("not"), bubble(k, i)->sub->text());
        OK("its shape is there", until([&] { return i->wave.size() == Spoken::Bars; }) && *std::max_element(i->wave.begin(), i->wave.end()) > 50 && bubble(k, i)->view->line->bars == i->wave);
        // heard here before it goes
        seen("heard-bob");
        k->mic->click(), speak(k->rec, 1.2), shot(k, "spoken-record"), k->rec->hear->click();
        const QString draft = k->rec->draft ? k->rec->draft->path : QString();
        OK("it can be heard before it goes", until([&] { return k->rec->draft && k->rec->draft->playing; }) && QFileInfo::exists(draft) && !k->rec->audio && !spoken(c.all[id], "voice-0m01s"), draft);
        shot(k, "spoken-draft");
        QTest::keyClick(k->rec, Qt::Key_Return);
        OK("and goes", until([&] { return (i = spoken(c.all[id], "voice-0m01s")) && i->state == "wait"; }) && !k->rec->draft && !QFileInfo::exists(draft));
        k->mic->click(), speak(k->rec, 1.1), k->rec->hear->click();
        const QString other = k->rec->draft ? k->rec->draft->path : QString();
        k->rec->bin->click(), QTest::qWait(300);
        OK("or not", !other.isEmpty() && !QFileInfo::exists(other) && spoken(c.all[id], "voice-0m01s") == i);
        k->mic->click(), speak(k->rec, 1.6), k->rec->go->click(), until([&] { return !!spoken(c.all[id], "voice-0m02s (2)"); });
        k->pen->setPlainText("texto"), k->go->click(), until([&] { return c.all[id].last()->text == "texto" && c.all[id].last()->state == "sent"; });
        k->mic->click(), speak(k->rec, 4), k->rec->go->click(), until([&] { return !!spoken(c.all[id], "voice-0m04s"); });
        // taken back before it was heard
        seen("row-bob");
        k->mic->click(), speak(k->rec, 5), k->rec->go->click();
        until([&] { return (i = spoken(c.all[id], "voice-0m05s")) && i->state == "wait"; }), seen("five-bob");
        OK("it can be taken back", bubble(k, i) && !bubble(k, i)->undo->isHidden());
        bubble(k, i)->undo->click();
        OK("and is", until([&] { return i->state == "cancelled"; }) && bubble(k, i)->undo->isHidden(), bubble(k, i)->sub->text());
        // the longest one
        k->mic->click(), speak(k->rec, 310), QTest::qWait(150);
        OK("5 minutes is the end, and it waits for the person", k->rec->active() && !k->rec->audio && k->rec->note->seconds() == 300, QString::number(k->rec->note->seconds()));
        k->rec->go->click();
        OK("and it goes", until([&] { return (i = spoken(c.all[id], "voice-5m00s")) && i->state == "wait"; }), i ? QString::number(i->size) : QString());
        OK("in less than 1 MB", i && i->size < 1000000);
        // files that only have the name
        auto file = [&](const QString &n, const QByteArray &b) { QDir().mkpath(dir + "/f"); QFile f(dir + "/f/" + n); f.open(QIODevice::WriteOnly), f.write(b); return f.fileName(); };
        QByteArray junk(40000, 0);
        for (char &x : junk) x = char(QRandomGenerator::global()->generate());
        QFile mine(i->path);
        mine.open(QIODevice::ReadOnly);
        k->offer({file("voice-0m07s.opus", junk), file("voice-0m08s.opus", mine.read(30000)), file("voice-0m09s.opus", QByteArray(Spoken::Most + 1, 'x')), file("voice-7m00s.opus", junk)});
        // the whole network
        c.show(net);
        auto *g = static_cast<GroupWindow *>(c.rooms[net]);
        until([&] { return g->pen->isEnabled(); });
        g->mic->click(), speak(g->rec, 1.5), g->rec->go->click();
        OK("the group gets one", until([&] { return (i = spoken(c.groups[net], "voice-0m02s")) && i->reach == 2; }), i ? i->state : QString());
        OK("and both hear it", until([&] { return i && i->got == 2; }, 60000) && bubble(g, i)->sub->text().endsWith("heard by 2 of 2") && bubble(g, i)->undo->isHidden(), bubble(g, i) ? bubble(g, i)->sub->text() : QString());
        seen("done-bob"), seen("done-cid");
        shot(k, "spoken"), shot(g, "spoken-group");
        c.voice->peer = id, c.voice->phase = "live", emit c.voice->changed();
        k->fill();
        OK("not during a call", !k->mic->isEnabled());
        c.voice->peer.clear(), c.voice->phase.clear(), emit c.voice->changed();
        k->fill(), k->mic->click(), speak(k->rec, 1);
        c.voice->peer = id, c.voice->phase = "live", emit c.voice->changed();
        OK("a call takes the microphone, and what was said is still there", k->rec->active() && !k->rec->audio && k->rec->note->seconds() == 1);
        k->rec->end(false), c.voice->peer.clear(), c.voice->phase.clear();
        mark("done");
        return bad;
    }
    c.show(net);
    auto *g = static_cast<GroupWindow *>(c.rooms[net]);
    ItemP i;
    if (me == "bob") {
        const QString id = id_of("Ana");
        c.show(id);
        ChatWindow *k = c.windows[id];
        auto got = [&](const char *n) { return until([&] { return (i = spoken(c.all[id], n)) && i->state != "sending" && bubble(k, i); }, 60000); };
        OK("a voice message comes", got("voice-0m02s") && i->state == "wait" && i->path.isEmpty() && QDir(Chats::pasted()).entryList(QDir::Files).isEmpty(), i ? i->state : QString());
        seen("first-ana"), shot(k, "spoken-new");
        SpokenView *v = bubble(k, i)->view;
        QElapsedTimer t;
        t.start(), v->play_->click();
        OK("play brings it, without a question, and plays it", until([&] { return v->playing; }), QString("%1 ms").arg(t.elapsed()));
        OK("no question where to save it", !k->findChild<QFileDialog *>() && i->path.startsWith(Chats::pasted()), i->path);
        until([&] { return v->place() > MEDIA_RATE; }), v->play_->click();
        const size_t was = v->place();
        QTest::qWait(200);
        OK("pause", !v->playing && v->place() == was && was > MEDIA_RATE && was < 2 * MEDIA_RATE, QString("%1 s").arg(double(was) / MEDIA_RATE));
        v->play_->click(), t.start();
        OK("and on from there", until([&] { return v->playing; }) && until([&] { return !v->playing; }, 5000) && t.elapsed() < 2200, QString("%1 ms").arg(t.elapsed()));
        QTest::qWait(100), mark("heard");
        OK("its shape", i->wave.size() == Spoken::Bars && i->heard);
        // several in a row
        until([&] { return !!spoken(c.all[id], "voice-0m04s"); });
        const ItemP one = spoken(c.all[id], "voice-0m01s"), two = spoken(c.all[id], "voice-0m02s (2)"), far = spoken(c.all[id], "voice-0m04s");
        if (!one || !two || !far) return ok("several in a row", false), 1;
        shot(k, "spoken-row");
        bubble(k, one)->view->play_->click();
        OK("one plays", until([&] { return bubble(k, one)->view->playing; }) && one->heard && !two->heard);
        OK("and then the next one", until([&] { return bubble(k, two)->view->playing; }) && !bubble(k, one)->view->playing && two->heard);
        until([&] { return !bubble(k, two)->view->playing; }), QTest::qWait(700);
        OK("but none after a text", !bubble(k, far)->view->playing && !far->heard && far->state == "wait");
        QPushButton *fast = bubble(k, two)->view->fast;
        fast->click();
        OK("faster, for all of them", fast->text().startsWith("1") && fast->text().size() == 4 && bubble(k, one)->view->fast->text() == fast->text(), fast->text());
        t.start(), bubble(k, two)->view->play_->click(), until([&] { return bubble(k, two)->view->playing; }), shot(k, "spoken-fast");
        const qint64 began_ = t.elapsed();
        until([&] { return !bubble(k, two)->view->playing; });
        OK("it takes less time", t.elapsed() - began_ < 1400, QString("%1 ms for 1.6 s").arg(t.elapsed() - began_));
        fast->click(), fast->click(), mark("row");
        OK("the next one", got("voice-0m05s"));
        v = bubble(k, i)->view, mark("five");
        OK("was taken back, and does not play", until([&] { return i->state == "cancelled"; }) && !v->play_->isEnabled(), bubble(k, i)->sub->text());
        OK("the longest one", got("voice-5m00s"));
        v = bubble(k, i)->view;
        t.start(), v->play_->click();
        OK("plays", until([&] { return v->playing; }, 30000), QString("%1 ms").arg(t.elapsed()));
        v->line->moved(.5, true), QTest::qWait(300);
        OK("from the middle", std::abs(double(v->place()) / MEDIA_RATE - 150.3) < .5, QString::number(double(v->place()) / MEDIA_RATE));
        const SpokenView *long_ = v;
        OK("one that is no sound", got("voice-0m07s"));
        v = bubble(k, i)->view, v->play_->click();
        OK("says so", until([&] { return bubble(k, i)->broken; }) && !v->playing && !v->play_->isEnabled(), bubble(k, i)->sub->text());
        OK("another one plays, and the one before stops", got("voice-0m08s") && (v = bubble(k, i)->view, v->play_->click(), until([&] { return v->playing || bubble(k, i)->broken; })) && !long_->playing, QString("%1 s").arg(double(v->whole) / MEDIA_RATE));
        v->pause();
        auto as_file = [&](const char *n) { return until([&] { i = spoken(c.all[id], n); return !!i; }) && dynamic_cast<FileBubble *>(k->shown.value(i->key)); };
        OK("a large file with that name is a file", as_file("voice-0m09s"));
        OK("and one that says 7 minutes", as_file("voice-7m00s"));
        shot(k, "spoken");
    }
    OK("one for the group", until([&] { return (i = spoken(c.groups[net], "voice-0m02s")) && bubble(g, i); }, 90000));
    if (!i) return 1;
    SpokenView *v = bubble(g, i)->view;
    shot(g, "spoken-group");
    v->play_->click();
    OK("plays too", until([&] { return v->playing; }) && until([&] { return !v->playing; }), i->path);
    if (me == "bob") OK("the same name again is another file", QDir(Chats::pasted()).entryList({"voice-0m02s*"}, QDir::Files).size() == 3, QDir(Chats::pasted()).entryList(QDir::Files).join(' '));
    mark("done"), seen("done-ana");
    return bad;
}
