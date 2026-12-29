// SPDX-License-Identifier: GPL-3.0-or-later
//
// Voice messages between the windows of three PCs, with the real elo-media:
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
    auto speak = [](Recorder *r, double seconds) {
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
        // taken back before it was heard
        seen("heard-bob");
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
    if (me == "bob") OK("two with the same name are two files", QDir(Chats::pasted()).entryList({"voice-0m02s*"}, QDir::Files).size() == 2, QDir(Chats::pasted()).entryList(QDir::Files).join(' '));
    mark("done"), seen("done-ana");
    return bad;
}
